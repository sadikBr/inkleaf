#include "Catalog.h"

#include <QBuffer>
#include <QJsonArray>
#include <QJsonObject>
#include <QCoreApplication>
#include <QPainter>
#include <QPointer>
#include <QThreadPool>
#include <algorithm>

#include "Core.h"
#include "draw/Render.h"

#include "editor/Instrument.h"
#include "editor/TextFormat.h"

const std::vector<PaperTemplate>& paperTemplates() {
  static const std::vector<PaperTemplate> t = {
      {"blank", "Blank", "basic", false, false},
      {"ruled", "Ruled", "basic", false, false},
      {"narrow-ruled", "Narrow ruled", "basic", false, false},
      {"wide-ruled", "Wide ruled", "basic", false, false},
      {"grid", "Grid", "basic", false, false},
      {"dotted", "Dotted", "basic", false, false},
      {"cornell", "Cornell", "notes", true, false},
      {"legal", "Legal pad", "notes", false, false},
      {"two-column", "Two columns", "notes", true, false},
      {"checklist", "To-do list", "notes", false, false},
      {"graph", "Graph", "science", false, false},
      {"coordinate", "Coordinates", "science", true, false},
      {"isometric", "Isometric", "science", false, false},
      {"hexagon", "Hexagon", "science", false, false},
      {"handwriting", "Handwriting", "writing", false, false},
      {"calligraphy", "Calligraphy", "writing", false, false},
      {"storyboard", "Storyboard", "writing", true, false},
      {"planner-day", "Daily plan", "planner", true, false},
      {"planner-week", "Weekly plan", "planner", true, false},
      {"daftar", "Lesson log", "teacher", true, false},
      {"daftar-blue", "Lesson log (blue)", "teacher", true, true},
      {"daftar-green", "Lesson log (green)", "teacher", true, true},
      {"daftar-pink", "Lesson log (pink)", "teacher", true, true},
      {"daftar-navy", "Lesson log (navy)", "teacher", true, true},
      {"daftar-orange", "Lesson log (orange)", "teacher", true, true},
      {"daftar-timetable", "Timetable", "teacher", true, false},
      {"daftar-students", "Student list", "teacher", true, false},
      {"daftar-diagnostic", "Diagnostic report", "teacher", true, false},
      {"daftar-holidays", "School holidays", "teacher", true, false},
      {"daftar-memos", "Memos", "teacher", true, false},
      {"daftar-absence", "Absences", "teacher", true, false},
      {"daftar-title", "Daftar title page", "teacher", true, false},
      {"daftar-profile", "Teacher's card", "teacher", true, false},
      {"daftar-profile-2", "Teacher's card (2)", "teacher", true, false},
      // The daftar tankiit's (its mark sheets take the daftar's own columns: InkCanvas::setPaper).
      {"daftar-marks-s1-3am", "Mark sheet (1st term)", "teacher", true, false},
      {"daftar-marks-s2-3am", "Mark sheet (2nd term)", "teacher", true, false},
      {"daftar-tankiit-title", "Tankiit title page", "teacher", true, false},
      // The teacher's own layout (draw/DaftarTeacher).
      {"daftar-t-lessons", "Lesson log (lavender)", "teacher", true, false},
      {"daftar-t-marks-a", "Mark sheet, both terms (lavender)", "teacher", true, false},
      {"daftar-t-marks-b", "Mark sheet, exams (lavender)", "teacher", true, false},
      {"daftar-t-profile", "Personal page (lavender)", "teacher", true, false},
      {"daftar-t-holidays", "Holidays (lavender)", "teacher", true, false},
      {"daftar-t-classes", "Classes and timetable (lavender)", "teacher", true, false},
      {"daftar-t-dates", "Dates and leaves (lavender)", "teacher", true, false},
      {"daftar-t-charter", "Class charter (lavender)", "teacher", true, true},
      {"daftar-t-calendar-2026", "School calendar (lavender)", "teacher", true, true},
      {"daftar-t-level-1ac", "Level divider (lavender)", "teacher", true, true},
  };
  return t;
}

QVariantList Catalog::templates() const {
  QVariantList out;
  for (const PaperTemplate& p : paperTemplates()) {
    QVariantMap m{{"id", p.id}, {"label", p.label}, {"category", p.category}};
    if (p.pagePreview) m["preview"] = "page";
    if (p.hidden) m["hidden"] = true;
    out << m;
  }
  return out;
}

QString Catalog::currentList(const QString& text) const { return ed::currentList(text); }

double Catalog::snapAngle(double rad, bool coarse) const { return ed::snapAngle(rad, coarse); }

namespace {
/// A stored page's writing as a PNG data: URL ("" if it can't be read). From any thread.
QString writingPicture(const QString& pageId, double width, double height, int maxSide) {
  bool ok = false;
  const QJsonValue els = InkleafCore::instance()->readJson(QStringLiteral("elements"), {{"pageId", pageId}}, &ok);
  if (!ok || !els.isArray() || width <= 0 || height <= 0) return {};
  // The elements as the editor stores them: { id, kind, z, data } → data (with its id and kind).
  QJsonArray scene;
  for (const QJsonValue& v : els.toArray()) {
    QJsonObject d = v.toObject()["data"].toObject();
    d["id"] = v.toObject()["id"];
    if (!d.contains("kind")) d["kind"] = v.toObject()["kind"];
    scene.append(d);
  }
  const double scale = std::clamp(maxSide / std::max(width, height), 0.25, 3.0);
  const QImage ink = draw::elementsImage(scene, scale, QRectF(0, 0, width, height));
  QImage out(ink.size(), QImage::Format_RGB32);
  out.fill(Qt::white);
  QPainter(&out).drawImage(0, 0, ink);
  QByteArray bytes;
  QBuffer buf(&bytes);
  buf.open(QIODevice::WriteOnly);
  out.save(&buf, "PNG");
  return "data:image/png;base64," + QString::fromLatin1(bytes.toBase64());
}
}  // namespace

QString Catalog::pageWriting(const QString& pageId, double width, double height, int maxSide) const { return writingPicture(pageId, width, height, maxSide); }

void Catalog::pageWritingLater(const QString& pageId, double width, double height, int maxSide, const QJSValue& done) {
  const quint64 id = ++m_nextWaiting;
  m_waiting.insert(id, done);
  QPointer<Catalog> self(this);
  QThreadPool::globalInstance()->start([self, id, pageId, width, height, maxSide] {
    const QString picture = writingPicture(pageId, width, height, maxSide);
    QMetaObject::invokeMethod(qApp, [self, id, picture] {
      if (!self) return;
      QJSValue cb = self->m_waiting.take(id);
      if (cb.isCallable()) cb.call({QJSValue(picture)});
    }, Qt::QueuedConnection);
  });
}
