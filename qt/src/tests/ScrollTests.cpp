// Scrolling the page canvas (qt/src/InkCanvas): a touchpad's swipe moves the
// pages three of its pixels for one (it gives few: one for one was far too
// slow), times the speed chosen in Settings.
#include "CanvasDesk.h"
#include "SelfTest.h"

using namespace desk;

namespace {
const QPointingDevice* touchpad() {
  static QPointingDevice dev("test touchpad", 7003, QInputDevice::DeviceType::TouchPad, QPointingDevice::PointerType::Finger, QInputDevice::Capability::Position | QInputDevice::Capability::Scroll, 2, 0);
  return &dev;
}
/// Where page 0's top is, after a touchpad swipe of `dy` of its pixels.
double topAfterSwipe(Desk& d, int dy) {
  const QPointF at(450, 550);
  QWheelEvent e(at, d.win.mapToGlobal(at), QPoint(0, dy), QPoint(0, dy), Qt::NoButton, Qt::NoModifier, Qt::ScrollUpdate, false, Qt::MouseEventSynthesizedBySystem, touchpad());
  QCoreApplication::sendEvent(&d.win, &e);
  QCoreApplication::processEvents();
  return d.at(0, 0).y();
}
}  // namespace

TEST("scrolling", "a touchpad swipe scrolls three pixels for each of its own, times the chosen speed") {
  Desk d;
  CHECK(d.ok);
  if (!d.ok) return;
  for (int i = 0; i < 3; ++i) d.canvas->addPage(-1, QString());
  d.canvas->goToPage(1);
  QCoreApplication::processEvents();
  const double y0 = d.at(0, 0).y();
  const double y1 = topAfterSwipe(d, -10);  // fingers up: the pages go up
  CHECK(std::abs((y0 - y1) - 30) < 0.5);
  d.canvas->setProperty("touchpadSpeed", 2.0);
  const double y2 = topAfterSwipe(d, 10);
  CHECK(std::abs((y2 - y1) - 60) < 0.5);
}
