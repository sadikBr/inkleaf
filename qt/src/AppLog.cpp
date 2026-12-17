#include "AppLog.h"

#include <QDateTime>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QGuiApplication>
#include <QMutex>
#include <QScreen>
#include <QSysInfo>
#include <QTimer>
#include <atomic>
#include <csignal>
#include <cstdio>
#include <cstring>
#include <thread>

#ifdef Q_OS_ANDROID
#include <QJniObject>
#include <QtCore/qnativeinterface.h>
#endif
#ifdef Q_OS_WIN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <io.h>
#include <windows.h>
#include <psapi.h>
#else
#include <unistd.h>
#endif

namespace applog {
namespace {

constexpr qint64 kFileSize = 1024 * 1024;  // a file this big: a new one
constexpr int kFiles = 3;                    // inkleaf.log, inkleaf.1.log, inkleaf.2.log

QMutex g_lock;
QString g_dir;
QFile* g_file = nullptr;
bool g_on = false;
QString g_last;  // the last line (a line said again and again is counted, not repeated)
int g_repeats = 0;
QtMessageHandler g_previous = nullptr;
QElapsedTimer g_up;
// For a crash: the file to say so in (nothing else is safe to use then).
std::atomic<int> g_fd{-1};
std::function<QString()> g_context;

QString path(int n) { return QDir(g_dir).filePath(n == 0 ? QStringLiteral("inkleaf.log") : QStringLiteral("inkleaf.%1.log").arg(n)); }

void openFile() {
  delete g_file;
  g_file = new QFile(path(0));
  // Unbuffered: each line is in the file at once (a crash right after loses nothing).
  if (!g_file->open(QIODevice::WriteOnly | QIODevice::Append | QIODevice::Text | QIODevice::Unbuffered)) {
    delete g_file;
    g_file = nullptr;
    g_fd = -1;
    return;
  }
  g_fd = g_file->handle();
}

void writeLine(const QString& line) {
  if (!g_file) return;
  g_file->write(line.toUtf8());
  g_file->write("\n");
  if (g_file->size() < kFileSize) return;
  // Full: the oldest goes, the others move along one.
  g_fd = -1;
  g_file->close();
  QFile::remove(path(kFiles - 1));
  for (int n = kFiles - 2; n >= 0; --n) QFile::rename(path(n), path(n + 1));
  openFile();
}

void put(char level, const QString& text) {
  // (Long ones cut: a whole page's JSON in a warning says nothing more.)
  const QString what = text.size() > 1500 ? text.left(1500) + QStringLiteral("…") : text;
  // (A warning from writing the log itself: not logged, it would wait on itself.)
  static thread_local bool writing = false;
  if (writing) return;
  writing = true;
  struct Done { ~Done() { writing = false; } } done;
  QMutexLocker lock(&g_lock);
  if (!g_on) return;
  if (what == g_last) {
    ++g_repeats;
    return;
  }
  const QString now = QDateTime::currentDateTime().toString(QStringLiteral("yyyy-MM-dd HH:mm:ss.zzz"));
  if (g_repeats > 0) writeLine(QStringLiteral("%1 %2 (the line above %3 more times)").arg(now, QString(QChar('I'))).arg(g_repeats));
  g_repeats = 0;
  g_last = what;
  writeLine(QStringLiteral("%1 %2 %3").arg(now, QString(QChar(level)), what));
}

void handler(QtMsgType type, const QMessageLogContext& ctx, const QString& msg) {
  // (Written first: a fatal message ends the app in the previous handler.)
  if (type != QtDebugMsg) {
    const char level = type == QtInfoMsg ? 'I' : type == QtWarningMsg ? 'W' : type == QtCriticalMsg ? 'E' : 'F';
    const QString cat = ctx.category && std::strcmp(ctx.category, "default") != 0 ? QStringLiteral("[%1] ").arg(QString::fromUtf8(ctx.category)) : QString();
    put(level, cat + msg);
  }
  if (g_previous) g_previous(type, ctx, msg);
}

// A crash: one line, with only what's safe in a signal handler, then the
// system's own handling (Android's crash report, a core file).
#ifdef Q_OS_WIN
LPTOP_LEVEL_EXCEPTION_FILTER g_previousFilter = nullptr;
LONG WINAPI crashed(EXCEPTION_POINTERS* info) {
  const int fd = g_fd;
  if (fd >= 0) {
    char line[96];
    const int n = std::snprintf(line, sizeof line, "CRASH: exception 0x%08lx\n", info && info->ExceptionRecord ? info->ExceptionRecord->ExceptionCode : 0ul);
    if (n > 0) _write(fd, line, unsigned(n));
  }
  return g_previousFilter ? g_previousFilter(info) : EXCEPTION_CONTINUE_SEARCH;
}
#else
struct sigaction g_previousAction[32];
void crashed(int sig) {
  const int fd = g_fd;
  if (fd >= 0) {
    const char* name = sig == SIGSEGV ? "SIGSEGV" : sig == SIGABRT ? "SIGABRT" : sig == SIGBUS ? "SIGBUS" : sig == SIGFPE ? "SIGFPE" : sig == SIGILL ? "SIGILL" : "a signal";
    const char head[] = "CRASH: ";
    const ssize_t a = ::write(fd, head, sizeof head - 1);
    const ssize_t b = ::write(fd, name, std::strlen(name));
    const ssize_t c = ::write(fd, "\n", 1);
    (void)a, (void)b, (void)c;
  }
  // The handler that was there before (or the default), for the same signal.
  sigaction(sig, &g_previousAction[sig], nullptr);
  raise(sig);
}
#endif

void catchCrashes() {
#ifdef Q_OS_WIN
  g_previousFilter = SetUnhandledExceptionFilter(crashed);
#else
  for (int sig : {SIGSEGV, SIGABRT, SIGBUS, SIGFPE, SIGILL}) {
    struct sigaction sa;
    std::memset(&sa, 0, sizeof sa);
    sa.sa_handler = crashed;
    sigemptyset(&sa.sa_mask);
    sa.sa_flags = SA_ONSTACK;
    sigaction(sig, &sa, &g_previousAction[sig]);
  }
#endif
}

int totalMemoryMb() {
#if defined(Q_OS_WIN)
  MEMORYSTATUSEX m;
  m.dwLength = sizeof m;
  return GlobalMemoryStatusEx(&m) ? int(m.ullTotalPhys / (1024 * 1024)) : -1;
#else
  QFile f(QStringLiteral("/proc/meminfo"));
  if (!f.open(QIODevice::ReadOnly)) return -1;
  for (const QByteArray& l : f.readAll().split('\n'))
    if (l.startsWith("MemTotal:")) return int(l.mid(9).trimmed().split(' ').value(0).toLong() / 1024);
  return -1;
#endif
}

QString device() {
  QStringList out;
#ifdef Q_OS_ANDROID
  const auto field = [](const char* name) { return QJniObject::getStaticObjectField<jstring>("android/os/Build", name).toString(); };
  out << QStringLiteral("device %1 %2, Android SDK %3").arg(field("MANUFACTURER"), field("MODEL")).arg(QNativeInterface::QAndroidApplication::sdkVersion());
#endif
  out << QStringLiteral("system %1 (%2 %3, %4)").arg(QSysInfo::prettyProductName(), QSysInfo::kernelType(), QSysInfo::kernelVersion(), QSysInfo::currentCpuArchitecture());
  out << QStringLiteral("%1 processors, %2 MB of memory").arg(std::thread::hardware_concurrency()).arg(totalMemoryMb());
  for (QScreen* s : QGuiApplication::screens())
    out << QStringLiteral("screen %1×%2 at %3× (%4 Hz)").arg(s->size().width()).arg(s->size().height()).arg(s->devicePixelRatio()).arg(s->refreshRate(), 0, 'f', 0);
  return out.join(QStringLiteral("; "));
}

QString stateName(Qt::ApplicationState s) {
  switch (s) {
    case Qt::ApplicationActive: return QStringLiteral("in use");
    case Qt::ApplicationInactive: return QStringLiteral("in the background");
    case Qt::ApplicationHidden: return QStringLiteral("hidden");
    case Qt::ApplicationSuspended: return QStringLiteral("suspended");
  }
  return QStringLiteral("?");
}

}  // namespace

bool on() {
  QMutexLocker lock(&g_lock);
  return g_on;
}

void note(const QString& what) { put('I', what); }

void setContext(std::function<QString()> what) { g_context = std::move(what); }

int memoryMb() {
#if defined(Q_OS_WIN)
  PROCESS_MEMORY_COUNTERS pmc;
  return GetProcessMemoryInfo(GetCurrentProcess(), &pmc, sizeof pmc) ? int(pmc.WorkingSetSize / (1024 * 1024)) : -1;
#else
  QFile f(QStringLiteral("/proc/self/status"));
  if (!f.open(QIODevice::ReadOnly)) return -1;
  for (const QByteArray& l : f.readAll().split('\n'))
    if (l.startsWith("VmRSS:")) return int(l.mid(6).trimmed().split(' ').value(0).toLong() / 1024);
  return -1;
#endif
}

void start(const QString& dir) {
  {
    QMutexLocker lock(&g_lock);
    if (g_on) return;
    g_dir = dir;
    QDir().mkpath(dir);
    openFile();
    if (!g_file) return;
    g_on = true;
    g_up.start();
  }
  g_previous = qInstallMessageHandler(handler);
  catchCrashes();
  note(QStringLiteral("————————————————————————————————"));
  note(QStringLiteral("Inkleaf %1 started (Qt %2, built with %3, %4)").arg(QCoreApplication::applicationVersion(), QString::fromLatin1(qVersion()), QStringLiteral(QT_VERSION_STR), QSysInfo::buildAbi()));
  note(device());
  note(QStringLiteral("memory in use: %1 MB").arg(memoryMb()));

  auto* app = QCoreApplication::instance();
  QObject::connect(qGuiApp, &QGuiApplication::applicationStateChanged, app, [](Qt::ApplicationState s) {
    note(QStringLiteral("app %1 (memory in use: %2 MB)").arg(stateName(s)).arg(memoryMb()));
  });
  QObject::connect(app, &QCoreApplication::aboutToQuit, app, [] { note(QStringLiteral("Inkleaf closed after %1 min").arg(g_up.elapsed() / 60000)); });
  // Every few minutes: how much memory (what grows over a long session).
  auto* beat = new QTimer(app);
  beat->setInterval(5 * 60 * 1000);
  QObject::connect(beat, &QTimer::timeout, app, [] {
    if (QGuiApplication::applicationState() == Qt::ApplicationActive) note(QStringLiteral("running %1 min, memory in use: %2 MB").arg(g_up.elapsed() / 60000).arg(memoryMb()));
  });
  beat->start();
  // The app held up (nothing drawn, the pen not followed): a timer that should
  // come every 100 ms and came much later says for how long, and what was going on.
  auto* watch = new QTimer(app);
  watch->setInterval(100);
  static QElapsedTimer since;
  since.start();
  QObject::connect(qGuiApp, &QGuiApplication::applicationStateChanged, app, [] { since.restart(); });
  QObject::connect(watch, &QTimer::timeout, app, [] {
    const qint64 gap = since.restart();
    // (Over 15 s: the device asleep, not the app held up.)
    if (gap < 450 || gap > 15000 || QGuiApplication::applicationState() != Qt::ApplicationActive) return;
    QString line = QStringLiteral("held up for %1 ms (memory in use: %2 MB)").arg(gap - 100).arg(memoryMb());
    if (const QString more = g_context ? g_context() : QString(); !more.isEmpty()) line += QStringLiteral("; ") + more;
    put('W', line);
  });
  watch->start();
}

}  // namespace applog
