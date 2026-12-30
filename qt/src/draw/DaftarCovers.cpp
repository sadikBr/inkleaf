#include "DaftarCovers.h"

#include <QBrush>
#include <QJSValue>
#include <QColor>
#include <QLinearGradient>
#include <QRadialGradient>
#include <QPointF>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <initializer_list>

#include "../Canvas.h"

namespace draw {
namespace {

// Everything is drawn on a 794 × 1123 page, scaled to the page's size.
constexpr double W = 794, H = 1123;
constexpr double TAU = 2 * M_PI;

class Rng {
public:
  explicit Rng(uint32_t seed) : m_s(seed ? seed : 1) {}
  double operator()() {
    m_s = m_s * 1664525u + 1013904223u;
    return m_s / 4294967296.0;
  }

private:
  uint32_t m_s;
};

// --- colours ----------------------------------------------------------------------------

QColor hex(const QString& c) {
  const QColor q(c.trimmed());
  return q.isValid() ? q : QColor(0x5b, 0x2a, 0x5e);
}
QColor mix(const QColor& a, const QColor& b, double t) {
  return QColor::fromRgbF(float(a.redF() + (b.redF() - a.redF()) * t), float(a.greenF() + (b.greenF() - a.greenF()) * t), float(a.blueF() + (b.blueF() - a.blueF()) * t));
}
/// Towards black (k < 0) or white (k > 0).
QColor tone(const QColor& c, double k) { return mix(c, k < 0 ? QColor(0, 0, 0) : QColor(255, 255, 255), std::abs(k)); }
QColor rgba(int r, int g, int b, double a) { return QColor(r, g, b, int(std::lround(std::clamp(a, 0.0, 1.0) * 255))); }
QColor withAlpha(QColor c, double a) {
  c.setAlphaF(float(a));
  return c;
}

void fill(Canvas& c, const QColor& q) { c.setFill(QBrush(q)); }
void strokeWith(Canvas& c, const QColor& q) { c.setStroke(QBrush(q)); }

/// Metallic gold across a box.
QBrush gold(double x0, double y0, double x1, double y1) {
  QLinearGradient g(x0, y0, x1, y1);
  g.setColorAt(0, QColor("#7a5a17"));
  g.setColorAt(0.18, QColor("#e9c766"));
  g.setColorAt(0.32, QColor("#fff1b8"));
  g.setColorAt(0.46, QColor("#c9962e"));
  g.setColorAt(0.62, QColor("#f3d77d"));
  g.setColorAt(0.8, QColor("#9c7321"));
  g.setColorAt(1, QColor("#e2bc5c"));
  return QBrush(g);
}

// --- shapes -----------------------------------------------------------------------------

void star(Canvas& c, double cx, double cy, int n, double r1, double r2, double turn = 0) {
  for (int i = 0; i < 2 * n; i++) {
    const double a = turn + i * M_PI / n, r = i % 2 ? r2 : r1;
    const double x = cx + std::cos(a) * r, y = cy + std::sin(a) * r;
    if (i) c.lineTo(x, y);
    else c.moveTo(x, y);
  }
  c.closePath();
}
void poly(Canvas& c, std::initializer_list<QPointF> pts) {
  bool first = true;
  for (const QPointF& p : pts) {
    if (first) c.moveTo(p.x(), p.y());
    else c.lineTo(p.x(), p.y());
    first = false;
  }
  c.closePath();
}

/// Tiny specks, light and dark.
void grain(Canvas& c, double x0, double y0, double w, double h, int n, uint32_t seed, double a) {
  Rng r(seed);
  for (int i = 0; i < n; i++) {
    const bool light = r() > 0.5;
    const double k = r();
    fill(c, light ? rgba(255, 255, 255, a * k) : rgba(0, 0, 0, a * 1.4 * k));
    const double x = x0 + r() * w, y = y0 + r() * h, s1 = 1 + r() * 2.2, s2 = 1 + r() * 2.2;
    c.fillRect(x, y, s1, s2);
  }
}

/// `draw` with a soft drop shadow under it.
template <typename F>
void shadowed(Canvas& c, double blur, double dy, double a, F draw) {
  c.save();
  c.setShadowColor(QStringLiteral("rgba(0, 0, 0, %1)").arg(a));
  c.setShadowBlur(blur);
  c.setShadowOffsetY(dy);
  draw();
  c.restore();
}

void text(Canvas& c, const QString& t, double x, double y, const QString& font, const QBrush& b, const QString& align = "center") {
  c.save();
  c.setDirection("rtl");
  c.setTextAlign(align);
  c.setTextBaseline("alphabetic");
  c.setFont(font);
  c.setFill(b);
  c.fillText(t, x, y);
  c.restore();
}

/// A pointed (Moroccan) arch, as a path.
void niche(Canvas& c, double x0, double x1, double yBase, double ySpring) {
  const double mid = (x0 + x1) / 2, r = (x1 - x0) / 2;
  c.moveTo(x0, yBase);
  c.lineTo(x0, ySpring);
  c.bezierCurveTo(x0, ySpring - r * 0.75, mid - r * 0.35, ySpring - r * 1.05, mid, ySpring - r * 1.45);
  c.bezierCurveTo(mid + r * 0.35, ySpring - r * 1.05, x1, ySpring - r * 0.75, x1, ySpring);
  c.lineTo(x1, yBase);
  c.closePath();
}

/// A polylobed arch, as a path.
void lobedArch(Canvas& c, double x0, double x1, double yBase, double ySpring) {
  const double mid = (x0 + x1) / 2, r = (x1 - x0) / 2;
  const int n = 7;
  c.moveTo(x0, yBase);
  c.lineTo(x0, ySpring);
  for (int k = 0; k < n; k++) {
    const double a0 = M_PI + (double(k) / n) * M_PI, a1 = M_PI + (double(k + 1) / n) * M_PI, am = (a0 + a1) / 2;
    c.quadraticCurveTo(mid + std::cos(am) * r * 0.86, ySpring + std::sin(am) * r * 0.95, mid + std::cos(a1) * r, ySpring + std::sin(a1) * r * 1.1);
  }
  c.lineTo(x1, yBase);
  c.closePath();
}

/// The lattice of interlaced lobed arches on Almohad minarets (sebka).
void sebka(Canvas& c, double x, double y, double w, double h, const QColor& col, double s = 16) {
  c.save();
  c.beginPath();
  c.rect(x, y, w, h);
  c.clip();
  strokeWith(c, col);
  c.setLineWidth(1.8);
  c.beginPath();
  for (double yy = y - s; yy < y + h + s; yy += s)
    for (double xx = x - s; xx < x + w + s; xx += s) {
      const double o = (int(std::lround((yy - y) / s)) % 2 != 0) * s / 2;
      c.moveTo(xx + o, yy + s);
      c.lineTo(xx + o, yy + s * 0.55);
      c.quadraticCurveTo(xx + o, yy, xx + o + s / 2, yy - s * 0.1);
      c.quadraticCurveTo(xx + o + s, yy, xx + o + s, yy + s * 0.55);
    }
  c.stroke();
  c.restore();
}

// --- the printed daftars' look: ground, frame, title pieces, band -----------------------

/// Cream to warm gold, a faint lattice of stars, a soft light.
void lightGround(Canvas& c, const QColor& color) {
  QLinearGradient g(0, 0, W, H);
  g.setColorAt(0, QColor("#fffaf0"));
  g.setColorAt(0.55, QColor("#fbefd2"));
  g.setColorAt(1, mix(QColor("#f3d9a0"), color, 0.12));
  c.setFill(QBrush(g));
  c.fillRect(0, 0, W, H);
  const double s = 92;
  c.beginPath();
  for (double y = -s; y < H + s; y += s)
    for (double x = -s + std::fmod(W, s) / 2; x < W + s; x += s) star(c, x, y, 8, s * 0.5, s * 0.5 * 0.7654, M_PI / 8);
  strokeWith(c, rgba(190, 150, 80, 0.18));
  c.setLineWidth(1.4);
  c.stroke();
  QRadialGradient glow(W * 0.35, H * 0.3, H * 0.6, W * 0.35, H * 0.3, 20);
  glow.setColorAt(0, rgba(255, 255, 255, 0.7));
  glow.setColorAt(1, rgba(255, 255, 255, 0));
  c.setFill(QBrush(glow));
  c.fillRect(0, 0, W, H);
}

void rosette(Canvas& c, double x, double y, const QColor& color) {
  c.beginPath();
  star(c, x, y, 8, 15, 9, M_PI / 8);
  c.setFill(gold(x - 15, y - 15, x + 15, y + 15));
  c.fill();
  c.beginPath();
  star(c, x, y, 8, 7, 4, 0);
  fill(c, tone(color, -0.2));
  c.fill();
}

/// A gold double frame inside the page edge, rosettes at its corners.
void frame(Canvas& c, const QColor& color) {
  const double m = 22, bottom = H - 70;
  c.setStroke(gold(0, 0, W, H));
  c.setLineWidth(2.4);
  c.strokeRect(m, m, W - 2 * m, bottom - m);
  c.setLineWidth(0.9);
  c.strokeRect(m + 7, m + 7, W - 2 * m - 14, bottom - m - 14);
  for (const QPointF& p : {QPointF(m + 3, m + 3), QPointF(W - m - 3, m + 3), QPointF(m + 3, bottom - 3), QPointF(W - m - 3, bottom - 3)}) rosette(c, p.x(), p.y(), color);
  for (const QPointF& p : {QPointF(W / 2, m + 3), QPointF(m + 3, (m + bottom) / 2), QPointF(W - m - 3, (m + bottom) / 2)}) {
    c.beginPath();
    star(c, p.x(), p.y(), 8, 8, 4.5, M_PI / 8);
    c.setFill(gold(p.x() - 8, p.y() - 8, p.x() + 8, p.y() + 8));
    c.fill();
  }
}

/// A gold line that swells to a star in the middle (under the title).
void flourish(Canvas& c, double x, double y, double wd, const QColor& color) {
  c.save();
  c.setStroke(gold(x - wd / 2, y, x + wd / 2, y));
  c.setLineCap("round");
  for (double sd : {-1.0, 1.0}) {
    c.setLineWidth(2.2);
    c.beginPath();
    c.moveTo(x + sd * 22, y);
    c.bezierCurveTo(x + sd * wd * 0.2, y - 7, x + sd * wd * 0.35, y + 7, x + sd * wd / 2, y);
    c.stroke();
    c.beginPath();
    c.arc(x + sd * wd / 2, y, 3, 0, TAU);
    c.setFill(gold(x - wd / 2, y, x + wd / 2, y));
    c.fill();
    c.setLineWidth(1.2);
    c.beginPath();
    c.moveTo(x + sd * wd * 0.38, y + 2);
    c.quadraticCurveTo(x + sd * wd * 0.42, y + 14, x + sd * wd * 0.47, y + 8);
    c.stroke();
  }
  c.beginPath();
  star(c, x, y, 8, 12, 6, M_PI / 8);
  c.setFill(gold(x - 12, y - 12, x + 12, y + 12));
  c.fill();
  c.beginPath();
  c.arc(x, y, 3.5, 0, TAU);
  fill(c, tone(color, -0.2));
  c.fill();
  c.restore();
}

/// A banner with folded, notched ends (the subject goes on it).
void ribbon(Canvas& c, double x, double y, double wd, double hh, const QColor& color) {
  const QColor deep = tone(color, -0.35);
  for (double sd : {-1.0, 1.0}) {
    const double ex = x + sd * (wd / 2 + 26);
    c.beginPath();
    poly(c, {{x + sd * (wd / 2 - 10), y - hh / 2 + 10}, {ex, y - hh / 2 + 10}, {ex - sd * 14, y + 10}, {ex, y + hh / 2 + 10}, {x + sd * (wd / 2 - 10), y + hh / 2 + 10}});
    fill(c, deep);
    c.fill();
  }
  QLinearGradient main(0, y - hh / 2, 0, y + hh / 2);
  main.setColorAt(0, tone(color, 0.1));
  main.setColorAt(0.5, color);
  main.setColorAt(1, tone(color, -0.25));
  shadowed(c, 10, 4, 0.3, [&] {
    c.beginPath();
    c.rect(x - wd / 2, y - hh / 2, wd, hh);
    c.setFill(QBrush(main));
    c.fill();
  });
  c.setStroke(gold(x - wd / 2, y, x + wd / 2, y));
  c.setLineWidth(1.5);
  c.strokeRect(x - wd / 2 + 5, y - hh / 2 + 5, wd - 10, hh - 10);
}

/// The teacher's label: a gold frame round an ivory card, a rosette at its side.
void label(Canvas& c, const Box& b, const QColor& color) {
  shadowed(c, 18, 6, 0.3, [&] {
    c.beginPath();
    c.roundRect(b.x, b.y, b.w, b.h, QJSValue(16));
    c.setFill(gold(b.x, b.y, b.x + b.w, b.y + b.h));
    c.fill();
  });
  QLinearGradient iv(0, b.y, 0, b.y + b.h);
  iv.setColorAt(0, QColor("#fffbef"));
  iv.setColorAt(1, QColor("#f5e8c8"));
  c.beginPath();
  c.roundRect(b.x + 5, b.y + 5, b.w - 10, b.h - 10, QJSValue(12));
  c.setFill(QBrush(iv));
  c.fill();
  rosette(c, b.x + b.w - 2, b.y + b.h / 2, color);
}

/// The school year's band at the bottom, a strip of small gold stars above it.
void band(Canvas& c, const QColor& color) {
  fill(c, tone(color, -0.45));
  c.fillRect(0, H - 80, W, 16);
  c.beginPath();
  for (double x = 8; x < W; x += 16) star(c, x, H - 72, 8, 6, 3.6, M_PI / 8);
  c.setFill(gold(0, H - 80, W, H - 64));
  c.fill();
  QLinearGradient g(0, H - 64, 0, H);
  g.setColorAt(0, tone(color, -0.1));
  g.setColorAt(1, tone(color, -0.4));
  c.setFill(QBrush(g));
  c.fillRect(0, H - 64, W, 64);
}

/// The pieces round the details: frame, the rule under the header, the
/// flourish under the title, the ribbon, the label, the band.
void posterDress(Canvas& c, const QColor& color, const PosterLayout& L) {
  frame(c, color);
  c.setStroke(gold(W - 386, 0, W - 56, 0));
  c.setLineWidth(1);
  c.beginPath();
  c.moveTo(W - 386, 124);
  c.lineTo(W - 56, 124);
  c.stroke();
  flourish(c, W / 2, L.titleY + 30, 360, color);
  ribbon(c, W / 2, L.ribbonY, 440, 58, color);
  label(c, L.label, color);
  band(c, color);
}

/// A framed card with «وَقُل رَّبِّ زِدْنِي عِلْمًا» in calligraphy.
void verseCard(Canvas& c, double x, double y, double w, double h, const QColor& color, double angle = -0.035) {
  c.save();
  c.translate(x + w / 2, y + h / 2);
  c.rotate(angle);
  shadowed(c, 24, 10, 0.35, [&] {
    c.setFill(gold(-w / 2, -h / 2, w / 2, h / 2));
    c.fillRect(-w / 2 - 6, -h / 2 - 6, w + 12, h + 12);
  });
  QRadialGradient parch(0, 0, w * 0.7, 0, 0, 20);
  parch.setColorAt(0, QColor("#fffdf5"));
  parch.setColorAt(1, QColor("#f1e2c0"));
  c.setFill(QBrush(parch));
  c.fillRect(-w / 2, -h / 2, w, h);
  grain(c, -w / 2, -h / 2, w, h, 700, 13, 0.05);
  strokeWith(c, tone(color, -0.2));
  c.setLineWidth(6);
  c.strokeRect(-w / 2 + 12, -h / 2 + 12, w - 24, h - 24);
  c.setStroke(gold(-w / 2, -h / 2, w / 2, h / 2));
  c.setLineWidth(1.2);
  c.strokeRect(-w / 2 + 7, -h / 2 + 7, w - 14, h - 14);
  c.strokeRect(-w / 2 + 17, -h / 2 + 17, w - 34, h - 34);
  for (const QPointF& p : {QPointF(-w / 2 + 12, -h / 2 + 12), QPointF(w / 2 - 12, -h / 2 + 12), QPointF(-w / 2 + 12, h / 2 - 12), QPointF(w / 2 - 12, h / 2 - 12)}) rosette(c, p.x(), p.y(), color);
  QRadialGradient wash(0, 0, w * 0.5, 0, 0, 10);
  wash.setColorAt(0, withAlpha(color, 0.12));
  wash.setColorAt(1, withAlpha(color, 0));
  c.setFill(QBrush(wash));
  c.fillRect(-w / 2 + 20, -h / 2 + 20, w - 40, h - 40);
  text(c, QStringLiteral("وَقُل رَّبِّ"), 0, -12, QStringLiteral("62px \"Aref Ruqaa\""), QBrush(tone(color, -0.45)));
  text(c, QStringLiteral("زِدْنِي عِلْمًا"), 0, 58, QStringLiteral("70px \"Aref Ruqaa\""), QBrush(tone(color, -0.15)));
  text(c, QStringLiteral("﴿ سورة طه · ١١٤ ﴾"), 0, h / 2 - 30, QStringLiteral("15px \"Amiri\""), QBrush(QColor("#7a6a50")));
  c.restore();
}

// --- Hassan Tower -----------------------------------------------------------------------

void drawHassan(Canvas& c, const QColor& color) {
  lightGround(c, color);
  const double base = H - 80;
  // The evening sun behind the tower, two birds.
  {
    QRadialGradient sun(575, 600, 330, 575, 600, 10);
    sun.setColorAt(0, rgba(255, 205, 120, 0.95));
    sun.setColorAt(0.35, rgba(255, 190, 110, 0.45));
    sun.setColorAt(1, rgba(255, 190, 110, 0));
    c.setFill(QBrush(sun));
    c.fillRect(0, 280, W, base - 280);
    strokeWith(c, rgba(80, 50, 30, 0.55));
    c.setLineWidth(2);
    c.setLineCap("round");
    for (const auto& [bx, by, s] : {std::array<double, 3>{700, 470, 1}, std::array<double, 3>{728, 452, 0.7}}) {
      c.beginPath();
      c.moveTo(bx - 12 * s, by);
      c.quadraticCurveTo(bx - 5 * s, by - 7 * s, bx, by);
      c.quadraticCurveTo(bx + 5 * s, by - 7 * s, bx + 12 * s, by);
      c.stroke();
    }
  }
  // The square: stone flags in perspective.
  const double py = base - 70;
  {
    QLinearGradient plaza(0, py, 0, base);
    plaza.setColorAt(0, QColor("#ead7b2"));
    plaza.setColorAt(1, QColor("#d9bf90"));
    c.setFill(QBrush(plaza));
    c.fillRect(0, py, W, base - py);
    strokeWith(c, rgba(150, 115, 70, 0.35));
    c.setLineWidth(1);
    c.beginPath();
    for (int k = -12; k <= 12; k++) {
      c.moveTo(W / 2 + k * 30, py);
      c.lineTo(W / 2 + k * 90, base);
    }
    for (double t : {0.18, 0.4, 0.7}) {
      c.moveTo(0, py + (base - py) * t);
      c.lineTo(W, py + (base - py) * t);
    }
    c.stroke();
  }
  // The tower: a lit face, a shaded side, its courses, carved panels.
  const double tx = 470, tw = 210, top = 470, side = 50;
  QLinearGradient face(tx, 0, tx + tw, 0);
  face.setColorAt(0, QColor("#c98d55"));
  face.setColorAt(0.55, QColor("#e3ac72"));
  face.setColorAt(1, QColor("#d39a62"));
  shadowed(c, 30, 8, 0.25, [&] {
    c.setFill(QBrush(face));
    c.fillRect(tx, top, tw, py - top + 6);
  });
  QLinearGradient sideG(tx + tw, 0, tx + tw + side, 0);
  sideG.setColorAt(0, QColor("#9a6234"));
  sideG.setColorAt(1, QColor("#7d4d28"));
  auto sidePath = [&] { poly(c, {{tx + tw, top}, {tx + tw + side, top + 20}, {tx + tw + side, py + 12}, {tx + tw, py + 6}}); };
  c.beginPath();
  sidePath();
  c.setFill(QBrush(sideG));
  c.fill();
  c.save();
  c.beginPath();
  c.rect(tx, top, tw + side, py - top + 12);
  c.clip();
  strokeWith(c, rgba(110, 65, 30, 0.18));
  c.setLineWidth(1);
  c.beginPath();
  for (double y = top + 12; y < py; y += 13) {
    c.moveTo(tx, y);
    c.lineTo(tx + tw, y);
  }
  c.stroke();
  grain(c, tx, top, tw + side, py - top, 1400, 4, 0.08);
  c.restore();
  // The cornice and its crenels.
  fill(c, QColor("#b57a44"));
  c.fillRect(tx - 6, top - 8, tw + 12, 10);
  fill(c, QColor("#d9a26a"));
  for (int k = 0; k < 7; k++) c.fillRect(tx - 4 + k * (tw + 8) / 7 + 3, top - 22, (tw + 8) / 7 - 8, 14);
  // Upper tier: small lobed arches.
  fill(c, rgba(105, 60, 25, 0.55));
  for (int k = 0; k < 4; k++) {
    const double ax = tx + 22 + k * 44;
    c.beginPath();
    lobedArch(c, ax, ax + 30, top + 80, top + 48);
    c.fill();
  }
  // The great panel: a lobed arch with the lattice in it.
  const double gx0 = tx + 28, gx1 = tx + tw - 28, gBase = top + 300, gSpring = top + 165;
  c.beginPath();
  lobedArch(c, gx0 - 8, gx1 + 8, gBase + 8, gSpring);
  fill(c, rgba(120, 70, 30, 0.22));
  c.fill();
  c.save();
  c.beginPath();
  lobedArch(c, gx0, gx1, gBase, gSpring);
  c.clip();
  fill(c, rgba(120, 70, 30, 0.15));
  c.fillRect(gx0, top, gx1 - gx0, gBase - top);
  sebka(c, gx0, gSpring - 80, gx1 - gx0, gBase - gSpring + 80, rgba(105, 58, 24, 0.6), 18);
  c.restore();
  c.beginPath();
  lobedArch(c, gx0, gx1, gBase, gSpring);
  strokeWith(c, rgba(105, 58, 24, 0.65));
  c.setLineWidth(2);
  c.stroke();
  // Lower tier: a window under a horseshoe arch.
  {
    const double wx = tx + tw / 2, wy = top + 360;
    fill(c, rgba(80, 45, 18, 0.7));
    c.beginPath();
    c.moveTo(wx - 18, wy + 50);
    c.lineTo(wx - 18, wy + 10);
    c.arc(wx, wy + 10, 18, M_PI * 0.9, M_PI * 2.1);
    c.lineTo(wx + 18, wy + 50);
    c.closePath();
    c.fill();
  }
  // The side face: its panel in shadow.
  c.save();
  c.beginPath();
  sidePath();
  c.clip();
  sebka(c, tx + tw + 8, gSpring - 40, side - 16, gBase - gSpring + 40, rgba(60, 30, 10, 0.4), 14);
  c.restore();
  // The field of columns: a far row and a near one, their shadows on the square.
  struct Row {
    int row;
    double y0, sc;
    int n;
    double x0, gap;
  };
  for (const Row& r : {Row{0, py + 6, 0.7, 10, 20, 44}, Row{1, py + 40, 1, 8, 6, 56}}) {
    for (int k = 0; k < r.n; k++) {
      const double cx = r.x0 + k * r.gap, ch = (60 + ((k * 37 + r.row * 13) % 70)) * r.sc, cw = 20 * r.sc;
      if (cx > tx - 10 && r.row == 0) continue;
      fill(c, rgba(90, 60, 30, 0.2));
      c.beginPath();
      poly(c, {{cx + cw, r.y0}, {cx + cw + ch * 0.5, r.y0 + 8 * r.sc}, {cx + ch * 0.5, r.y0 + 8 * r.sc}, {cx, r.y0}});
      c.fill();
      QLinearGradient colG(cx, 0, cx + cw, 0);
      colG.setColorAt(0, QColor("#f6e8cc"));
      colG.setColorAt(0.55, QColor("#e8d2aa"));
      colG.setColorAt(1, QColor("#c6a878"));
      c.setFill(QBrush(colG));
      c.fillRect(cx, r.y0 - ch, cw, ch);
      fill(c, QColor("#d6bd92"));
      c.fillRect(cx - 3 * r.sc, r.y0 - ch - 6 * r.sc, cw + 6 * r.sc, 6 * r.sc);
      c.fillRect(cx - 2 * r.sc, r.y0 - 6 * r.sc, cw + 4 * r.sc, 6 * r.sc);
    }
  }
  verseCard(c, 66, 470, 340, 236, color);
  posterDress(c, color, posterLayout("hassan"));
}

// --- Koutoubia --------------------------------------------------------------------------

/// A palm leaf: a curved, tapering blade with its midrib.
void frond(Canvas& c, double x, double y, double a, double len, double wd, const QColor& col) {
  const double ex = x + std::cos(a) * len, ey = y + std::sin(a) * len + len * 0.35;
  const double mx = x + std::cos(a) * len * 0.55, my = y + std::sin(a) * len * 0.55 - len * 0.12;
  const double nx = -std::sin(a) * wd, ny = std::cos(a) * wd;
  c.beginPath();
  c.moveTo(x, y);
  c.quadraticCurveTo(mx + nx, my + ny, ex, ey);
  c.quadraticCurveTo(mx - nx, my - ny, x, y);
  fill(c, col);
  c.fill();
  strokeWith(c, rgba(20, 50, 25, 0.5));
  c.setLineWidth(1);
  c.beginPath();
  c.moveTo(x, y);
  c.quadraticCurveTo(mx, my, ex, ey);
  c.stroke();
}

void palm(Canvas& c, double x, double base, double hgt, double s) {
  const double tx = x + 10 * s, ty = base - hgt;
  c.save();
  c.setLineCap("round");
  strokeWith(c, QColor("#7a5532"));
  c.setLineWidth(9 * s);
  c.beginPath();
  c.moveTo(x, base);
  c.quadraticCurveTo(x + 18 * s, base - hgt * 0.5, tx, ty);
  c.stroke();
  strokeWith(c, rgba(60, 35, 15, 0.5));
  c.setLineWidth(1.2);
  c.beginPath();
  for (double t = 0.05; t < 1; t += 0.06) {
    const double px = x + (tx - x) * t + std::sin(t * M_PI) * 9 * s, py = base + (ty - base) * t;
    c.moveTo(px - 4 * s, py);
    c.lineTo(px + 4 * s, py - 2);
  }
  c.stroke();
  c.restore();
  const QColor greens[] = {QColor("#2f6b3a"), QColor("#3d8a4a"), QColor("#2a5e34"), QColor("#4a9a56")};
  for (int k = 0; k < 11; k++) frond(c, tx, ty, -M_PI + (k / 10.0) * M_PI + (k % 2) * 0.08, (64 + (k % 3) * 10) * s, 9 * s, greens[k % 4]);
  c.beginPath();
  c.arc(tx, ty + 4, 6 * s, 0, TAU);
  fill(c, QColor("#8a5a2a"));
  c.fill();
}

void drawKoutoubia(Canvas& c, const QColor& color) {
  lightGround(c, color);
  const double base = H - 80;
  {
    QRadialGradient sun(560, 760, 360, 560, 760, 10);
    sun.setColorAt(0, rgba(255, 180, 120, 0.75));
    sun.setColorAt(0.4, rgba(255, 175, 130, 0.35));
    sun.setColorAt(1, rgba(255, 175, 130, 0));
    c.setFill(QBrush(sun));
    c.fillRect(0, 300, W, base - 300);
  }
  // The Atlas: two ranges, snow on the far peaks.
  {
    const std::vector<QPointF> far = {{0, 830}, {80, 770}, {170, 800}, {270, 720}, {360, 780}, {460, 700}, {560, 760}, {650, 710}, {W, 780}};
    const std::vector<QPointF> nearer = {{0, 880}, {120, 830}, {230, 860}, {330, 810}, {440, 855}, {560, 815}, {700, 860}, {W, 835}};
    const std::pair<const std::vector<QPointF>*, std::pair<const char*, const char*>> ranges[] = {{&far, {"#b6a6c9", "#d8cbd6"}}, {&nearer, {"#9a86ad", "#c9b6c4"}}};
    for (const auto& [pts, cols] : ranges) {
      c.beginPath();
      c.moveTo(0, base);
      for (const QPointF& p : *pts) c.lineTo(p.x(), p.y());
      c.lineTo(W, base);
      c.closePath();
      QLinearGradient mg(0, 700, 0, base);
      mg.setColorAt(0, QColor(cols.first));
      mg.setColorAt(1, QColor(cols.second));
      c.setFill(QBrush(mg));
      c.fill();
    }
    fill(c, rgba(255, 255, 255, 0.9));
    for (const QPointF& p : {QPointF(270, 720), QPointF(460, 700), QPointF(650, 710)}) {
      const double x = p.x(), y = p.y();
      c.beginPath();
      poly(c, {{x - 22, y + 18}, {x, y}, {x + 22, y + 18}, {x + 9, y + 13}, {x + 3, y + 21}, {x - 6, y + 14}});
      c.fill();
    }
  }
  {
    QLinearGradient gr(0, base - 40, 0, base);
    gr.setColorAt(0, QColor("#e2c69a"));
    gr.setColorAt(1, QColor("#cfae7c"));
    c.setFill(QBrush(gr));
    c.fillRect(0, base - 40, W, 40);
  }
  // The minaret: lit face, shaded side, its lattice, green tiles, the lantern, dome and copper balls.
  const double tx = 480, tw = 160, top = 600, side = 38, foot = base - 30;
  QLinearGradient face(tx, 0, tx + tw, 0);
  face.setColorAt(0, QColor("#c97a4e"));
  face.setColorAt(0.6, QColor("#e29a6b"));
  face.setColorAt(1, QColor("#d08458"));
  shadowed(c, 30, 8, 0.25, [&] {
    c.setFill(QBrush(face));
    c.fillRect(tx, top, tw, foot - top);
  });
  fill(c, QColor("#a65c34"));
  c.beginPath();
  poly(c, {{tx + tw, top}, {tx + tw + side, top + 14}, {tx + tw + side, foot + 6}, {tx + tw, foot}});
  c.fill();
  c.save();
  c.beginPath();
  c.rect(tx, top, tw + side, foot - top + 6);
  c.clip();
  strokeWith(c, rgba(110, 55, 25, 0.15));
  c.setLineWidth(1);
  c.beginPath();
  for (double y = top + 12; y < foot; y += 12) {
    c.moveTo(tx, y);
    c.lineTo(tx + tw, y);
  }
  c.stroke();
  grain(c, tx, top, tw + side, foot - top, 1100, 8, 0.08);
  c.restore();
  fill(c, QColor("#2f7a5a"));
  c.fillRect(tx, top + 16, tw, 18);
  fill(c, QColor("#e8dcc0"));
  c.beginPath();
  for (double x = tx + 5; x < tx + tw - 4; x += 14) star(c, x + 4, top + 25, 4, 5, 2.4, 0);
  c.fill();
  c.beginPath();
  lobedArch(c, tx + 26, tx + tw - 26, foot - 30, top + 110);
  strokeWith(c, rgba(110, 55, 25, 0.6));
  c.setLineWidth(2);
  c.stroke();
  c.save();
  c.beginPath();
  lobedArch(c, tx + 26, tx + tw - 26, foot - 30, top + 110);
  c.clip();
  fill(c, rgba(120, 60, 30, 0.15));
  c.fillRect(tx, top, tw, foot - top);
  sebka(c, tx + 26, top + 60, tw - 52, foot - top, rgba(110, 55, 25, 0.5), 16);
  c.restore();
  fill(c, QColor("#d98f60"));
  for (int k = 0; k < 6; k++) c.fillRect(tx - 4 + k * (tw + 8) / 6 + 3, top - 18, (tw + 8) / 6 - 8, 18);
  fill(c, QColor("#b46a3e"));
  c.fillRect(tx - 6, top - 4, tw + 12, 8);
  const double lw = 64, lx = tx + (tw - lw) / 2;
  c.setFill(QBrush(face));
  c.fillRect(lx, top - 104, lw, 86);
  fill(c, QColor("#2f7a5a"));
  c.fillRect(lx, top - 96, lw, 8);
  fill(c, rgba(80, 40, 15, 0.6));
  c.beginPath();
  lobedArch(c, lx + 18, lx + lw - 18, top - 26, top - 56);
  c.fill();
  QLinearGradient dome(lx, 0, lx + lw, 0);
  dome.setColorAt(0, QColor("#1f6a4c"));
  dome.setColorAt(0.5, QColor("#4aa37c"));
  dome.setColorAt(1, QColor("#1b5c42"));
  c.setFill(QBrush(dome));
  c.beginPath();
  c.moveTo(lx - 6, top - 104);
  c.quadraticCurveTo(lx + lw / 2, top - 150, lx + lw + 6, top - 104);
  c.closePath();
  c.fill();
  strokeWith(c, QColor("#8a6a30"));
  c.setLineWidth(3);
  c.beginPath();
  c.moveTo(lx + lw / 2, top - 136);
  c.lineTo(lx + lw / 2, top - 222);
  c.stroke();
  for (const auto& [y, r] : {std::pair<double, double>{top - 156, 11}, {top - 181, 8.5}, {top - 202, 6}}) {
    c.beginPath();
    c.arc(lx + lw / 2, y, r, 0, TAU);
    c.setFill(gold(lx, y - r, lx + lw, y + r));
    c.fill();
  }
  palm(c, 452, base - 6, 230, 1.0);
  palm(c, 700, base - 6, 210, 0.9);
  palm(c, 752, base - 6, 270, 1.05);
  verseCard(c, 66, 470, 340, 236, color);
  posterDress(c, color, posterLayout("koutoubia"));
}

// --- an arch with lanterns --------------------------------------------------------------

void lantern(Canvas& c, double x, double y, double s, double lit) {
  fill(c, QColor("#8a6a30"));
  for (double yy = y - 210 * s; yy < y - 64 * s; yy += 9) {
    c.beginPath();
    c.ellipse(x, yy, 2.4, 4, 0, 0, TAU);
    c.fill();
  }
  QRadialGradient glow(x, y, 150 * s, x, y, 4);
  glow.setColorAt(0, rgba(255, 196, 100, lit));
  glow.setColorAt(1, rgba(255, 196, 100, 0));
  c.setFill(QBrush(glow));
  c.beginPath();
  c.arc(x, y, 150 * s, 0, TAU);
  c.fill();
  auto body = [&] {
    c.moveTo(x - 16 * s, y - 44 * s);
    c.lineTo(x + 16 * s, y - 44 * s);
    c.bezierCurveTo(x + 34 * s, y - 20 * s, x + 36 * s, y + 18 * s, x + 16 * s, y + 46 * s);
    c.lineTo(x - 16 * s, y + 46 * s);
    c.bezierCurveTo(x - 36 * s, y + 18 * s, x - 34 * s, y - 20 * s, x - 16 * s, y - 44 * s);
    c.closePath();
  };
  QRadialGradient inner(x, y, 40 * s, x, y, 2);
  inner.setColorAt(0, QColor("#fff2c8"));
  inner.setColorAt(1, QColor("#ffb850"));
  c.beginPath();
  body();
  c.setFill(QBrush(inner));
  c.fill();
  // The pierced brass: small stars cut through it.
  c.save();
  c.beginPath();
  body();
  c.clip();
  c.beginPath();
  c.rect(x - 40 * s, y - 50 * s, 80 * s, 100 * s);
  int j = 0;
  for (double yy = y - 36 * s; yy < y + 44 * s; yy += 11 * s, j++)
    for (double xx = x - 30 * s; xx < x + 32 * s; xx += 11 * s) star(c, xx + (j % 2) * 5.5 * s, yy, 8, 3.8 * s, 2.3 * s, M_PI / 8);
  QLinearGradient brass(x - 36 * s, 0, x + 36 * s, 0);
  brass.setColorAt(0, QColor("#6e4f1c"));
  brass.setColorAt(0.45, QColor("#c9a24e"));
  brass.setColorAt(1, QColor("#5e4318"));
  c.setFill(QBrush(brass));
  c.fill("evenodd");
  c.restore();
  c.setFill(gold(x - 20, 0, x + 20, 0));
  c.beginPath();
  c.moveTo(x - 20 * s, y - 44 * s);
  c.quadraticCurveTo(x, y - 76 * s, x + 20 * s, y - 44 * s);
  c.closePath();
  c.fill();
  c.beginPath();
  c.arc(x, y - 70 * s, 5 * s, 0, TAU);
  c.fill();
  c.fillRect(x - 18 * s, y + 44 * s, 36 * s, 5 * s);
  c.beginPath();
  c.moveTo(x - 10 * s, y + 49 * s);
  c.lineTo(x, y + 64 * s);
  c.lineTo(x + 10 * s, y + 49 * s);
  c.closePath();
  c.fill();
}

void drawQandil(Canvas& c, const QColor& color) {
  lightGround(c, color);
  const double x0 = 232, x1 = W - 232, base = 840, spring = 690, mid = W / 2, r = (x1 - x0) / 2;
  auto arch = [&](double k) {
    c.moveTo(x0 - k, base);
    c.lineTo(x0 - k, spring);
    c.bezierCurveTo(x0 - k, spring - r * 0.8, mid - r * 0.35, spring - r * 1.05 - k, mid, spring - r * 1.42 - k);
    c.bezierCurveTo(mid + r * 0.35, spring - r * 1.05 - k, x1 + k, spring - r * 0.8, x1 + k, spring);
    c.lineTo(x1 + k, base);
    c.closePath();
  };
  {
    QRadialGradient light(mid, 640, 360, mid, 640, 40);
    light.setColorAt(0, rgba(255, 220, 150, 0.5));
    light.setColorAt(1, rgba(255, 220, 150, 0));
    c.setFill(QBrush(light));
    c.fillRect(0, 300, W, 700);
  }
  // The zellige round the arch: small glazed stars, white grout.
  shadowed(c, 24, 8, 0.3, [&] {
    c.beginPath();
    arch(44);
    fill(c, QColor("#f4efe3"));
    c.fill();
  });
  c.save();
  c.beginPath();
  arch(44);
  c.clip();
  {
    const double g = 20;
    const QColor pal[] = {color, QColor("#1c6b52"), tone(color, -0.4)};
    int j = 0;
    for (double y = 380; y < base + g; y += g, j++) {
      int i = 0;
      for (double x = x0 - 60; x < x1 + 60; x += g, i++) {
        c.beginPath();
        star(c, x, y, 8, g * 0.46, g * 0.46 * 0.72, M_PI / 8);
        const QColor b = pal[(i + j) % 3];
        QLinearGradient t(x - g / 2, y - g / 2, x + g / 2, y + g / 2);
        t.setColorAt(0, tone(b, 0.25));
        t.setColorAt(1, tone(b, -0.2));
        c.setFill(QBrush(t));
        c.fill();
      }
    }
    // The gold hearts, as one path.
    c.beginPath();
    for (double y = 380; y < base + g; y += g)
      for (double x = x0 - 60; x < x1 + 60; x += g) star(c, x, y, 8, g * 0.15, g * 0.09, 0);
    fill(c, QColor("#d8a43c"));
    c.fill();
  }
  c.restore();
  c.beginPath();
  arch(14);
  c.setFill(gold(x0, 380, x1, base));
  c.fill();
  QRadialGradient niche(mid, 700, 320, mid, 560, 20);
  niche.setColorAt(0, tone(color, -0.2));
  niche.setColorAt(1, tone(color, -0.65));
  c.beginPath();
  arch(4);
  c.setFill(QBrush(niche));
  c.fill();
  c.save();
  c.beginPath();
  arch(4);
  c.clip();
  c.beginPath();
  int row = 0;
  for (double y = 420; y < base; y += 30, row++)
    for (double x = x0; x < x1 + 30; x += 30) star(c, x + (row % 2) * 15, y, 8, 10, 6.5, M_PI / 8);
  strokeWith(c, rgba(233, 199, 102, 0.18));
  c.setLineWidth(1);
  c.stroke();
  c.restore();
  shadowed(c, 8, 3, 0.5, [&] {
    text(c, QStringLiteral("وَقُل رَّبِّ"), mid, 676, QStringLiteral("54px \"Aref Ruqaa\""), gold(x0, 620, x1, 700));
    text(c, QStringLiteral("زِدْنِي عِلْمًا"), mid, 744, QStringLiteral("62px \"Aref Ruqaa\""), gold(x0, 690, x1, 760));
  });
  text(c, QStringLiteral("﴿ سورة طه · ١١٤ ﴾"), mid, 792, QStringLiteral("15px \"Amiri\""), QBrush(rgba(255, 240, 200, 0.85)));
  // The marble steps.
  for (const auto& [k, sw] : {std::pair<int, double>{0, 58}, {1, 84}}) {
    const double sh = 14;
    QLinearGradient st(0, base + k * sh, 0, base + (k + 1) * sh);
    st.setColorAt(0, QColor("#fbf8f0"));
    st.setColorAt(1, QColor("#ddd3c0"));
    shadowed(c, 8, 3, 0.25, [&] {
      c.setFill(QBrush(st));
      c.fillRect(x0 - sw, base + k * sh, x1 - x0 + 2 * sw, sh);
    });
  }
  lantern(c, 108, 650, 1.15, 0.65);
  lantern(c, W - 108, 700, 0.95, 0.6);
  for (const auto& p : {std::array<double, 3>{120, 430, 7}, std::array<double, 3>{690, 470, 6}, std::array<double, 3>{170, 900, 5}, std::array<double, 3>{650, 920, 6}}) {
    c.beginPath();
    star(c, p[0], p[1], 4, p[2], p[2] * 0.28, 0);
    c.setFill(gold(p[0] - p[2], p[1] - p[2], p[0] + p[2], p[1] + p[2]));
    c.fill();
  }
  posterDress(c, color, posterLayout("qandil"));
}

// --- Golden night -----------------------------------------------------------------------

/// Star-and-cross strapwork over the page (as one path), a star on (ox, oy).
void lattice8(Canvas& c, double g, double ox, double oy) {
  c.beginPath();
  const double x0 = ox - std::ceil(ox / g) * g, y0 = oy - std::ceil(oy / g) * g;
  for (double y = y0 - g; y <= H + g; y += g)
    for (double x = x0 - g; x <= W + g; x += g) star(c, x, y, 8, g * 0.5, g * 0.5 * 0.7654, M_PI / 8);
}

/// A cartouche with a pointed-arch top.
void archPanel(Canvas& c, const Box& p, double r) {
  const double top = p.y, mid = p.x + p.w / 2;
  c.moveTo(p.x, p.y + p.h);
  c.lineTo(p.x, top + r);
  c.bezierCurveTo(p.x, top + r * 0.35, mid - p.w * 0.22, top + r * 0.12, mid, top - r * 0.35);
  c.bezierCurveTo(mid + p.w * 0.22, top + r * 0.12, p.x + p.w, top + r * 0.35, p.x + p.w, top + r);
  c.lineTo(p.x + p.w, p.y + p.h);
  c.closePath();
}
Box inset(const Box& p, double d) { return {p.x + d, p.y + d, p.w - 2 * d, p.h - 2 * d}; }

const Box kNight{147, 470, 500, 560};

void drawNight(Canvas& c, const QColor& color) {
  QRadialGradient sky(W / 2, H * 0.45, H * 0.85, W / 2, H * 0.25, 40);
  sky.setColorAt(0, tone(color, -0.15));
  sky.setColorAt(0.55, tone(color, -0.55));
  sky.setColorAt(1, tone(color, -0.82));
  c.setFill(QBrush(sky));
  c.fillRect(0, 0, W, H);
  const double g = 118, cx = W / 2, cy = 250;
  c.setLineJoin("round");
  lattice8(c, g, cx, cy);
  strokeWith(c, rgba(233, 199, 102, 0.16));
  c.setLineWidth(7);
  c.stroke();
  strokeWith(c, rgba(0, 0, 0, 0.25));
  c.setLineWidth(3);
  c.stroke();
  c.save();
  QRadialGradient glow(cx, cy, 420, cx, cy, 0);
  glow.setColorAt(0, rgba(255, 214, 120, 0.55));
  glow.setColorAt(0.45, rgba(255, 200, 90, 0.16));
  glow.setColorAt(1, rgba(255, 200, 90, 0));
  c.setFill(QBrush(glow));
  c.fillRect(0, 0, W, H);
  c.beginPath();
  c.arc(cx, cy, 400, 0, TAU);
  c.clip();
  lattice8(c, g, cx, cy);
  c.setStroke(gold(0, 0, W, H));
  c.setGlobalAlpha(0.55);
  c.setLineWidth(5);
  c.stroke();
  c.setGlobalAlpha(1);
  c.restore();
  // Stars in the sky.
  Rng r(11);
  for (int i = 0; i < 120; i++) {
    const double x = r() * W, y = r() * H, s = 0.6 + r() * 1.8, a = 0.2 + r() * 0.5;
    fill(c, rgba(255, 236, 190, a));
    c.beginPath();
    c.arc(x, y, s, 0, TAU);
    c.fill();
  }
  // The rosette: a 16-point star and its petals, in gold.
  shadowed(c, 40, 10, 0.5, [&] {
    c.beginPath();
    star(c, cx, cy, 16, 176, 128, 0);
    fill(c, tone(color, -0.6));
    c.fill();
  });
  struct Ring {
    int n;
    double r1, r2, turn, fillTone, lw;
  };
  for (const Ring& k : {Ring{16, 176, 128, 0, 1, 6}, Ring{16, 150, 118, M_PI / 16, -0.4, 3}, Ring{8, 108, 70, 0, 1, 5}, Ring{8, 92, 60, M_PI / 8, -0.2, 3}, Ring{16, 52, 34, 0, 1, 3}}) {
    c.beginPath();
    star(c, cx, cy, k.n, k.r1, k.r2, k.turn);
    if (k.fillTone < 0) {
      fill(c, tone(color, k.fillTone));
      c.fill();
    }
    c.setStroke(gold(cx - k.r1, cy - k.r1, cx + k.r1, cy + k.r1));
    c.setLineWidth(k.lw);
    c.stroke();
  }
  c.beginPath();
  c.arc(cx, cy, 24, 0, TAU);
  c.setFill(gold(cx - 24, cy - 24, cx + 24, cy + 24));
  c.fill();
  c.beginPath();
  star(c, cx, cy, 8, 16, 9, M_PI / 8);
  fill(c, tone(color, -0.55));
  c.fill();
  // A fine gold frame, stars at its corners.
  c.setStroke(gold(0, 0, W, H));
  for (const auto& [m, lw] : {std::pair<double, double>{26, 2.5}, {36, 1}}) {
    c.setLineWidth(lw);
    c.strokeRect(m, m, W - 2 * m, H - 2 * m);
  }
  for (const QPointF& p : {QPointF(31, 31), QPointF(W - 31, 31), QPointF(31, H - 31), QPointF(W - 31, H - 31)}) {
    c.beginPath();
    star(c, p.x(), p.y(), 8, 13, 7, M_PI / 8);
    c.setFill(gold(p.x() - 13, p.y() - 13, p.x() + 13, p.y() + 13));
    c.fill();
  }
  // The cartouche.
  const Box& p = kNight;
  shadowed(c, 30, 14, 0.55, [&] {
    c.beginPath();
    archPanel(c, p, 70);
    fill(c, QColor("#fbf6ea"));
    c.fill();
  });
  QLinearGradient paper(0, p.y, 0, p.y + p.h);
  paper.setColorAt(0, QColor("#fffaf0"));
  paper.setColorAt(1, QColor("#f3ead6"));
  c.beginPath();
  archPanel(c, p, 70);
  c.setFill(QBrush(paper));
  c.fill();
  c.setStroke(gold(p.x, p.y, p.x + p.w, p.y + p.h));
  c.beginPath();
  archPanel(c, inset(p, 12), 60);
  c.setLineWidth(3);
  c.stroke();
  c.beginPath();
  archPanel(c, inset(p, 19), 54);
  c.setLineWidth(1);
  c.stroke();
  c.beginPath();
  star(c, W / 2, p.y - 6, 8, 12, 7, M_PI / 8);
  c.setFill(gold(W / 2 - 12, p.y - 18, W / 2 + 12, p.y + 6));
  c.fill();
}

}  // namespace

const std::vector<CoverDesign>& daftarCoverDesigns() {
  static const std::vector<CoverDesign> d = {
      {"hassan", "Hassan Tower", "cover-hassan"},
      {"koutoubia", "Koutoubia", "cover-koutoubia"},
      {"qandil", "Arch & lanterns", "cover-qandil"},
      {"nuit", "Golden night", "cover-nuit"},
      // The covers with a panel for the details, drawn in Covers.cpp.
      {"zellige", "Zellige", "cover-zellige"},
      {"berber", "Amazigh rug", "cover-berber"},
      {"tajlid", "Leather & gold", "cover-tajlid"},
      {"andalus", "Andalusian", "cover-andalus"},
      {"banded", "Modern zellige", "cover-banded"},
  };
  return d;
}

bool isPosterCover(const QString& design) { return design == "hassan" || design == "koutoubia" || design == "qandil"; }

PosterLayout posterLayout(const QString& design) {
  if (design == "qandil") return {235, 327, {(W - 310) / 2, 898, 310, 88}};
  return {235, 327, {72, 760, 310, 88}};
}

Box nightPanel(double w, double h) { return {kNight.x * w / W, kNight.y * h / H, kNight.w * w / W, kNight.h * h / H}; }

bool drawDaftarCover(Canvas& c, const QString& design, double w, double h, const QString& color) {
  if (design != "nuit" && !isPosterCover(design)) return false;
  c.save();
  c.scale(w / W, h / H);
  const QColor k = hex(color);
  if (design == "nuit") drawNight(c, k);
  else if (design == "hassan") drawHassan(c, k);
  else if (design == "koutoubia") drawKoutoubia(c, k);
  else drawQandil(c, k);
  c.restore();
  return true;
}

}  // namespace draw
