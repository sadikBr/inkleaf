#include "Covers.h"

#include <QBrush>
#include <QRegularExpression>
#include <array>
#include <cmath>
#include <cstdint>

#include "../Canvas.h"
#include "DaftarCovers.h"
#include "Fonts.h"

namespace draw {
namespace {

double jsRound(double v) { return std::floor(v + 0.5); }

/// A small seeded random generator (same cover, same pattern).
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

using Seg = std::array<double, 4>;

void roundRect(Canvas& c, double x, double y, double w, double h, double r) {
  c.moveTo(x + r, y);
  c.lineTo(x + w - r, y);
  c.quadraticCurveTo(x + w, y, x + w, y + r);
  c.lineTo(x + w, y + h - r);
  c.quadraticCurveTo(x + w, y + h, x + w - r, y + h);
  c.lineTo(x + r, y + h);
  c.quadraticCurveTo(x, y + h, x, y + h - r);
  c.lineTo(x, y + r);
  c.quadraticCurveTo(x, y, x + r, y);
  c.closePath();
}

void fillRound(Canvas& c, const Box& b, double r, const QString& style) {
  c.setFill(style);
  c.beginPath();
  roundRect(c, b.x, b.y, b.w, b.h, r);
  c.fill();
}

/// A soft drop shadow under a rounded box (a few faint layers).
void softShadow(Canvas& c, const Box& b, double r, double dy = 4) {
  for (int k = 3; k >= 1; k--) fillRound(c, {b.x - k + 1, b.y - k + dy, b.w + 2 * k - 2, b.h + 2 * k}, r + k, "rgba(0, 0, 0, 0.07)");
}

/// Many parallel lines as one stroke.
void lines(Canvas& c, const std::vector<Seg>& segs, const QString& style, double width, std::initializer_list<qreal> dash = {}) {
  if (segs.empty()) return;
  c.save();
  c.setStroke(style);
  c.setLineWidth(width);
  c.setDash(dash);
  c.beginPath();
  for (const Seg& s : segs) {
    c.moveTo(s[0], s[1]);
    c.lineTo(s[2], s[3]);
  }
  c.stroke();
  c.restore();
}

QString alphaCss(const char* rgb, double a) { return QString("rgba(%1, %2)").arg(rgb, jsNumber(a)); }

/// Fine cross threads (cloth texture).
void linen(Canvas& c, double w, double h, double alpha) {
  std::vector<Seg> light, dark;
  int i = 0;
  for (double y = 1.5; y < h; y += 2.6, i++) (i % 2 ? light : dark).push_back({0, y, w, y});
  i = 0;
  for (double x = 1.5; x < w; x += 2.6, i++) (i % 2 ? light : dark).push_back({x, 0, x, h});
  lines(c, light, alphaCss("255, 255, 255", alpha), 0.8);
  lines(c, dark, alphaCss("0, 0, 0", alpha), 0.8);
}

/// A soft sheen from the top-left (many faint layers).
void sheen(Canvas& c, double w, double h, double strength = 0.0065) {
  c.save();
  c.setFill(alphaCss("255, 255, 255", strength));
  const int n = 28;
  for (int k = 0; k < n; k++) {
    const double t = 1 - double(k) / n;
    c.beginPath();
    c.moveTo(0, 0);
    c.lineTo(w * 1.05 * t, 0);
    c.lineTo(0, h * 0.8 * t);
    c.closePath();
    c.fill();
  }
  c.restore();
}

struct PlateText {
  Box title, date;
  double divider;
};
/// A title plate: box for the text, and the divider line under the title.
PlateText plateText(const Box& p, double pad = 26) {
  const double divider = p.y + p.h * 0.66;
  return {{p.x + pad, p.y + 26, p.w - 2 * pad, divider - p.y - 34}, {p.x + pad, divider + 12, p.w - 2 * pad, 0}, divider};
}

void divider(Canvas& c, double x0, double x1, double y, const QString& color, const QString& diamond) {
  const double cx = (x0 + x1) / 2;
  lines(c, {{x0, y, cx - 9, y}, {cx + 9, y, x1, y}}, color, 1);
  c.setFill(diamond);
  c.beginPath();
  c.moveTo(cx, y - 4);
  c.lineTo(cx + 4, y);
  c.lineTo(cx, y + 4);
  c.lineTo(cx - 4, y);
  c.closePath();
  c.fill();
}

// --- layouts ---------------------------------------------------------------------

struct ClassicLayout {
  double spine, bandX, bandW;
  Box plate;
  PlateText text;
};
ClassicLayout classicLayout(double w, double h) {
  const double spine = jsRound(std::max(30.0, w * 0.075));
  const double bandW = std::max(12.0, w * 0.018);
  const double bandX = w - std::max(34.0, w * 0.07) - bandW;
  const double left = spine + 26, right = bandX - 26;
  const double pw = std::min(520.0, (right - left) * 0.84);
  const double ph = std::max(150.0, std::min(220.0, h * 0.17));
  const Box plate{left + (right - left - pw) / 2, jsRound(h * (w > h ? 0.26 : 0.22)), pw, ph};
  return {spine, bandX, bandW, plate, plateText(plate)};
}

Box marblePlate(double w, double h) {
  const double pw = std::min(460.0, w * 0.6);
  const double ph = std::max(170.0, std::min(230.0, h * 0.19));
  return {(w + std::max(40.0, w * 0.09) - pw) / 2, h * 0.17, pw, ph};
}

Box kraftLabel(double w, double h) {
  const double band = std::max(36.0, w * 0.09);
  const double pw = std::min(440.0, (w - band) * 0.66);
  const double ph = std::max(150.0, std::min(200.0, h * 0.16));
  return {band + (w - band - pw) / 2, h * 0.2, pw, ph};
}


// --- layouts of the newer designs ---------------------------------------------

/// The arabesque cover's pointed arch over the panel (its height).
double archHeight(const Box& p) { return std::min(150.0, p.w * 0.24); }

Box botanicalLabel(double w, double h) {
  const double pw = std::min(440.0, w * 0.62);
  const double ph = std::max(160.0, std::min(210.0, h * 0.17));
  return {(w - pw) / 2, h * 0.38, pw, ph};
}

Box terrazzoLabel(double w, double h) {
  const double m = std::max(40.0, w * 0.07);
  return {m, h * 0.12, std::min(520.0, w * 0.64), std::max(160.0, std::min(200.0, h * 0.17))};
}

Box titleBlock(double w, double h) {
  const double m = std::max(36.0, w * 0.06);
  const double bw = std::min(480.0, w * 0.62), bh = std::max(150.0, std::min(190.0, h * 0.17));
  return {w - m - bw, h - m - bh, bw, bh};
}

}  // namespace

/// The cream panel in the middle of the zellige cover.
Box zelligePanel(double w, double h) {
  const double pw = std::min(w * 0.76, 620.0);
  const double ph = std::min(h * 0.64, 760.0);
  return {(w - pw) / 2, (h - ph) / 2, pw, ph};
}

namespace {

struct Circle {
  double x, y, r;
};
Circle dotsLabel(double w, double h) { return {w / 2, h * (w > h ? 0.45 : 0.36), std::min(w, h) * 0.28}; }

/// Collects many small circles to fill in one go (one path, one fill).
class Circles {
public:
  void circle(double x, double y, double r) { m_c.push_back({x, y, r}); }
  void fill(Canvas& c, const QString& style) {
    c.setFill(style);
    c.beginPath();
    for (const Circle& k : m_c) {
      c.moveTo(k.x + k.r, k.y);
      c.arc(k.x, k.y, k.r, 0, M_PI * 2);
    }
    c.fill();
  }

private:
  std::vector<Circle> m_c;
};

// --- designs -----------------------------------------------------------------------

void drawClassic(Canvas& c, double w, double h, const QString& color) {
  const ClassicLayout L = classicLayout(w, h);
  linen(c, w, h, 0.025);
  sheen(c, w, h);
  c.setFill(shade(color, -0.28));
  c.fillRect(0, 0, L.spine, h);
  c.setFill("rgba(0, 0, 0, 0.18)");
  c.fillRect(L.spine, 0, 4, h);
  c.setFill("rgba(255, 255, 255, 0.10)");
  c.fillRect(L.spine - 3, 0, 2, h);
  const double inset = 16;
  const double sx = L.spine + inset;
  const double sw = w - L.spine - 2 * inset;
  lines(c, {{L.spine - 11, 0, L.spine - 11, h}, {sx, inset, sx + sw, inset}, {sx + sw, inset, sx + sw, h - inset}, {sx + sw, h - inset, sx, h - inset}, {sx, h - inset, sx, inset}},
        "rgba(255, 255, 255, 0.42)", 1.2, {5, 4});
  c.setFill("rgba(0, 0, 0, 0.18)");
  c.fillRect(L.bandX + 3, 0, L.bandW, h);
  c.setFill(shade(color, -0.42));
  c.fillRect(L.bandX, 0, L.bandW, h);
  c.setFill("rgba(255, 255, 255, 0.14)");
  c.fillRect(L.bandX + 2, 0, 1.5, h);
  const Box& p = L.plate;
  softShadow(c, p, 12);
  fillRound(c, p, 12, "#fbf8f1");
  c.setStroke(shade(color, 0.35));
  c.setLineWidth(1.4);
  c.beginPath();
  roundRect(c, p.x + 8, p.y + 8, p.w - 16, p.h - 16, 7);
  c.stroke();
  divider(c, p.x + 40, p.x + p.w - 40, L.text.divider, shade(color, 0.2), shade(color, 0.1));
}

void drawMinimal(Canvas& c, double w, double h) {
  sheen(c, w, h, 0.004);
  const double m = std::max(28.0, w * 0.035);
  c.save();
  c.setStroke("rgba(255, 255, 255, 0.45)");
  c.setLineWidth(1);
  c.strokeRect(m, m, w - 2 * m, h - 2 * m);
  c.restore();
  const CoverText t = coverText("minimal", w, h);
  // A short bold bar above the title, and a small mark in the corner.
  c.setFill("#ffffff");
  c.fillRect(t.title.x, t.title.y - 26, 54, 6);
  c.setFill("rgba(255, 255, 255, 0.5)");
  c.beginPath();
  c.arc(w - m - 30, m + 30, 7, 0, M_PI * 2);
  c.fill();
}

void drawGeometric(Canvas& c, double w, double h, const QString& color) {
  // Low-poly facets over the top 58%, fading out towards the title.
  Rng rand(7);
  const int cols = 7;
  const double size = w / cols;
  const int rows = int(std::ceil((h * 0.58) / size));
  static const double tones[] = {-0.3, -0.18, -0.08, 0.06, 0.16, 0.26};
  for (int r = 0; r < rows; r++) {
    for (int col = 0; col < cols; col++) {
      const double x = col * size, y = r * size;
      const bool flip = (r + col) % 2 == 0;
      const std::array<std::array<double, 6>, 2> tris = flip ? std::array<std::array<double, 6>, 2>{{{x, y, x + size, y, x, y + size}, {x + size, y, x + size, y + size, x, y + size}}}
                                                             : std::array<std::array<double, 6>, 2>{{{x, y, x + size, y, x + size, y + size}, {x, y, x + size, y + size, x, y + size}}};
      for (const auto& tri : tris) {
        // Fade into the plain colour near the bottom of the pattern.
        const double fade = std::min(1.0, (rows - r) / 2.2);
        const double tone = tones[int(std::floor(rand() * 6))] * fade;
        const QString fill = shade(color, tone);
        c.setFill(fill);
        c.beginPath();
        c.moveTo(tri[0], tri[1]);
        c.lineTo(tri[2], tri[3]);
        c.lineTo(tri[4], tri[5]);
        c.closePath();
        c.fill();
        // Hairline seams hide anti-aliasing gaps between facets.
        c.setStroke(fill);
        c.setLineWidth(0.6);
        c.stroke();
      }
    }
  }
  const CoverText t = coverText("geometric", w, h);
  c.setFill("rgba(255, 255, 255, 0.9)");
  c.fillRect(t.title.x, t.title.y - 24, 46, 5);
}

void drawWaves(Canvas& c, double w, double h, const QString& color) {
  sheen(c, w, h, 0.005);
  // Layered waves rising from the bottom, each a little darker.
  struct Layer {
    double top, amp, phase, tone;
  };
  static const Layer layers[] = {{0.5, 0.035, 0.2, 0.18}, {0.6, 0.04, 1.4, 0.05}, {0.7, 0.035, 2.6, -0.12}, {0.8, 0.03, 3.9, -0.26}, {0.89, 0.025, 5.1, -0.4}};
  for (const Layer& l : layers) {
    const double y0 = h * l.top, a = h * l.amp;
    c.setFill(shade(color, l.tone));
    c.beginPath();
    c.moveTo(0, h);
    c.lineTo(0, y0 + std::sin(l.phase) * a);
    const int n = 6;
    for (int k = 1; k <= n; k++) {
      const double x1 = (w * (k - 0.5)) / n, x2 = (w * k) / n;
      c.quadraticCurveTo(x1, y0 + std::sin(l.phase + k * 1.3 - 0.65) * a * 1.8, x2, y0 + std::sin(l.phase + k * 1.3) * a);
    }
    c.lineTo(w, h);
    c.closePath();
    c.fill();
  }
}

void drawMarble(Canvas& c, double w, double h, const QString& color) {
  // Composition-book mottle: many small irregular blobs, light and dark.
  Rng rand(11);
  c.setFill(shade(color, -0.2));
  c.fillRect(0, 0, w, h);
  const int count = int(jsRound((w * h) / 520));
  const QString tones[] = {"rgba(255, 255, 255, 0.55)", "rgba(255, 255, 255, 0.3)", "rgba(0, 0, 0, 0.35)", shade(color, 0.25), shade(color, -0.45)};
  for (int i = 0; i < count; i++) {
    const double x = rand() * w;
    const double y = rand() * h;
    const double r1 = rand();
    const double r = 1.5 + r1 * rand() * 9;
    c.setFill(tones[int(std::floor(rand() * 5))]);
    c.beginPath();
    const int pts = 5;
    for (int k = 0; k <= pts; k++) {
      const double a = (double(k) / pts) * M_PI * 2;
      const double rr = r * (0.55 + rand() * 0.6);
      const double px = x + std::cos(a) * rr, py = y + std::sin(a) * rr * 0.8;
      if (k == 0) c.moveTo(px, py);
      else c.lineTo(px, py);
    }
    c.closePath();
    c.fill();
  }
  // Cloth tape spine.
  const double spine = std::max(40.0, w * 0.09);
  c.setFill("#1f2328");
  c.fillRect(0, 0, spine, h);
  linen(c, spine, h, 0.06);
  c.setFill("rgba(255, 255, 255, 0.08)");
  c.fillRect(spine - 3, 0, 2, h);
  // White label with rules.
  const Box p = marblePlate(w, h);
  softShadow(c, p, 8, 3);
  fillRound(c, p, 8, "#fbfaf7");
  c.setStroke("#1f2328");
  c.setLineWidth(2);
  c.beginPath();
  roundRect(c, p.x + 7, p.y + 7, p.w - 14, p.h - 14, 5);
  c.stroke();
  lines(c, {{p.x + 24, p.y + p.h * 0.6, p.x + p.w - 24, p.y + p.h * 0.6}, {p.x + 24, p.y + p.h * 0.82, p.x + p.w - 24, p.y + p.h * 0.82}}, "rgba(31, 35, 40, 0.35)", 1);
}

void drawLeather(Canvas& c, double w, double h, const QString& color) {
  c.setFill(shade(color, -0.42));
  c.fillRect(0, 0, w, h);
  // Grain: tiny pores, light and dark.
  Rng rand(23);
  const int pores = int(jsRound((w * h) / 110));
  Circles dark, light;
  for (int i = 0; i < pores; i++) {
    const double x = rand() * w;
    const double y = rand() * h;
    const double r = 0.5 + rand() * 1.1;
    (rand() < 0.6 ? dark : light).circle(x, y, r);
  }
  dark.fill(c, "rgba(0, 0, 0, 0.22)");
  light.fill(c, "rgba(255, 255, 255, 0.05)");
  sheen(c, w, h, 0.004);
  // Embossed double border.
  const double m = std::max(30.0, w * 0.045);
  c.save();
  c.setLineWidth(1.6);
  const std::pair<double, const char*> borders[] = {{1.2, "rgba(255, 255, 255, 0.08)"}, {0, "rgba(0, 0, 0, 0.45)"}};
  for (const auto& [off, style] : borders) {
    c.setStroke(style);
    c.strokeRect(m + off, m + off, w - 2 * m, h - 2 * m);
    c.strokeRect(m + 8 + off, m + 8 + off, w - 2 * m - 16, h - 2 * m - 16);
  }
  c.restore();
  // Metal corner protectors.
  const double cs = std::max(38.0, w * 0.07);
  const std::array<double, 4> corners[] = {{0, 0, 1, 1}, {w, 0, -1, 1}, {0, h, 1, -1}, {w, h, -1, -1}};
  for (const auto& [x, y, sx, sy] : corners) {
    c.setFill("#b9975b");
    c.beginPath();
    c.moveTo(x, y);
    c.lineTo(x + sx * cs, y);
    c.lineTo(x, y + sy * cs);
    c.closePath();
    c.fill();
    c.setStroke("rgba(255, 255, 255, 0.35)");
    c.setLineWidth(1);
    c.beginPath();
    c.moveTo(x + sx * (cs - 6), y + sy * 2);
    c.lineTo(x + sx * 2, y + sy * (cs - 6));
    c.stroke();
  }
  // Gold rules around the title.
  const CoverText t = coverText("leather", w, h);
  const double cx = w / 2;
  lines(c, {{cx - 90, t.title.y - 22, cx + 90, t.title.y - 22}, {cx - 90, t.date.y - 14, cx + 90, t.date.y - 14}}, "rgba(232, 207, 138, 0.7)", 1.2);
}

void drawKraft(Canvas& c, double w, double h, const QString& color) {
  c.setFill("#c8a77c");
  c.fillRect(0, 0, w, h);
  // Paper fibres.
  Rng rand(31);
  std::vector<Seg> dark, light;
  const int fibres = int(jsRound((w * h) / 260));
  for (int i = 0; i < fibres; i++) {
    const double x = rand() * w;
    const double y = rand() * h;
    const double a = rand() * M_PI;
    const double l = 2 + rand() * 7;
    (rand() < 0.55 ? dark : light).push_back({x, y, x + std::cos(a) * l, y + std::sin(a) * l});
  }
  lines(c, dark, "rgba(92, 62, 30, 0.22)", 0.7);
  lines(c, light, "rgba(255, 244, 222, 0.28)", 0.7);
  // Cloth tape in the notebook colour.
  const double band = std::max(36.0, w * 0.09);
  c.setFill(color);
  c.fillRect(0, 0, band, h);
  linen(c, band, h, 0.07);
  c.setFill("rgba(0, 0, 0, 0.15)");
  c.fillRect(band, 0, 3, h);
  // Sticker label with a coloured edge.
  const Box p = kraftLabel(w, h);
  softShadow(c, p, 14, 3);
  fillRound(c, p, 14, "#fffdf8");
  c.setStroke(color);
  c.setLineWidth(3);
  c.beginPath();
  roundRect(c, p.x + 7, p.y + 7, p.w - 14, p.h - 14, 9);
  c.stroke();
  lines(c, {{p.x + 34, p.y + p.h * 0.64, p.x + p.w - 34, p.y + p.h * 0.64}}, "rgba(63, 45, 28, 0.3)", 1, {3, 3});
}

void drawDots(Canvas& c, double w, double h, const QString& color) {
  Circles dots;
  const double gap = std::max(30.0, w * 0.042);
  int row = 0;
  for (double y = gap / 2; y < h + gap; y += gap * 0.866, row++)
    for (double x = row % 2 ? gap / 2 : 0; x < w + gap; x += gap) dots.circle(x, y, gap * 0.17);
  dots.fill(c, shade(color, 0.22));
  const Circle l = dotsLabel(w, h);
  // Shadow, white disc, ring in the cover colour.
  for (int k = 3; k >= 1; k--) {
    c.setFill("rgba(0, 0, 0, 0.07)");
    c.beginPath();
    c.arc(l.x, l.y + 4, l.r + k, 0, M_PI * 2);
    c.fill();
  }
  c.setFill("#fffdf8");
  c.beginPath();
  c.arc(l.x, l.y, l.r, 0, M_PI * 2);
  c.fill();
  c.setStroke(shade(color, 0.1));
  c.setLineWidth(2);
  c.beginPath();
  c.arc(l.x, l.y, l.r - 10, 0, M_PI * 2);
  c.stroke();
  const CoverText t = coverText("dots", w, h);
  divider(c, l.x - l.r * 0.45, l.x + l.r * 0.45, t.date.y - 10, shade(color, 0.2), shade(color, 0.05));
}

/// An eight-pointed star (two overlapping squares), as one closed path.
void star8(Canvas& c, double cx, double cy, double r, double turn = 0, double innerRatio = 0.7654) {
  const double inner = r * innerRatio;  // 0.7654: the two squares' crossing points
  for (int i = 0; i < 16; i++) {
    const double a = turn + (i * M_PI) / 8;
    const double rr = i % 2 ? inner : r;
    const double x = cx + std::cos(a) * rr, y = cy + std::sin(a) * rr;
    if (i == 0) c.moveTo(x, y);
    else c.lineTo(x, y);
  }
  c.closePath();
}

/// The daftar covers' cream, and their gold.
const QString kCream = QStringLiteral("#fffaf0"), kGold = QStringLiteral("#c9a24e"), kGoldLight = QStringLiteral("#e6c97a");

/// The soft drop under a panel: `path` filled a little lower and to the right.
template <typename Path>
void panelShadow(Canvas& c, Path path, double dx, double dy, double alpha) {
  c.save();
  c.translate(dx, dy);
  c.beginPath();
  path();
  c.setFill(QStringLiteral("rgba(0, 0, 0, %1)").arg(alpha));
  c.fill();
  c.restore();
}

/// A light from the top left over the whole cover (glaze, leather, paper).
void glaze(Canvas& c, double w, double h, double light, double dark) {
  QLinearGradient g(0, 0, w, h);
  g.setColorAt(0, QColor(255, 255, 255, int(255 * light)));
  g.setColorAt(1, QColor(0, 0, 0, int(255 * dark)));
  c.setFill(QBrush(g));
  c.fillRect(0, 0, w, h);
}

/// Zellige: the star-and-cross tilework of Fez, glazed — stars in the cover
/// colour with gold hearts, crosses a shade deeper, white grout between —
/// around a cream panel with star rosettes at its corners.
void drawZellige(Canvas& c, double w, double h, const QString& color) {
  const double g = std::max(64.0, w * 0.116);
  const double ox = std::fmod(w, g) / 2, oy = std::fmod(h, g) / 2;
  c.setFill(shade(color, -0.28));  // the crosses
  c.fillRect(0, 0, w, h);
  for (double y = oy - g; y <= h + g; y += g)
    for (double x = ox - g; x <= w + g; x += g) {
      c.beginPath();
      star8(c, x, y, g * 0.5, M_PI / 8, 0.72);
      c.setFill(color);
      c.fill();
      c.setLineWidth(std::max(2.0, g * 0.033));
      c.setStroke("#fbf3e4");
      c.stroke();
      c.beginPath();
      star8(c, x, y, g * 0.2, 0, 0.72);
      c.setFill(kGoldLight);
      c.fill();
      c.beginPath();
      c.arc(x, y, g * 0.07, 0, 2 * M_PI);
      c.setFill(shade(color, -0.35));
      c.fill();
      // A small square tile where four crosses meet.
      const double s = g * 0.1, cx = x + g / 2, cy = y + g / 2;
      c.beginPath();
      c.moveTo(cx, cy - s);
      c.lineTo(cx + s, cy);
      c.lineTo(cx, cy + s);
      c.lineTo(cx - s, cy);
      c.closePath();
      c.setFill(shade(color, 0.55));
      c.fill();
    }
  glaze(c, w, h, 0.1, 0.1);
  const Box p = zelligePanel(w, h);
  panelShadow(c, [&] { c.rect(p.x, p.y, p.w, p.h); }, 3, 6, 0.18);
  c.setFill(kCream);
  c.fillRect(p.x, p.y, p.w, p.h);
  c.setStroke(shade(color, -0.25));
  c.setLineWidth(3);
  c.strokeRect(p.x + 12, p.y + 12, p.w - 24, p.h - 24);
  c.setLineWidth(1);
  c.strokeRect(p.x + 19, p.y + 19, p.w - 38, p.h - 38);
  for (const QPointF& at : {QPointF(p.x + 12, p.y + 12), QPointF(p.x + p.w - 12, p.y + 12), QPointF(p.x + 12, p.y + p.h - 12), QPointF(p.x + p.w - 12, p.y + p.h - 12)}) {
    c.beginPath();
    star8(c, at.x(), at.y(), 16, M_PI / 8);
    c.setFill(kCream);
    c.fill();
    c.setLineWidth(2);
    c.setStroke(shade(color, -0.25));
    c.stroke();
    c.beginPath();
    star8(c, at.x(), at.y(), 7, 0);
    c.setFill(color);
    c.fill();
  }
}


/// The pointed arch panel (as one path): straight sides, curved top to a point.
void archPath(Canvas& c, const Box& p, double inset) {
  const double a = archHeight(p);
  const double x0 = p.x + inset, x1 = p.x + p.w - inset, y1 = p.y + p.h - inset, top = p.y + inset * 1.4;
  const double cx = (x0 + x1) / 2, ys = p.y + a + inset * 0.4;
  c.moveTo(x0, y1);
  c.lineTo(x0, ys);
  c.bezierCurveTo(x0, ys - a * 0.55, cx - (x1 - x0) * 0.18, top + a * 0.18, cx, top);
  c.bezierCurveTo(cx + (x1 - x0) * 0.18, top + a * 0.18, x1, ys - a * 0.55, x1, ys);
  c.lineTo(x1, y1);
  c.closePath();
}

/// Arabesque: an interlaced lattice of eight-pointed stars (the khatam),
/// around a cream panel under a pointed arch.
void drawArabesque(Canvas& c, double w, double h, const QString& color) {
  sheen(c, w, h, 0.004);
  const double g = std::max(64.0, w * 0.13);
  const double ox = std::fmod(w, g) / 2, oy = std::fmod(h, g) / 2;
  // Filled star hearts, then the woven lines over them.
  c.beginPath();
  for (double y = oy; y <= h + g; y += g)
    for (double x = ox; x <= w + g; x += g) star8(c, x, y, g * 0.24, M_PI / 8);
  c.setFill(shade(color, 0.3));
  c.fill();
  c.beginPath();
  for (double y = oy; y <= h + g; y += g)
    for (double x = ox; x <= w + g; x += g) {
      star8(c, x, y, g * 0.5, 0);
      star8(c, x + g / 2, y + g / 2, g * 0.21, M_PI / 8);
    }
  c.setStroke(shade(color, -0.35));
  c.setLineWidth(std::max(6.0, g * 0.08));
  c.stroke();
  c.setStroke(shade(color, 0.6));
  c.setLineWidth(std::max(2.5, g * 0.03));
  c.stroke();
  // The panel.
  const Box p = zelligePanel(w, h);
  c.save();
  c.translate(3, 6);
  c.beginPath();
  archPath(c, p, 0);
  c.setFill("rgba(0, 0, 0, 0.18)");
  c.fill();
  c.restore();
  c.beginPath();
  archPath(c, p, 0);
  c.setFill("#fffaf0");
  c.fill();
  c.setStroke(shade(color, -0.15));
  c.setLineWidth(3);
  c.beginPath();
  archPath(c, p, 11);
  c.stroke();
  c.setLineWidth(1);
  c.beginPath();
  archPath(c, p, 18);
  c.stroke();
  // A small star at the arch's point.
  const double a = archHeight(p);
  c.beginPath();
  star8(c, p.x + p.w / 2, p.y + a * 0.42, 10, M_PI / 8);
  c.setFill(color);
  c.fill();
}

/// The yaz (ⵣ), the Amazigh sign: a stroke with two arms curving out each side.
void yaz(Canvas& c, double x, double y, double s) {
  c.moveTo(x, y - s);
  c.lineTo(x, y + s);
  for (const double d : {-1.0, 1.0}) {
    c.moveTo(x - s * 0.7, y + d * s);
    c.quadraticCurveTo(x - s * 0.15, y + d * s * 0.45, x, y + d * s * 0.3);
    c.quadraticCurveTo(x + s * 0.15, y + d * s * 0.45, x + s * 0.7, y + d * s);
  }
}

/// Berber: an Amazigh rug — a woven cream field of lozenges, and bands at the
/// top and bottom with the yaz in diamonds, saffron triangles and fringes.
void drawBerber(Canvas& c, double w, double h, const QString& color) {
  const QString dark = shade(color, -0.6), saffron = "#dfa03a", cream = "#f4e6cc";
  c.setFill(cream);
  c.fillRect(0, 0, w, h);
  // Woven: fine threads across.
  for (double y = 0; y < h; y += 4) {
    c.setFill(int(y) % 8 ? "rgba(0, 0, 0, 0.025)" : "rgba(255, 255, 255, 0.05)");
    c.fillRect(0, y, w, 2);
  }
  // The field: big lozenges, lines only.
  const double lw = w * 0.166, lh = lw * 1.33;
  c.beginPath();
  int row = 0;
  for (double y = 0; y <= h + lh; y += lh, ++row)
    for (double x = row % 2 ? lw / 2 : 0; x <= w + lw; x += lw) {
      c.moveTo(x, y - lh / 2);
      c.lineTo(x + lw / 2, y);
      c.lineTo(x, y + lh / 2);
      c.lineTo(x - lw / 2, y);
      c.closePath();
    }
  c.setStroke(shade(color, 0.55));
  c.setLineWidth(6);
  c.stroke();
  const double bh = std::max(110.0, h * 0.134);
  auto band = [&](double y0, bool bottom) {
    c.setFill(color);
    c.fillRect(0, y0, w, bh);
    c.setFill(dark);
    c.fillRect(0, y0 + (bottom ? bh - 14 : 0), w, 14);
    // Triangles along the inner edge.
    const double t = 36, ty = bottom ? y0 + 18 : y0 + bh - 18;
    c.beginPath();
    for (double x = 0; x < w + t; x += t) {
      c.moveTo(x, ty);
      c.lineTo(x + t / 2, ty + (bottom ? 22 : -22));
      c.lineTo(x + t, ty);
    }
    c.setFill(saffron);
    c.fill();
    // Diamonds with the yaz, and small saffron ones between.
    const double my = y0 + bh / 2 + (bottom ? 6 : -6), d = 34;
    for (double x = 60; x < w; x += 112) {
      c.beginPath();
      c.moveTo(x, my - d);
      c.lineTo(x + d * 0.9, my);
      c.lineTo(x, my + d);
      c.lineTo(x - d * 0.9, my);
      c.closePath();
      c.setFill(cream);
      c.fill();
      c.beginPath();
      yaz(c, x, my, 15);
      c.setStroke(dark);
      c.setLineWidth(4.5);
      c.setLineCap("round");
      c.stroke();
      c.beginPath();
      c.moveTo(x + 56, my - 10);
      c.lineTo(x + 66, my);
      c.lineTo(x + 56, my + 10);
      c.lineTo(x + 46, my);
      c.closePath();
      c.setFill(saffron);
      c.fill();
    }
    // The fringe.
    const double fy = bottom ? y0 + bh : y0;
    c.beginPath();
    for (double x = 6; x < w; x += 10) {
      c.moveTo(x, fy);
      c.lineTo(x + (int(x) % 20 ? 1 : -1), fy + (bottom ? 14 : -14));
    }
    c.setStroke(cream);
    c.setLineWidth(3);
    c.stroke();
  };
  band(14, false);
  band(h - 14 - bh, true);
  const Box p = zelligePanel(w, h);
  panelShadow(c, [&] { c.rect(p.x, p.y, p.w, p.h); }, 3, 6, 0.14);
  c.setFill(kCream);
  c.fillRect(p.x, p.y, p.w, p.h);
  c.setStroke(dark);
  c.setLineWidth(2);
  c.strokeRect(p.x + 12, p.y + 12, p.w - 24, p.h - 24);
  const double t = 12;
  c.beginPath();
  for (double x = p.x + 12; x + t <= p.x + p.w - 12; x += t) {
    c.moveTo(x, p.y + 12);
    c.lineTo(x + t / 2, p.y + 21);
    c.lineTo(x + t, p.y + 12);
    c.moveTo(x, p.y + p.h - 12);
    c.lineTo(x + t / 2, p.y + p.h - 21);
    c.lineTo(x + t, p.y + p.h - 12);
  }
  c.setFill(color);
  c.fill();
}

/// The leather-and-gold cover's label: inside the panel, under the sun.
Box tajlidLabel(double w, double h) {
  const Box p = zelligePanel(w, h);
  return {p.x + 20, p.y + 58, p.w - 40, p.h - 70};
}

/// Leather and gold (tajlid): a bound book in a deep shade of the cover colour,
/// its grain, a gold-tooled border of small stars, corner pieces, and a gold
/// sun (shamsa) over a cream label.
void drawTajlid(Canvas& c, double w, double h, const QString& color) {
  const QString base = shade(color, -0.42);
  c.setFill(base);
  c.fillRect(0, 0, w, h);
  QRadialGradient light(QPointF(w / 2, h / 2), h * 0.75, QPointF(w * 0.4, h * 0.35));
  light.setColorAt(0, QColor(255, 255, 255, 26));
  light.setColorAt(1, QColor(0, 0, 0, 64));
  c.setFill(QBrush(light));
  c.fillRect(0, 0, w, h);
  // The grain.
  Rng rand(7);
  for (int i = 0; i < 2400; i++) {
    c.setFill(rand() > 0.5 ? "rgba(255, 255, 255, 0.03)" : "rgba(0, 0, 0, 0.05)");
    c.fillRect(rand() * w, rand() * h, 2 + rand() * 3, 1 + rand() * 2);
  }
  // The tooled border: two gold lines, small stars between.
  const double m1 = 34, m2 = 58, mid = (m1 + m2) / 2;
  c.setStroke(kGold);
  c.setLineWidth(2.5);
  c.strokeRect(m1, m1, w - 2 * m1, h - 2 * m1);
  c.setLineWidth(1.5);
  c.strokeRect(m2, m2, w - 2 * m2, h - 2 * m2);
  c.beginPath();
  for (double x = m2; x <= w - m2; x += 22) {
    star8(c, x, mid, 5.5);
    star8(c, x, h - mid, 5.5);
  }
  for (double y = m2 + 22; y <= h - m2 - 22; y += 22) {
    star8(c, mid, y, 5.5);
    star8(c, w - mid, y, 5.5);
  }
  c.setFill(kGold);
  c.fill();
  // Corner pieces: quarter medallions.
  const double r = std::min(92.0, w * 0.116);
  const std::array<std::array<double, 3>, 4> corners = {{{m2, m2, 0}, {w - m2, m2, M_PI / 2}, {w - m2, h - m2, M_PI}, {m2, h - m2, -M_PI / 2}}};
  for (const auto& k : corners) {
    c.save();
    c.translate(k[0], k[1]);
    c.rotate(k[2]);
    c.beginPath();
    c.moveTo(0, 0);
    c.lineTo(r, 0);
    c.bezierCurveTo(r, r * 0.37, r * 0.67, r * 0.72, 0, r);
    c.closePath();
    c.setFill("rgba(0, 0, 0, 0.18)");
    c.fill();
    c.setStroke(kGold);
    c.setLineWidth(2);
    c.stroke();
    c.beginPath();
    star8(c, r * 0.33, r * 0.33, r * 0.16, M_PI / 8);
    c.setFill(kGold);
    c.fill();
    c.restore();
  }
  // The sun over the label.
  const Box p = zelligePanel(w, h);
  const double sx = w / 2, sy = p.y - 2;
  c.beginPath();
  for (int i = 0; i < 32; i++) {
    const double a = i * M_PI / 16, rr = i % 2 ? 54 : 68;
    if (i == 0) c.moveTo(sx + rr, sy);
    else c.lineTo(sx + std::cos(a) * rr, sy + std::sin(a) * rr);
  }
  c.closePath();
  c.setFill(kGold);
  c.fill();
  c.beginPath();
  c.arc(sx, sy, 46, 0, 2 * M_PI);
  c.setFill(base);
  c.fill();
  c.setStroke(kGoldLight);
  c.setLineWidth(2);
  c.stroke();
  c.beginPath();
  star8(c, sx, sy, 30, M_PI / 8);
  c.setFill(kGold);
  c.fill();
  c.beginPath();
  star8(c, sx, sy, 12, 0);
  c.setFill(base);
  c.fill();
  // The label: cream, framed in gold.
  const Box q = tajlidLabel(w, h);
  panelShadow(c, [&] { c.rect(q.x, q.y, q.w, q.h); }, 2, 4, 0.3);
  c.setFill("#fbf2de");
  c.fillRect(q.x, q.y, q.w, q.h);
  c.setStroke(kGold);
  c.setLineWidth(3);
  c.strokeRect(q.x + 9, q.y + 9, q.w - 18, q.h - 18);
  c.setLineWidth(1);
  c.strokeRect(q.x + 15, q.y + 15, q.w - 30, q.h - 30);
}

/// A climbing vine (tawriq): an S-curve with a curl and a leaf at each turn.
/// `side` is which way it first bends (1: right, -1: left).
void vine(Canvas& c, double x0, double y0, int turns, double side) {
  c.beginPath();
  c.moveTo(x0, y0);
  for (int k = 0; k < turns; k++) {
    const double y = y0 + k * 120, s = (k % 2 ? 1 : -1) * side;
    c.bezierCurveTo(x0 + s * 40, y + 30, x0 + s * 40, y + 90, x0, y + 120);
  }
  c.stroke();
  for (int k = 0; k < turns; k++) {
    const double y = y0 + k * 120 + 60, s = (k % 2 ? 1 : -1) * side, bx = x0 + s * 30;
    c.beginPath();
    c.moveTo(bx, y);
    c.bezierCurveTo(bx + s * 30, y - 10, bx + s * 36, y + 26, bx + s * 18, y + 24);
    c.bezierCurveTo(bx + s * 6, y + 22, bx + s * 10, y + 10, bx + s * 18, y + 12);
    c.stroke();
    const double lx = x0 - s * 6, ly = y + 20;
    c.beginPath();
    c.moveTo(lx, ly);
    c.quadraticCurveTo(lx - s * 30, ly - 26, lx - s * 54, ly - 6);
    c.quadraticCurveTo(lx - s * 28, ly + 8, lx, ly);
    c.fill();
  }
}

/// Andalusian: gold vines and leaves climbing both sides of a deep cover,
/// tiny gold stars, a band of small arches at the top and the bottom.
void drawAndalus(Canvas& c, double w, double h, const QString& color) {
  c.setFill(shade(color, -0.2));
  c.fillRect(0, 0, w, h);
  QLinearGradient g(0, 0, 0, h);
  g.setColorAt(0, QColor(255, 255, 255, 20));
  g.setColorAt(1, QColor(0, 0, 0, 31));
  c.setFill(QBrush(g));
  c.fillRect(0, 0, w, h);
  Rng rand(3);
  c.beginPath();
  for (int i = 0; i < 140; i++) star8(c, rand() * w, rand() * h, 2 + rand() * 2.5);
  c.setFill("rgba(230, 201, 122, 0.45)");
  c.fill();
  c.setStroke(kGold);
  c.setFill(kGold);
  c.setLineWidth(3);
  c.setLineCap("round");
  const int turns = int(std::ceil((h - 40) / 120.0));
  vine(c, 48, 40, turns, 1);
  vine(c, w - 48, 40, turns, -1);
  c.setLineWidth(2);
  for (const double y : {86.0, h - 86}) {
    c.beginPath();
    for (double x = 96; x < w - 96; x += 40) {
      c.moveTo(x, y);
      c.quadraticCurveTo(x + 20, y + (y < h / 2 ? -26 : 26), x + 40, y);
    }
    c.stroke();
  }
  const Box p = zelligePanel(w, h);
  panelShadow(c, [&] { c.roundRect(p.x, p.y, p.w, p.h, QJSValue(6)); }, 3, 6, 0.22);
  c.beginPath();
  c.roundRect(p.x, p.y, p.w, p.h, QJSValue(6));
  c.setFill(kCream);
  c.fill();
  c.setStroke(kGold);
  c.setLineWidth(2.5);
  c.strokeRect(p.x + 12, p.y + 12, p.w - 24, p.h - 24);
  c.beginPath();
  star8(c, w / 2, p.y + 12, 13, M_PI / 8);
  c.setFill(kCream);
  c.fill();
  c.setStroke(kGold);
  c.setLineWidth(2);
  c.stroke();
  c.beginPath();
  star8(c, w / 2, p.y + 12, 6);
  c.setFill(kGold);
  c.fill();
}

/// Modern: the cover colour, a rounded cream panel with a thin gold line, and
/// one band of zellige near the bottom.
void drawBanded(Canvas& c, double w, double h, const QString& color) {
  glaze(c, w, h, 0.1, 0.12);
  const double bh = std::max(80.0, h * 0.098), by = h - bh - std::max(30.0, h * 0.036), g = bh / 2;
  c.save();
  c.beginPath();
  c.rect(0, by, w, bh);
  c.clip();
  c.setFill(shade(color, -0.3));
  c.fillRect(0, by, w, bh);
  for (double y = by + bh / 2 - g; y <= by + bh + g; y += g)
    for (double x = std::fmod(w, g) / 2; x <= w + g; x += g) {
      c.beginPath();
      star8(c, x, y, g * 0.48, M_PI / 8, 0.72);
      c.setFill(shade(color, 0.12));
      c.fill();
      c.setStroke("rgba(255, 250, 240, 0.8)");
      c.setLineWidth(2);
      c.stroke();
      c.beginPath();
      star8(c, x, y, g * 0.18);
      c.setFill(kGoldLight);
      c.fill();
    }
  c.restore();
  c.setFill(kGold);
  c.fillRect(0, by - 3, w, 3);
  c.fillRect(0, by + bh, w, 3);
  const Box p = zelligePanel(w, h);
  panelShadow(c, [&] { c.roundRect(p.x, p.y, p.w, p.h, QJSValue(22)); }, 0, 10, 0.18);
  c.beginPath();
  c.roundRect(p.x, p.y, p.w, p.h, QJSValue(22));
  c.setFill(kCream);
  c.fill();
  c.beginPath();
  c.roundRect(p.x + 14, p.y + 14, p.w - 28, p.h - 28, QJSValue(12));
  c.setStroke(kGold);
  c.setLineWidth(1.5);
  c.stroke();
  c.beginPath();
  star8(c, w / 2, p.y + 14, 9, M_PI / 8);
  c.setFill(kGold);
  c.fill();
}

/// One leaf, from its base towards `angle`.
void leaf(Canvas& c, double x, double y, double len, double angle, double width) {
  const double tx = x + std::cos(angle) * len, ty = y + std::sin(angle) * len;
  const double nx = -std::sin(angle) * width, ny = std::cos(angle) * width;
  const double mx = (x + tx) / 2, my = (y + ty) / 2;
  c.moveTo(x, y);
  c.quadraticCurveTo(mx + nx, my + ny, tx, ty);
  c.quadraticCurveTo(mx - nx, my - ny, x, y);
  c.closePath();
}

/// Botanical: olive-like branches growing in from the corners, around a cream label.
void drawBotanical(Canvas& c, double w, double h, const QString& color) {
  sheen(c, w, h, 0.005);
  Rng rand(41);
  struct Branch {
    double x0, y0, x1, y1, bend;
  };
  const Branch branches[] = {{-w * 0.05, h * 0.02, w * 0.62, h * 0.3, 0.18},  {w * 1.05, h * 0.1, w * 0.5, h * 0.33, -0.2},
                             {-w * 0.05, h * 0.98, w * 0.55, h * 0.66, -0.16}, {w * 1.05, h * 0.92, w * 0.4, h * 0.7, 0.22},
                             {w * 0.2, h * 1.02, w * 0.3, h * 0.78, 0.3}};
  const QString light = shade(color, 0.45), mid = shade(color, 0.25), dark = shade(color, -0.25), stem = shade(color, -0.32);
  for (const Branch& b : branches) {
    const double dx = b.x1 - b.x0, dy = b.y1 - b.y0, len = std::hypot(dx, dy);
    const double cx = (b.x0 + b.x1) / 2 - dy * b.bend, cy = (b.y0 + b.y1) / 2 + dx * b.bend;
    c.setStroke(stem);
    c.setLineWidth(std::max(3.0, w * 0.006));
    c.beginPath();
    c.moveTo(b.x0, b.y0);
    c.quadraticCurveTo(cx, cy, b.x1, b.y1);
    c.stroke();
    const int n = int(len / std::max(30.0, w * 0.05));
    for (int i = 1; i <= n; i++) {
      const double t = double(i) / (n + 1);
      const double px = (1 - t) * (1 - t) * b.x0 + 2 * (1 - t) * t * cx + t * t * b.x1;
      const double py = (1 - t) * (1 - t) * b.y0 + 2 * (1 - t) * t * cy + t * t * b.y1;
      const double tx = 2 * (1 - t) * (cx - b.x0) + 2 * t * (b.x1 - cx), ty = 2 * (1 - t) * (cy - b.y0) + 2 * t * (b.y1 - cy);
      const double dir = std::atan2(ty, tx);
      const double size = std::max(34.0, w * 0.085) * (0.8 + 0.4 * rand()) * (1.1 - t * 0.35);
      for (int side : {-1, 1}) {
        c.beginPath();
        leaf(c, px, py, size, dir + side * (0.7 + rand() * 0.25), size * 0.3);
        const double r = rand();
        c.setFill(r < 0.4 ? light : r < 0.75 ? mid : dark);
        c.fill();
      }
    }
    c.beginPath();
    leaf(c, b.x1, b.y1, std::max(24.0, w * 0.05), std::atan2(dy, dx), std::max(24.0, w * 0.05) * 0.28);
    c.setFill(light);
    c.fill();
  }
  // Small berries.
  Circles berries;
  for (int i = 0; i < 14; i++) berries.circle(rand() * w, rand() < 0.5 ? rand() * h * 0.3 : h * 0.7 + rand() * h * 0.3, std::max(3.0, w * 0.006));
  berries.fill(c, shade(color, 0.5));
  // The label.
  const Box p = botanicalLabel(w, h);
  softShadow(c, p, 16, 4);
  fillRound(c, p, 16, "#fdfbf5");
  c.setStroke(shade(color, 0.1));
  c.setLineWidth(1.4);
  c.beginPath();
  roundRect(c, p.x + 9, p.y + 9, p.w - 18, p.h - 18, 10);
  c.stroke();
  // A sprig on the label.
  c.save();
  for (int side : {-1, 1}) {
    c.beginPath();
    leaf(c, p.x + p.w / 2, p.y + 9, 22, -M_PI / 2 + side * 0.9, 6);
    c.setFill(shade(color, 0.05));
    c.fill();
  }
  c.restore();
}

/// Terrazzo: chips of stone in tints of the cover colour on a pale ground, with a white label.
void drawTerrazzo(Canvas& c, double w, double h, const QString& color) {
  c.setFill(shade(color, 0.8));
  c.fillRect(0, 0, w, h);
  Rng rand(53);
  const QString tones[] = {color, shade(color, -0.3), shade(color, 0.35), shade(color, 0.55), "#1f2937", "#ffffff", "#e8b04b"};
  const double weights[] = {0.28, 0.18, 0.2, 0.16, 0.06, 0.08, 0.04};
  const int count = int(jsRound((w * h) / 950));
  for (int i = 0; i < count; i++) {
    double r = rand(), acc = 0;
    int ti = 0;
    for (; ti < 6; ti++) {
      acc += weights[ti];
      if (r < acc) break;
    }
    const double x = rand() * w, y = rand() * h;
    const double big = rand() < 0.12;
    const double size = big ? 10 + rand() * 16 : 2.5 + rand() * 7;
    const int pts = 4 + int(rand() * 3);
    const double turn = rand() * M_PI;
    c.beginPath();
    for (int k = 0; k < pts; k++) {
      const double a = turn + k * 2 * M_PI / pts;
      const double rr = size * (0.6 + rand() * 0.5);
      const double px = x + std::cos(a) * rr, py = y + std::sin(a) * rr;
      if (k == 0) c.moveTo(px, py);
      else c.lineTo(px, py);
    }
    c.closePath();
    c.setFill(tones[ti]);
    c.fill();
  }
  const Box p = terrazzoLabel(w, h);
  softShadow(c, p, 6, 4);
  fillRound(c, p, 6, "#ffffff");
  c.setFill(color);
  c.fillRect(p.x, p.y + 22, 6, p.h - 44);
}

/// Sunrise: a sun rising in rings of the cover colour, lighter towards its heart.
void drawSunrise(Canvas& c, double w, double h, const QString& color) {
  sheen(c, w, h, 0.004);
  const double cx = w / 2, cy = h * 0.98;
  const int rings = 8;
  for (int i = 0; i < rings; i++) {
    const double t = double(i) / (rings - 1);
    const double r = w * (1.05 - t * 0.8);
    c.setFill(shade(color, -0.22 + t * 0.62));
    c.beginPath();
    c.arc(cx, cy, r, M_PI, 2 * M_PI);
    c.closePath();
    c.fill();
  }
  // The sun's heart and its rays.
  c.setFill("rgba(255, 255, 255, 0.85)");
  c.beginPath();
  c.arc(cx, cy, w * 0.15, M_PI, 2 * M_PI);
  c.closePath();
  c.fill();
  std::vector<Seg> rays;
  for (int i = 1; i < 12; i++) {
    const double a = M_PI + i * M_PI / 12;
    rays.push_back({cx + std::cos(a) * w * 0.19, cy + std::sin(a) * w * 0.19, cx + std::cos(a) * w * 0.25, cy + std::sin(a) * w * 0.25});
  }
  lines(c, rays, "rgba(255, 255, 255, 0.7)", std::max(2.0, w * 0.004));
  // Small stars in the sky.
  Rng rand(61);
  Circles stars;
  for (int i = 0; i < 26; i++) stars.circle(rand() * w, rand() * h * 0.3, 1 + rand() * 1.8);
  stars.fill(c, "rgba(255, 255, 255, 0.55)");
}

/// Blueprint: a drafting grid with construction lines, and a title block in the corner.
void drawBlueprint(Canvas& c, double w, double h, const QString& color) {
  c.setFill(shade(color, -0.38));
  c.fillRect(0, 0, w, h);
  std::vector<Seg> fine, bold;
  const double g = std::max(18.0, w * 0.026);
  int i = 0;
  for (double x = 0; x <= w; x += g, i++) (i % 5 ? fine : bold).push_back({x, 0, x, h});
  i = 0;
  for (double y = 0; y <= h; y += g, i++) (i % 5 ? fine : bold).push_back({0, y, w, y});
  lines(c, fine, "rgba(255, 255, 255, 0.07)", 1);
  lines(c, bold, "rgba(255, 255, 255, 0.16)", 1);
  // Construction drawing: a circle with its centre lines, an arc and a dimension.
  const double r = w * 0.2, cx = w * 0.38, cy = h * 0.3;
  c.save();
  c.setStroke("rgba(255, 255, 255, 0.75)");
  c.setLineWidth(2);
  c.beginPath();
  c.arc(cx, cy, r, 0, 2 * M_PI);
  c.stroke();
  c.beginPath();
  c.arc(cx, cy, r * 0.45, 0, 2 * M_PI);
  c.stroke();
  c.restore();
  lines(c, {{cx - r * 1.3, cy, cx + r * 1.3, cy}, {cx, cy - r * 1.3, cx, cy + r * 1.3}}, "rgba(255, 255, 255, 0.45)", 1, {14, 5, 3, 5});
  c.save();
  c.setStroke("rgba(255, 255, 255, 0.45)");
  c.setLineWidth(1.2);
  c.beginPath();
  c.arc(cx + r * 1.15, cy + r * 1.1, r * 0.9, M_PI * 1.05, M_PI * 1.55);
  c.stroke();
  c.restore();
  const double dy = cy + r + 34;
  lines(c, {{cx - r, dy, cx + r, dy}, {cx - r, dy - 8, cx - r, dy + 8}, {cx + r, dy - 8, cx + r, dy + 8}, {cx - r, cy, cx - r, dy + 8}, {cx + r, cy, cx + r, dy + 8}}, "rgba(255, 255, 255, 0.5)", 1);
  for (double x : {cx - r, cx + r}) {
    const double s = x < cx ? 1 : -1;
    c.setFill("rgba(255, 255, 255, 0.6)");
    c.beginPath();
    c.moveTo(x, dy);
    c.lineTo(x + s * 10, dy - 4);
    c.lineTo(x + s * 10, dy + 4);
    c.closePath();
    c.fill();
  }
  // The title block.
  const Box b = titleBlock(w, h);
  c.setFill(shade(color, -0.46));
  c.fillRect(b.x, b.y, b.w, b.h);
  c.save();
  c.setStroke("rgba(255, 255, 255, 0.8)");
  c.setLineWidth(2);
  c.strokeRect(b.x, b.y, b.w, b.h);
  c.restore();
  lines(c, {{b.x, b.y + b.h * 0.62, b.x + b.w, b.y + b.h * 0.62}, {b.x + b.w * 0.62, b.y + b.h * 0.62, b.x + b.w * 0.62, b.y + b.h}}, "rgba(255, 255, 255, 0.55)", 1);
}
}  // namespace

const std::vector<CoverDesign>& coverDesigns() {
  static const std::vector<CoverDesign> d = {
      {"classic", "Classic", "cover"},     {"minimal", "Minimal", "cover-minimal"}, {"geometric", "Geometric", "cover-geometric"},
      {"waves", "Waves", "cover-waves"},   {"marble", "Marble", "cover-marble"},   {"leather", "Leather", "cover-leather"},
      {"kraft", "Kraft", "cover-kraft"},   {"dots", "Dots", "cover-dots"},         {"zellige", "Zellige", "cover-zellige"},
      {"arabesque", "Arabesque", "cover-arabesque"}, {"berber", "Amazigh rug", "cover-berber"}, {"botanical", "Botanical", "cover-botanical"},
      {"terrazzo", "Terrazzo", "cover-terrazzo"},    {"sunrise", "Sunrise", "cover-sunrise"},  {"blueprint", "Blueprint", "cover-blueprint"},
      {"tajlid", "Leather & gold", "cover-tajlid"},  {"andalus", "Andalusian", "cover-andalus"}, {"banded", "Modern zellige", "cover-banded"},
  };
  return d;
}

bool isCoverTemplate(const QString& t) { return t == "cover" || t.startsWith("cover-"); }

QString coverDesignOf(const QString& t) {
  for (const auto* list : {&coverDesigns(), &daftarCoverDesigns()})
    for (const CoverDesign& d : *list)
      if (d.tmpl == t) return d.id;
  return "classic";
}

QString coverTemplate(const QString& design) {
  for (const auto* list : {&coverDesigns(), &daftarCoverDesigns()})
    for (const CoverDesign& d : *list)
      if (d.id == design) return d.tmpl;
  return "cover";
}

QString shade(const QString& color, double amount) {
  static const QRegularExpression hex(QStringLiteral("^#?([0-9a-f]{2})([0-9a-f]{2})([0-9a-f]{2})$"), QRegularExpression::CaseInsensitiveOption);
  const auto m = hex.match(color.trimmed());
  if (!m.hasMatch()) return color;
  const double target = amount < 0 ? 0 : 255;
  const double k = std::abs(amount);
  auto ch = [&](int i) { return int(jsRound(m.captured(i).toInt(nullptr, 16) * (1 - k) + target * k)); };
  return QString("rgb(%1, %2, %3)").arg(ch(1)).arg(ch(2)).arg(ch(3));
}

CoverText coverText(const QString& design, double w, double h, const QString& color) {
  if (isPosterCover(design)) {
    // The big title over the subject's ribbon, in the cover's colour; the year in the band.
    const double sx = w / 794, sy = h / 1123;
    const PosterLayout L = posterLayout(design);
    const QString title = color.isEmpty() ? QStringLiteral("#3b2a1a") : shade(color, -0.15);
    return {{60 * sx, (L.titleY - 70) * sy, 674 * sx, 124 * sy}, {241 * sx, h - 48 * sy, 150 * sx, 0}, "center", title, "#fffaf0", "book", 92, 22, "sans", true};
  }
  if (design == "lavande") {
    // On the band, in calligraphy; the year at the bottom left.
    const double sx = w / 794, sy = h / 1123;
    return {{20 * sx, 410 * sy, 620 * sx, 100 * sy}, {60 * sx, h - 84 * sy, 150 * sx, 0}, "center", "#1f1a26", "#1f1a26", "cursive-fr", 72, 21, "sans", true};
  }
  if (design == "nuit") {
    const Box p = nightPanel(w, h);
    return {{p.x + 40, p.y + 46, p.w - 80, std::min(110.0, p.h * 0.2)}, {p.x + 30, p.y + p.h - 64, p.w - 60, 0}, "center", "#1f2937", "#6b7280", "book", 46, 16, "sans"};
  }
  const QString darkTitle = "#1f2937", darkDate = "#6b7280";
  const QString lightTitle = "#ffffff", lightDate = "rgba(255, 255, 255, 0.78)";
  const double m = std::max(48.0, w * 0.08);
  if (design == "minimal") {
    const double y = h * (w > h ? 0.5 : 0.6);
    const double th = std::min(150.0, h * 0.16);
    return {{m, y, w - 2 * m, th}, {m, y + th + 14, w - 2 * m, 0}, "left", lightTitle, lightDate, "sans", 52, 16};
  }
  if (design == "geometric") {
    const double y = h * 0.66;
    const double th = std::min(130.0, h * 0.14);
    return {{m, y, w - 2 * m, th}, {m, y + th + 10, w - 2 * m, 0}, "left", lightTitle, lightDate, "sans", 44, 16};
  }
  if (design == "waves") {
    const double y = h * 0.16;
    const double th = std::min(140.0, h * 0.15);
    return {{m, y, w - 2 * m, th}, {m, y + th + 8, w - 2 * m, 0}, "center", lightTitle, lightDate, "sans", 46, 16};
  }
  if (design == "marble") {
    const Box p = marblePlate(w, h);
    return {{p.x + 24, p.y + 40, p.w - 48, p.h * 0.55 - 40}, {p.x + 24, p.y + p.h * 0.72 - 18, p.w - 48, 0}, "center", "#111827", "#4b5563", "mynerve", 40, 20};
  }
  if (design == "leather") {
    const double y = h * 0.36;
    const double th = std::min(130.0, h * 0.13);
    return {{m + 20, y, w - 2 * m - 40, th}, {m + 20, y + th + 34, w - 2 * m - 40, 0}, "center", "#e8cf8a", "rgba(232, 207, 138, 0.75)", "sans", 40, 15};
  }
  if (design == "kraft") {
    const Box p = kraftLabel(w, h);
    return {{p.x + 22, p.y + 22, p.w - 44, p.h * 0.62 - 22}, {p.x + 22, p.y + p.h * 0.66, p.w - 44, 0}, "center", "#3f2d1c", "#7a6047", "playpen", 38, 17};
  }
  if (design == "zellige") {
    const Box p = zelligePanel(w, h);
    return {{p.x + 30, p.y + 56, p.w - 60, std::min(120.0, p.h * 0.17)}, {p.x + 30, p.y + p.h - 58, p.w - 60, 0}, "center", darkTitle, darkDate, "sans", 44, 16};
  }
  if (design == "arabesque") {
    const Box p = zelligePanel(w, h);
    const double a = archHeight(p);
    return {{p.x + 46, p.y + a * 0.62 + 18, p.w - 92, std::min(110.0, p.h * 0.15)}, {p.x + 30, p.y + p.h - 58, p.w - 60, 0}, "center", darkTitle, darkDate, "sans", 42, 16};
  }
  if (design == "berber") {
    const Box p = zelligePanel(w, h);
    return {{p.x + 34, p.y + 60, p.w - 68, std::min(120.0, p.h * 0.17)}, {p.x + 30, p.y + p.h - 60, p.w - 60, 0}, "center", darkTitle, darkDate, "sans", 44, 16};
  }
  if (design == "tajlid" || design == "andalus" || design == "banded") {
    const Box p = zelligePanel(w, h);
    // (Leather and gold: inside its label, which starts lower.)
    const double top = design == "tajlid" ? tajlidLabel(w, h).y + 30 : p.y + 62;
    return {{p.x + 30, top, p.w - 60, std::min(116.0, p.h * 0.16)}, {p.x + 30, p.y + p.h - 58, p.w - 60, 0}, "center", darkTitle, darkDate, "sans", 44, 16};
  }
  if (design == "botanical") {
    const Box p = botanicalLabel(w, h);
    return {{p.x + 28, p.y + 34, p.w - 56, p.h * 0.6 - 30}, {p.x + 28, p.y + p.h * 0.7, p.w - 56, 0}, "center", darkTitle, darkDate, "sans", 40, 16};
  }
  if (design == "terrazzo") {
    const Box p = terrazzoLabel(w, h);
    return {{p.x + 34, p.y + 26, p.w - 60, p.h * 0.6 - 24}, {p.x + 34, p.y + p.h * 0.68, p.w - 60, 0}, "left", darkTitle, darkDate, "sans", 42, 16};
  }
  if (design == "sunrise") {
    const double y = h * 0.14;
    const double th = std::min(140.0, h * 0.15);
    return {{m, y, w - 2 * m, th}, {m, y + th + 8, w - 2 * m, 0}, "center", lightTitle, lightDate, "sans", 48, 16};
  }
  if (design == "blueprint") {
    const Box b = titleBlock(w, h);
    return {{b.x + 22, b.y + 14, b.w - 44, b.h * 0.62 - 20}, {b.x + 22, b.y + b.h * 0.62 + 18, b.w * 0.62 - 34, 0}, "left", lightTitle, "rgba(255, 255, 255, 0.8)", "sans", 34, 15};
  }
  if (design == "dots") {
    const Circle l = dotsLabel(w, h);
    const double tw = l.r * 1.5;
    return {{l.x - tw / 2, l.y - l.r * 0.42, tw, l.r * 0.62}, {l.x - tw / 2, l.y + l.r * 0.3, tw, 0}, "center", darkTitle, darkDate, "sans", 36, 15};
  }
  const ClassicLayout L = classicLayout(w, h);
  return {L.text.title, L.text.date, "center", darkTitle, darkDate, "sans", 34, 15};
}

void drawCoverDesign(Canvas& c, const QString& tmpl, double w, double h, const QString& color) {
  c.setFill(color);
  c.fillRect(0, 0, w, h);
  c.save();
  const QString d = coverDesignOf(tmpl);
  if (drawDaftarCover(c, d, w, h, color)) {
  } else if (d == "classic") drawClassic(c, w, h, color);
  else if (d == "minimal") drawMinimal(c, w, h);
  else if (d == "geometric") drawGeometric(c, w, h, color);
  else if (d == "waves") drawWaves(c, w, h, color);
  else if (d == "marble") drawMarble(c, w, h, color);
  else if (d == "leather") drawLeather(c, w, h, color);
  else if (d == "kraft") drawKraft(c, w, h, color);
  else if (d == "dots") drawDots(c, w, h, color);
  else if (d == "zellige") drawZellige(c, w, h, color);
  else if (d == "arabesque") drawArabesque(c, w, h, color);
  else if (d == "berber") drawBerber(c, w, h, color);
  else if (d == "tajlid") drawTajlid(c, w, h, color);
  else if (d == "andalus") drawAndalus(c, w, h, color);
  else if (d == "banded") drawBanded(c, w, h, color);
  else if (d == "botanical") drawBotanical(c, w, h, color);
  else if (d == "terrazzo") drawTerrazzo(c, w, h, color);
  else if (d == "sunrise") drawSunrise(c, w, h, color);
  else if (d == "blueprint") drawBlueprint(c, w, h, color);
  c.restore();
}

}  // namespace draw
