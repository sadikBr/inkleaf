// Copy and paste on a real canvas (qt/src/InkCanvas): what's pasted goes on
// the page in view, a paste again doesn't hide under the last one, a picture
// or text copied in another app comes in, and the selection tool's tap on
// blank paper offers to paste.
#include <QClipboard>
#include <QImage>
#include <QMimeData>

#include "CanvasDesk.h"
#include "SelfTest.h"

using namespace desk;

namespace {
/// Where a stroke starts (its first point), on its page.
QPointF startOf(const QJsonObject& el) {
  const QJsonArray p = el["data"].toObject()["points"].toArray().at(0).toArray();
  return {p.at(0).toDouble(), p.at(1).toDouble()};
}
QStringList kinds(const QList<QJsonObject>& els) {
  QStringList out;
  for (const QJsonObject& e : els) out << e["kind"].toString();
  return out;
}
/// A letter on page 0, selected and copied.
bool writeAndCopy(Desk& d) {
  d.letter(200, 200, 40, [](int) {});
  d.canvas->selectAll();
  return d.canvas->copySelection() == 1;
}
}  // namespace

TEST("paste", "what's copied goes on the page in view, not the one written on last") {
  Desk d;
  CHECK(d.ok);
  if (!d.ok) return;
  CHECK(writeAndCopy(d));
  d.canvas->addPage(-1, QString());
  d.canvas->goToPage(1);
  QCoreApplication::processEvents();
  CHECK_EQ(d.canvas->paste(), 1);
  CHECK_EQ(int(d.elements(0).size()), 1);  // (the letter itself)
  CHECK_EQ(kinds(d.elements(1)), QStringList({"stroke"}));
}

TEST("paste", "pasted again, each copy goes a step further on") {
  Desk d;
  CHECK(d.ok);
  if (!d.ok) return;
  CHECK(writeAndCopy(d));
  CHECK_EQ(d.canvas->paste(), 1);
  CHECK_EQ(d.canvas->paste(), 1);
  const QList<QJsonObject> els = d.elements(0);
  CHECK_EQ(int(els.size()), 3);
  if (els.size() != 3) return;
  const QPointF a = startOf(els[0]), b = startOf(els[1]), c = startOf(els[2]);
  // Next to the letter (in view), then a step on from that.
  CHECK(QLineF(a, b).length() > 20);
  CHECK(QLineF(b, c).length() > 20);
  CHECK(QLineF(a, c).length() > 40);
}

TEST("paste", "a picture copied in another app comes in as a picture") {
  Desk d;
  CHECK(d.ok);
  if (!d.ok) return;
  CHECK(writeAndCopy(d));
  QImage img(120, 80, QImage::Format_RGB32);
  img.fill(QColor("#2563eb"));
  QGuiApplication::clipboard()->setImage(img);
  CHECK_EQ(d.canvas->pasteInfo().value("kind").toString(), QString("picture"));
  CHECK_EQ(d.canvas->paste(), 1);
  CHECK_EQ(kinds(d.elements(0)), QStringList({"stroke", "image"}));
}

TEST("paste", "text copied in another app comes in as a text box") {
  Desk d;
  CHECK(d.ok);
  if (!d.ok) return;
  QGuiApplication::clipboard()->setText("Bring the rulers on Monday");
  CHECK_EQ(d.canvas->pasteInfo().value("kind").toString(), QString("text"));
  CHECK_EQ(d.canvas->paste(), 1);
  const QList<QJsonObject> els = d.elements(0);
  CHECK_EQ(kinds(els), QStringList({"text"}));
  CHECK(!els.isEmpty() && els[0]["data"].toObject()["text"].toString() == "Bring the rulers on Monday");
}

TEST("paste", "the newest copy wins: Inkleaf's, or another app's") {
  Desk d;
  CHECK(d.ok);
  if (!d.ok) return;
  CHECK(writeAndCopy(d));
  CHECK_EQ(d.canvas->pasteInfo().value("kind").toString(), QString("ink"));
  // Copied as a picture too, for other apps.
  CHECK(QGuiApplication::clipboard()->mimeData()->hasImage());
  const QImage picture = qvariant_cast<QImage>(QGuiApplication::clipboard()->mimeData()->imageData());
  CHECK(!picture.isNull() && picture.width() > 20 && picture.pixelColor(2, 2) == QColor(Qt::white));
  QGuiApplication::clipboard()->setText("from elsewhere");
  CHECK_EQ(d.canvas->pasteInfo().value("kind").toString(), QString("text"));
  d.canvas->selectAll();
  CHECK_EQ(d.canvas->copySelection(), 1);
  CHECK_EQ(d.canvas->pasteInfo().value("kind").toString(), QString("ink"));
}

TEST("paste", "a tap on blank paper with the selection tool offers to paste there") {
  Desk d;
  CHECK(d.ok);
  if (!d.ok) return;
  CHECK(writeAndCopy(d));
  d.canvas->clearSelection();
  d.canvas->setTool("lasso");
  QPointF offered(-1, -1);
  QObject::connect(d.canvas, &InkCanvas::pasteOffered, [&](qreal x, qreal y) { offered = QPointF(x, y); });
  const QPointF spot = d.at(500, 700);
  d.mouse(QEvent::MouseButtonPress, spot);
  d.mouse(QEvent::MouseButtonRelease, spot);
  CHECK(QLineF(offered, d.canvas->mapFromScene(spot)).length() < 1);
  // Pasted there: the copy is centred on the tap.
  CHECK_EQ(d.canvas->pasteAt(offered.x(), offered.y()), 1);
  const QList<QJsonObject> els = d.elements(0);
  CHECK_EQ(int(els.size()), 2);
  if (els.size() == 2) CHECK(QLineF(startOf(els[1]), QPointF(500, 700)).length() < 30);
  // With something selected, a tap is to let go of it: no offer.
  offered = QPointF(-1, -1);
  d.mouse(QEvent::MouseButtonPress, d.at(600, 900));
  d.mouse(QEvent::MouseButtonRelease, d.at(600, 900));
  CHECK_EQ(offered, QPointF(-1, -1));
}
