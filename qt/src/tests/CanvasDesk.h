// A real canvas in a window, on a notebook of its own, for tests that drive
// it with the events a window gets (PenTests.cpp, PasteTests.cpp).
#pragma once

#include <QCoreApplication>
#include <QGuiApplication>
#include <QJsonArray>
#include <QJsonObject>
#include <QMouseEvent>
#include <QPointingDevice>
#include <QQuickWindow>
#include <QTabletEvent>
#include <QTemporaryDir>
#include <QTouchEvent>
#include <cmath>

#include "../Core.h"
#include "../InkCanvas.h"

namespace desk {

constexpr double kPi = 3.14159265358979323846;

inline const QPointingDevice* penDevice() {
  static QPointingDevice dev("test pen", 7001, QInputDevice::DeviceType::Stylus, QPointingDevice::PointerType::Pen,
                             QInputDevice::Capability::Position | QInputDevice::Capability::Pressure, 1, 3);
  return &dev;
}
inline const QPointingDevice* touchDevice() {
  static QPointingDevice dev("test touch screen", 7002, QInputDevice::DeviceType::TouchScreen, QPointingDevice::PointerType::Finger,
                             QInputDevice::Capability::Position | QInputDevice::Capability::Area, 10, 0);
  return &dev;
}

/// A window with a canvas on a new notebook (in a folder of its own).
struct Desk {
  QQuickWindow win;
  InkCanvas* canvas = nullptr;
  QString pageId;
  bool ok = false;

  Desk() {
    static QTemporaryDir data;  // (the library, for the whole test run)
    if (qgetenv("INKLEAF_DATA_DIR") != data.path().toUtf8()) qputenv("INKLEAF_DATA_DIR", data.path().toUtf8());
    InkleafCore* core = InkleafCore::instance();
    QString err;
    const QJsonValue nb = core->callJson("createNotebook", {{"input", QJsonObject{{"title", "Pen"}, {"folderId", QJsonValue()}, {"template", "blank"}}}}, &err);
    if (!err.isEmpty()) return;
    win.resize(900, 1100);
    // (Put in the window once made, as QML does: it then watches the window's pen events.)
    canvas = new InkCanvas;
    canvas->setParent(win.contentItem());
    canvas->setParentItem(win.contentItem());
    canvas->setSize(QSizeF(900, 1100));
    canvas->setTool("pen");
    canvas->setNotebookId(nb.toObject()["id"].toString());
    win.show();
    for (int i = 0; i < 50 && !win.isExposed(); ++i) QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
    if (canvas->pageCount() < 1) return;
    pageId = canvas->pages().value(0).toMap().value("id").toString();
    ok = !pageId.isEmpty();
  }

  /// Where a point of page 0 is in the window.
  QPointF at(double x, double y) const { return canvas->mapToScene(canvas->pageRectToItem(0, QRectF(x, y, 0, 0)).topLeft()); }

  void tablet(QEvent::Type type, QPointF p, qreal pressure = 0.6) {
    const bool down = type != QEvent::TabletRelease;
    QTabletEvent e(type, penDevice(), p, win.mapToGlobal(p), pressure, 0, 0, 0, 0, 0, Qt::NoModifier, type == QEvent::TabletMove ? Qt::NoButton : Qt::LeftButton,
                   down ? Qt::LeftButton : Qt::NoButton);
    e.setAccepted(false);  // (as Qt sends it)
    QCoreApplication::sendEvent(&win, &e);
    // What Qt does with a tablet press or release nothing took: a mouse one.
    if (!e.isAccepted() && type != QEvent::TabletMove) {
      QMouseEvent m(type == QEvent::TabletPress ? QEvent::MouseButtonPress : QEvent::MouseButtonRelease, p, p, win.mapToGlobal(p), Qt::LeftButton,
                    down ? Qt::LeftButton : Qt::NoButton, Qt::NoModifier, QPointingDevice::primaryPointingDevice());
      QCoreApplication::sendEvent(&win, &m);
    }
  }
  void touch(QEvent::Type type, QEventPoint::State state, const QList<QPointF>& at) {
    QList<QEventPoint> pts;
    for (int i = 0; i < at.size(); ++i) pts << QEventPoint(100 + i, state, at[i], win.mapToGlobal(at[i]));
    QTouchEvent e(type, touchDevice(), Qt::NoModifier, pts);
    // (Straight to the canvas: the window wants touches only from a real screen.)
    QCoreApplication::sendEvent(canvas, &e);
  }

  /// A loop, like an "e", from (x, y): `n` moves; `during(i)` runs before move i.
  template <typename F>
  void letter(double x, double y, int n, F during) {
    tablet(QEvent::TabletPress, at(x, y));
    for (int i = 1; i <= n; ++i) {
      during(i);
      const double t = 2 * kPi * i / n;
      tablet(QEvent::TabletMove, at(x + 14 * std::sin(t), y - 10 + 10 * std::cos(t)));
    }
    tablet(QEvent::TabletRelease, at(x + 14 * std::sin(2 * kPi), y));
  }

  /// What's on page `page`, as saved (each element's JSON).
  QList<QJsonObject> elements(int page) {
    canvas->flush();
    QList<QJsonObject> out;
    QString err;
    const QString id = canvas->pages().value(page).toMap().value("id").toString();
    for (const QJsonValue& v : InkleafCore::instance()->callJson("elements", {{"pageId", id}}, &err).toArray()) out << v.toObject();
    return out;
  }
  void mouse(QEvent::Type type, QPointF p) {
    QMouseEvent m(type, p, p, win.mapToGlobal(p), Qt::LeftButton, type == QEvent::MouseButtonRelease ? Qt::NoButton : Qt::LeftButton, Qt::NoModifier,
                  QPointingDevice::primaryPointingDevice());
    QCoreApplication::sendEvent(&win, &m);
  }

  /// The strokes on page 0, as saved, with how many points each.
  QList<int> strokes() {
    canvas->flush();
    QList<int> out;
    QString err;
    for (const QJsonValue& v : InkleafCore::instance()->callJson("elements", {{"pageId", pageId}}, &err).toArray()) {
      const QJsonObject o = v.toObject();
      const QJsonObject d = o["data"].toObject();
      if (o["kind"].toString() == "stroke") out << d["points"].toArray().size();
    }
    return out;
  }
};

}  // namespace desk
