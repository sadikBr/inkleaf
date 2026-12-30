// Inkleaf — native Qt app.
#include <QDebug>
#ifdef __linux__
#include <malloc.h>
#endif
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QStandardPaths>
#include <QFontDatabase>
#include <QGuiApplication>
#include <QTimer>
#include <QWindow>
#include <QQmlComponent>
#include <QNetworkProxyFactory>
#include <QIcon>
#include <QLoggingCategory>
#include <QQmlApplicationEngine>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QSGRendererInterface>
#include <QSurfaceFormat>

#include "AppLog.h"
#include "Catalog.h"
#include "Core.h"
#include "daftar/Cover.h"
#include <QElapsedTimer>
#include "draw/Covers.h"
#include "draw/DaftarCovers.h"
#include "draw/Render.h"
#include "tests/Golden.h"
#include "tests/SelfTest.h"
#include "Pdf.h"
#include "PaperImage.h"
#include "ShadowImage.h"

int main(int argc, char* argv[]) {
#ifdef __GLIBC__
  // Large blocks (the scene's vertex buffers, lists of a page's elements)
  // are made anew a little larger with every stroke: kept out of the heap,
  // where the holes they leave could never be used again and the app grew
  // by megabytes an hour of writing. (glibc otherwise raises this threshold
  // by itself the first time such a block is freed.)
  mallopt(M_MMAP_THRESHOLD, 96 * 1024);
#endif
  // No multisampling for the window: it turns off Qt Quick's own smooth
  // edges (rounded corners, circles) and isn't always honoured by the
  // driver, which left them jagged. The page canvas has its own
  // multisampled layers for smooth ink (InkCanvas).

  // Set before the application exists, so the desktop portal is told the
  // app's id once, at start-up.
  QGuiApplication::setApplicationName("Inkleaf");
  QGuiApplication::setOrganizationName("Inkleaf");
  QGuiApplication::setApplicationVersion(QStringLiteral(INKLEAF_VERSION));
  QGuiApplication::setDesktopFileName("inkleaf");
  QGuiApplication app(argc, argv);
  // Update checks (and anything else online) go through the system's proxy settings.
  QNetworkProxyFactory::setUseSystemConfiguration(true);
  // The bundled web code trips the QML compiler's style hints; they're noise here.
  QLoggingCategory::setFilterRules(QStringLiteral("qt.qml.compiler=false\nqt.qml.usedbeforedeclared=false"));
  QGuiApplication::setWindowIcon(QIcon(":/qt/qml/Inkleaf/assets/icon.svg"));

  // The UI font and every handwriting face for text boxes and notes.
  // Loaded from files: Qt drops kerning for fonts loaded from memory, so the
  // bundled ones are copied to the cache folder first (once per version).
  {
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::CacheLocation) + "/fonts-" + QStringLiteral(INKLEAF_VERSION);
    QDir().mkpath(dir);
    for (const QString& f : QDir(QStringLiteral(":/qt/qml/Inkleaf/assets/fonts")).entryList({"*.ttf"})) {
      const QString src = QStringLiteral(":/qt/qml/Inkleaf/assets/fonts/") + f, dst = dir + "/" + f;
      if (QFileInfo(dst).size() != QFileInfo(src).size()) {
        QFile::remove(dst);
        QFile::copy(src, dst);
      }
      if (QFontDatabase::addApplicationFont(dst) < 0) QFontDatabase::addApplicationFont(src);
    }
  }

  // Developer check: imports PDFs, then quits (inkleaf --import-pdf <file>…).
  if (const int i = QCoreApplication::arguments().indexOf("--import-pdf"); i > 0 && i + 1 < argc) {
    PdfImporter importer;
    QVariantList files;
    for (const QString& f : QCoreApplication::arguments().mid(i + 1)) files << f;
    importer.add(files, QString());
    while (importer.busy() || importer.jobs().isEmpty()) QCoreApplication::processEvents(QEventLoop::AllEvents, 50);
    for (const QVariant& j : importer.jobs()) qInfo().noquote() << j.toMap()["name"].toString() << j.toMap()["state"].toString() << j.toMap()["label"].toString();
    return 0;
  }

  // The C++ code's own tests.
  if (QCoreApplication::arguments().contains("--self-test")) return selftest::runAll();
  // The reference results the code is checked against (docs/MIGRATION.md):
  // inkleaf --golden record|check <folder> [<diffs folder>].
  if (const int i = QCoreApplication::arguments().indexOf("--golden"); i > 0 && i + 2 < argc)
    return golden(QCoreApplication::arguments().at(i + 1), QCoreApplication::arguments().at(i + 2), QCoreApplication::arguments().value(i + 3));
  // Developer check: times the cover previews (inkleaf --time-covers).
  if (QCoreApplication::arguments().contains("--time-covers")) {
    for (int w : {128, 240, 500})
      for (const draw::CoverDesign& d : draw::coverDesigns()) {
        QElapsedTimer t;
        t.start();
        for (int k = 0; k < 3; ++k) cover::coverPreview(d.id, "#2563eb", QString("Notebook %1").arg(k), w, false);
        qInfo("%4d px %-10s %6.1f ms", w, qPrintable(d.id), t.nsecsElapsed() / 3e6);
      }
    return 0;
  }
  // Developer check: draws every paper and cover, then quits (inkleaf --render-papers <folder>).
  if (const int i = QCoreApplication::arguments().indexOf("--render-papers"); i > 0 && i + 1 < argc) {
    const QString dir = QCoreApplication::arguments().at(i + 1);
    QDir().mkpath(dir);
    for (const PaperTemplate& t : paperTemplates()) draw::paperImage(t.id, "#fffdf7", 794, 1123, 1.0).save(dir + "/" + t.id + ".png");
    for (const draw::CoverDesign& d : draw::coverDesigns()) draw::paperImage(d.tmpl, "#2563eb", 794, 1123, 0.5).save(dir + "/" + d.tmpl + ".png");
    for (const draw::CoverDesign& d : draw::daftarCoverDesigns()) draw::paperImage(d.tmpl, "#8a1c2c", 794, 1123, 0.5).save(dir + "/" + d.tmpl + ".png");
    return 0;
  }
  // The log (Settings → Updates → Save logs…), for the app as people use it.
  if (!QCoreApplication::arguments().contains("--smoke")) applog::start(QDir(InkleafCore::instance()->dataDir()).filePath("logs"));
  QFont ui("Inter");
  ui.setPixelSize(14);
  ui.setHintingPreference(QFont::PreferNoHinting);
  QGuiApplication::setFont(ui);

  // Our tooltips and scroll bars; the rest from the Basic style.
  QQuickStyle::setStyle("InkleafStyle");
  QQmlApplicationEngine engine;
  engine.addImageProvider("shadow", new ShadowImage);
  engine.addImageProvider("paper", new PaperImage);
  engine.addImageProvider("ink", new InkSampleImage);
  engine.addImageProvider("cover", new CoverImage);
  engine.addImportPath(QStringLiteral("qrc:/qt/qml"));  // the default from Qt 6.5 on
  QObject::connect(&engine, &QQmlApplicationEngine::objectCreationFailed, &app, [] { QCoreApplication::exit(1); }, Qt::QueuedConnection);
  // Packaging check (inkleaf --smoke): the window loads without QML errors and
  // the modules Qt's own file dialogs need are there; exits 0 when all is well.
  static bool smoke = QCoreApplication::arguments().contains("--smoke");
  static int qmlErrors = 0;
  if (smoke) {
    static QtMessageHandler previous = qInstallMessageHandler([](QtMsgType t, const QMessageLogContext& c, const QString& m) {
      if (t != QtDebugMsg && t != QtInfoMsg && (m.contains("qrc:/") || m.contains("module") || m.contains("unavailable"))) ++qmlErrors;
      previous(t, c, m);
    });
  }
  engine.load(QUrl(QStringLiteral("qrc:/qt/qml/Inkleaf/qml/Main.qml")));
  // How the window is drawn (a graphics card or not, and which API): crashes and slowness differ with it.
  if (applog::on() && !engine.rootObjects().isEmpty())
    if (auto* w = qobject_cast<QQuickWindow*>(engine.rootObjects().first()))
      QObject::connect(w, &QQuickWindow::sceneGraphInitialized, w, [w] {
        static const char* names[] = {"unknown", "software", "OpenVG", "OpenGL", "Direct3D 11", "Vulkan", "Metal", "null", "Direct3D 12"};
        const int api = int(w->rendererInterface()->graphicsApi());
        applog::note(QStringLiteral("drawing with %1").arg(QString::fromLatin1(api >= 0 && api < 9 ? names[api] : "?")));
      }, Qt::DirectConnection);
  // For checking the layout at a given size (INKLEAF_WINDOW_SIZE=1000x700).
  if (const QString size = qEnvironmentVariable("INKLEAF_WINDOW_SIZE"); !size.isEmpty() && !engine.rootObjects().isEmpty())
    if (auto* w = qobject_cast<QWindow*>(engine.rootObjects().first())) {
      const QStringList wh = size.split('x');
      if (wh.size() == 2) {
        // (Smaller than the window allows, too: a phone's screen, say.)
        w->setMinimumSize(QSize(std::min(w->minimumWidth(), wh[0].toInt()), std::min(w->minimumHeight(), wh[1].toInt())));
        w->resize(wh[0].toInt(), wh[1].toInt());
      }
    }
  if (smoke) {
    QQmlComponent extra(&engine);
    // The dialogs' modules, and the editor (it loads only when a notebook opens).
    extra.setData("import QtQuick\nimport QtQuick.Dialogs\nimport Qt.labs.folderlistmodel\nimport Inkleaf\nItem { FolderDialog {} FileDialog {} FolderListModel {} Editor { notebookId: \"\" } }", QUrl("smoke.qml"));
    std::unique_ptr<QObject> made(extra.create());
    if (!made) {
      qWarning().noquote() << "smoke: dialogs module missing:" << extra.errorString();
      return 1;
    }
    QTimer::singleShot(4000, &app, [&engine] {
      const bool ok = !engine.rootObjects().isEmpty() && qmlErrors == 0;
      qInfo("smoke: %s (%d QML problems)", ok ? "ok" : "FAILED", qmlErrors);
      QCoreApplication::exit(ok ? 0 : 1);
    });
  }
  return app.exec();
}
