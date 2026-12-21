// The page sidebar (qml/editor/PageSidebar.qml) on a real canvas: it lists
// a page as soon as it's added, and scrolls to it.
#include <QElapsedTimer>
#include <QQmlComponent>
#include <QQmlEngine>

#include "../PaperImage.h"
#include "../ShadowImage.h"
#include "CanvasDesk.h"
#include "SelfTest.h"

using namespace desk;

namespace {
void settle(int ms = 120) {
  QElapsedTimer t;
  t.start();
  while (t.elapsed() < ms) QCoreApplication::processEvents(QEventLoop::AllEvents, 5);
}
}  // namespace

TEST("sidebar", "an added page is listed at once, and scrolled to") {
  Desk d;
  CHECK(d.ok);
  if (!d.ok) return;
  static QQmlEngine* engine = [] {
    auto* e = new QQmlEngine;
    e->addImportPath(QStringLiteral("qrc:/qt/qml"));
    e->addImageProvider("shadow", new ShadowImage);
    e->addImageProvider("paper", new PaperImage);
    return e;
  }();
  QQmlComponent c(engine);
  c.setData("import QtQuick\nimport Inkleaf\nPageSidebar { width: 236; height: 700 }", QUrl("qrc:/qt/qml/Inkleaf/qml/editor/SidebarTest.qml"));
  std::unique_ptr<QObject> made(c.createWithInitialProperties({{"canvas", QVariant::fromValue(static_cast<QObject*>(d.canvas))}}));
  CHECK(made);
  if (!made) {
    qWarning() << c.errors();
    return;
  }
  auto* side = qobject_cast<QQuickItem*>(made.get());
  side->setParentItem(d.win.contentItem());
  settle();
  // The pages list (the one whose model is the canvas's pages).
  QQuickItem* list = nullptr;
  for (QQuickItem* it : side->findChildren<QQuickItem*>())
    if (it->inherits("QQuickListView") && it->property("model").toList().size() == 1) list = it;
  CHECK(list);
  if (!list) return;
  for (int k = 0; k < 4; ++k) {
    d.canvas->addPage(-1, QString());
    // (Listed before anything else runs: a binding on `pages` reads it as the signal goes out.)
    CHECK_EQ(list->property("count").toInt(), d.canvas->pageCount());
    settle();
    const qreal y = list->property("contentY").toReal(), h = list->height();
    const qreal end = list->property("contentHeight").toReal() + list->property("originY").toReal();
    CHECK_EQ(d.canvas->currentPage(), d.canvas->pageCount() - 1);
    CHECK(y + h >= end - 2);  // (the last page in view)
  }
}
