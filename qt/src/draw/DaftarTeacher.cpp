#include "DaftarTeacher.h"

#include <QBrush>
#include <QColor>
#include <QJSValue>
#include <QLinearGradient>
#include <QPointF>
#include <QRadialGradient>
#include <QRegularExpression>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

#include "../Canvas.h"
#include "Fonts.h"

namespace draw {
namespace {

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

// --- the lavender, and the inks ---------------------------------------------------------

const QColor LAV(0x9b, 0x7f, 0xc4), LAV_DEEP(0x6d, 0x4f, 0x9a), LAV_SOFT(0xe7, 0xdd, 0xf2), LAV_MID(0xc9, 0xb6, 0xe2);
const QColor INK(0x1f, 0x1a, 0x26), GREY(0x55, 0x50, 0x5e);
const QColor TERM1(0xf3, 0xc9, 0xcf), TERM1_INK(0xa1, 0x2a, 0x3c), TERM2(0xcf, 0xe6, 0xcf), TERM2_INK(0x2a, 0x6e, 0x3a);

QColor alpha(QColor c, double a) {
  c.setAlphaF(float(std::clamp(a, 0.0, 1.0)));
  return c;
}
void fill(Canvas& c, const QColor& q) { c.setFill(QBrush(q)); }
void stroke(Canvas& c, const QColor& q, double w) {
  c.setStroke(QBrush(q));
  c.setLineWidth(w);
}

// --- text -------------------------------------------------------------------------------

/// The calligraphy of the headings and labels (Aref Ruqaa), or the plain face.
enum class Face { Callig, Sans, SansBold };
QString fontOf(Face f, double size, const QString& s) {
  if (f == Face::Callig) return QStringLiteral("%1px \"Aref Ruqaa\", \"Noto Naskh Arabic\", \"Noto Sans Arabic\"").arg(size);
  return fontCss("sans", size, f == Face::SansBold, false, isRtl(s));
}
/// Text at (x, baseline y): anchored by its right edge ('r'), centre ('c') or left edge ('l').
double say(Canvas& c, const QString& s, double x, double y, double size, const QColor& col, char anchor = 'r', Face f = Face::Callig, bool heavy = false) {
  c.save();
  const bool rtl = isRtl(s);
  c.setFont(fontOf(f, size, s));
  c.setTextBaseline("alphabetic");
  c.setTextAlign("left");
  c.setDirection(rtl ? "rtl" : "ltr");
  const double w = c.textWidth(s);
  const double x0 = anchor == 'r' ? x - w : anchor == 'c' ? x - w / 2 : x;
  if (heavy) {
    // (Aref Ruqaa has one weight: a fine outline makes it bolder.)
    c.setStroke(QBrush(col));
    c.setLineWidth(size * 0.035);
    c.setLineJoin("round");
    c.strokeText(s, x0, y);
  }
  fill(c, col);
  c.fillText(s, x0, y);
  c.restore();
  return w;
}
/// Text turned to read upwards, centred on (cx, cy).
void sayUp(Canvas& c, const QString& s, double cx, double cy, double size, const QColor& col, double maxLen) {
  c.save();
  c.translate(cx, cy);
  c.rotate(-M_PI / 2);
  c.setFont(fontOf(Face::Callig, size, s));
  double w = c.textWidth(s);
  double sz = size;
  while (w > maxLen && sz > 7) {
    sz -= 0.5;
    c.setFont(fontOf(Face::Callig, sz, s));
    w = c.textWidth(s);
  }
  c.setTextBaseline("middle");
  c.setTextAlign("left");
  c.setDirection("rtl");
  fill(c, col);
  c.fillText(s, -w / 2, 0);
  c.restore();
}

// --- shapes -----------------------------------------------------------------------------

void rrect(Canvas& c, double x, double y, double w, double h, double r) {
  c.beginPath();
  c.roundRect(x, y, w, h, QJSValue(r));
}
void hline(Canvas& c, double x0, double x1, double y, const QColor& col, double w = 1) {
  stroke(c, col, w);
  c.beginPath();
  c.moveTo(x0, y);
  c.lineTo(x1, y);
  c.stroke();
}
void vline(Canvas& c, double x, double y0, double y1, const QColor& col, double w = 1) {
  stroke(c, col, w);
  c.beginPath();
  c.moveTo(x, y0);
  c.lineTo(x, y1);
  c.stroke();
}
void dots(Canvas& c, double x0, double x1, double y) {
  fill(c, alpha(GREY, 0.7));
  for (double x = x1 - 2; x > x0; x -= 4.2) c.fillRect(x, y, 1.3, 1.3);
}

/// A watercolour wash: soft blots of lavender, heavier towards the bottom,
/// and a faint verse in calligraphy behind it all.
void wash(Canvas& c, uint32_t seed, double strength = 1) {
  fill(c, QColor(0xfd, 0xfb, 0xff));
  c.fillRect(0, 0, W, H);
  Rng r(seed);
  for (int i = 0; i < 34; i++) {
    const double t = std::pow(r(), 0.55);  // more of them low on the page
    const double x = r() * W, y = H * (0.25 + 0.85 * t) - 60, rad = 120 + r() * 230;
    const QColor tint = i % 3 == 0 ? QColor(0xb8, 0xa4, 0xd8) : i % 3 == 1 ? QColor(0xa7, 0x8d, 0xcc) : QColor(0xd2, 0xc4, 0xe8);
    QRadialGradient g(x, y, rad, x + (r() - 0.5) * rad * 0.4, y + (r() - 0.5) * rad * 0.4, rad * 0.1);
    g.setColorAt(0, alpha(tint, (0.09 + r() * 0.14) * strength));
    g.setColorAt(0.7, alpha(tint, 0.05 * strength));
    g.setColorAt(1, alpha(tint, 0));
    c.setFill(QBrush(g));
    c.beginPath();
    c.ellipse(x, y, rad, rad * (0.55 + r() * 0.5), r() * M_PI, 0, TAU);
    c.fill();
  }
  // A light mist at the top.
  QLinearGradient top(0, 0, 0, H * 0.4);
  top.setColorAt(0, QColor(255, 255, 255, 140));
  top.setColorAt(1, QColor(255, 255, 255, 0));
  c.setFill(QBrush(top));
  c.fillRect(0, 0, W, H * 0.4);
  c.save();
  c.translate(W / 2, H * 0.47);
  c.rotate(-0.12);
  say(c, QStringLiteral("وَقُل رَّبِّ زِدْنِي عِلْمًا"), 0, 0, 120, alpha(LAV_DEEP, 0.045 * strength), 'c');
  c.restore();
}

/// A heading on a soft lavender band (its edges blurred like a brush stroke).
void banner(Canvas& c, const QString& title, double y, double w = 420, double size = 44) {
  const double x = (W - w) / 2;
  c.save();
  c.setShadowColor(QStringLiteral("rgba(155, 127, 196, 0.9)"));
  c.setShadowBlur(18);
  rrect(c, x, y, w, 62, 18);
  fill(c, alpha(LAV_MID, 0.8));
  c.fill();
  c.restore();
  say(c, title, W / 2, y + 46, size, INK, 'c', Face::Callig, true);
}

/// A small page icon before a section's title.
void docIcon(Canvas& c, double x, double y) {
  stroke(c, GREY, 1.2);
  c.beginPath();
  c.moveTo(x, y);
  c.lineTo(x + 9, y);
  c.lineTo(x + 13, y + 4);
  c.lineTo(x + 13, y + 16);
  c.lineTo(x, y + 16);
  c.closePath();
  c.stroke();
  c.beginPath();
  c.moveTo(x + 9, y);
  c.lineTo(x + 9, y + 4);
  c.lineTo(x + 13, y + 4);
  c.stroke();
}
/// A section's title, at the right, with its icon.
void section(Canvas& c, const QString& t, double y, double right = W - 60) {
  docIcon(c, right - 14, y - 15);
  say(c, t, right - 24, y, 21, INK, 'r', Face::Callig, true);
}

/// A plain table: lines in `col`, the header row tinted.
void grid(Canvas& c, const std::vector<Column>& cols, double top, double headH, double rowH, int rows, const QColor& line, const QColor& head, const QStringList& titles, double titleSize = 15) {
  const double x0 = cols.back().x0, x1 = cols.front().x1, bottom = top + headH + rowH * rows;
  fill(c, QColor(255, 255, 255, 215));
  c.fillRect(x0, top, x1 - x0, bottom - top);
  fill(c, head);
  c.fillRect(x0, top, x1 - x0, headH);
  for (int i = 0; i <= rows; i++) hline(c, x0, x1, top + headH + i * rowH, line, i == 0 ? 1.2 : 0.8);
  for (const Column& k : cols) vline(c, k.x0, top, bottom, line, 0.9);
  vline(c, x1, top, bottom, line, 0.9);
  hline(c, x0, x1, top, line, 1.2);
  for (size_t i = 0; i < cols.size() && i < size_t(titles.size()); i++) say(c, titles[int(i)], (cols[i].x0 + cols[i].x1) / 2, top + headH / 2 + titleSize * 0.38, titleSize, INK, 'c');
}

/// Columns right to left, as fractions of [x0, x1].
std::vector<Column> split(double x0, double x1, std::initializer_list<double> f) {
  std::vector<Column> out;
  double total = 0;
  for (double v : f) total += v;
  double x = x1;
  for (double v : f) {
    const double w = (x1 - x0) * v / total;
    out.push_back({x - w, x});
    x -= w;
  }
  return out;
}

// --- the illustrations ------------------------------------------------------------------

/// A sprig of lavender: a stem, then small buds up its top.
void sprig(Canvas& c, double x, double y, double len, double lean, Rng& r) {
  const double tx = x + lean * len, ty = y - len;
  stroke(c, QColor(0x6f, 0x86, 0x5a), 1.6);
  c.beginPath();
  c.moveTo(x, y);
  c.quadraticCurveTo(x + lean * len * 0.3, y - len * 0.6, tx, ty);
  c.stroke();
  for (int k = 0; k < 9; k++) {
    const double t = 0.45 + k * 0.065;
    const double bx = x + (tx - x) * t + (r() - 0.5) * 4, by = y + (ty - y) * t;
    for (int side : {-1, 1}) {
      c.beginPath();
      c.ellipse(bx + side * 3.2, by, 3.6, 5.6, side * 0.5 + lean, 0, TAU);
      fill(c, k % 2 ? QColor(0x8a, 0x6a, 0xc0) : QColor(0xa8, 0x8b, 0xd6));
      c.fill();
    }
  }
}

/// A stack of old books in lavender, rose and grey, a bunch of lavender on top.
void books(Canvas& c, double cx, double base, double s) {
  struct Book {
    double w, h, dx;
    QColor cover;
  };
  const Book stack[] = {{250, 40, 0, QColor(0x8b, 0x82, 0x9c)}, {232, 34, -10, QColor(0xc9, 0xa0, 0xb4)}, {240, 38, 8, QColor(0x9d, 0x87, 0xc0)},
                        {214, 30, -6, QColor(0xb7, 0xb1, 0xc4)}, {222, 36, 12, QColor(0xd3, 0xb3, 0xc9)}, {196, 30, -4, QColor(0x7c, 0x6a, 0x9c)}};
  c.save();
  c.translate(cx, base);
  c.scale(s, s);
  // The soft shadow on the table.
  QRadialGradient sh(0, 4, 170, 0, 4, 10);
  sh.setColorAt(0, QColor(60, 40, 90, 70));
  sh.setColorAt(1, QColor(60, 40, 90, 0));
  c.setFill(QBrush(sh));
  c.beginPath();
  c.ellipse(0, 4, 170, 18, 0, 0, TAU);
  c.fill();
  double y = 0;
  for (const Book& b : stack) {
    const double x = -b.w / 2 + b.dx, top = y - b.h;
    // The pages, then the cover round them, its spine on the left.
    QLinearGradient pages(0, top, 0, y);
    pages.setColorAt(0, QColor(0xfb, 0xf6, 0xea));
    pages.setColorAt(1, QColor(0xe4, 0xda, 0xc6));
    rrect(c, x + 6, top + 5, b.w - 10, b.h - 10, 3);
    c.setFill(QBrush(pages));
    c.fill();
    stroke(c, QColor(0xc8, 0xbc, 0xa6), 0.6);
    c.beginPath();
    for (double ly = top + 9; ly < y - 6; ly += 3.2) {
      c.moveTo(x + 14, ly);
      c.lineTo(x + b.w - 8, ly);
    }
    c.stroke();
    QLinearGradient cov(0, top, 0, y);
    cov.setColorAt(0, b.cover.lighter(112));
    cov.setColorAt(1, b.cover.darker(118));
    c.setFill(QBrush(cov));
    c.beginPath();
    c.moveTo(x + b.w, top);
    c.lineTo(x + 8, top);
    c.quadraticCurveTo(x - 4, top, x - 4, top + b.h / 2);
    c.quadraticCurveTo(x - 4, y, x + 8, y);
    c.lineTo(x + b.w, y);
    c.lineTo(x + b.w, y - 4);
    c.lineTo(x + 10, y - 4);
    c.lineTo(x + 10, top + 4);
    c.lineTo(x + b.w, top + 4);
    c.closePath();
    c.fill();
    // Bands on the spine.
    fill(c, alpha(b.cover.darker(140), 0.55));
    c.fillRect(x + 1, top + b.h * 0.25, 9, 3);
    c.fillRect(x + 1, top + b.h * 0.7, 9, 3);
    y = top;
  }
  // Lavender on top, tied with a ribbon.
  Rng r(5);
  for (int k = 0; k < 9; k++) sprig(c, -30 + k * 7, y - 2, 80 + r() * 50, -0.35 + k * 0.08, r);
  stroke(c, QColor(0xb0, 0x8d, 0xc8), 3);
  c.beginPath();
  c.moveTo(-34, y - 18);
  c.quadraticCurveTo(-4, y - 10, 34, y - 20);
  c.stroke();
  c.restore();
}

/// A sheet of notepaper with its spiral rings, a little turned.
void notepaper(Canvas& c, double x, double y, double w, double h, double angle, const QColor& under) {
  c.save();
  c.translate(x + w / 2, y + h / 2);
  c.rotate(angle);
  fill(c, under);
  c.fillRect(-w / 2 + 10, -h / 2 + 12, w, h);
  c.setShadowColor(QStringLiteral("rgba(60, 40, 90, 0.25)"));
  c.setShadowBlur(10);
  c.setShadowOffsetY(3);
  fill(c, QColor(0xff, 0xff, 0xff));
  c.fillRect(-w / 2, -h / 2, w, h);
  c.restore();
  c.save();
  c.translate(x + w / 2, y + h / 2);
  c.rotate(angle);
  stroke(c, QColor(0x33, 0x33, 0x3a), 1.4);
  for (double rx = -w / 2 + 16; rx < w / 2 - 8; rx += 15) {
    c.beginPath();
    c.arc(rx, -h / 2 + 2, 5, M_PI * 0.95, M_PI * 2.05);
    c.stroke();
    c.beginPath();
    c.arc(rx, -h / 2 + 8, 1.8, 0, TAU);
    fill(c, QColor(0xb8, 0xb8, 0xc0));
    c.fill();
  }
  c.restore();
}
void binderClip(Canvas& c, double x, double y) {
  fill(c, QColor(0xd6, 0x2c, 0x2c));
  c.beginPath();
  c.moveTo(x - 30, y - 22);
  c.lineTo(x + 30, y - 22);
  c.lineTo(x + 24, y + 12);
  c.lineTo(x - 24, y + 12);
  c.closePath();
  c.fill();
  stroke(c, QColor(0x8a, 0x8a, 0x92), 2.2);
  c.beginPath();
  c.moveTo(x - 14, y - 22);
  c.lineTo(x - 18, y - 44);
  c.lineTo(x - 2, y - 44);
  c.lineTo(x - 6, y - 22);
  c.moveTo(x + 6, y - 22);
  c.lineTo(x + 2, y - 44);
  c.lineTo(x + 18, y - 44);
  c.lineTo(x + 14, y - 22);
  c.stroke();
  fill(c, QColor(0xf0, 0x6a, 0x6a));
  c.fillRect(x - 26, y - 18, 52, 4);
}
void paperclip(Canvas& c, double x, double y) {
  stroke(c, QColor(0xe0, 0x9a, 0x2a), 4);
  c.setLineCap("round");
  c.beginPath();
  c.moveTo(x - 6, y + 30);
  c.lineTo(x - 6, y - 20);
  c.arc(x, y - 20, 6, M_PI, 0);
  c.lineTo(x + 6, y + 36);
  c.arc(x - 1, y + 36, 7, 0, M_PI);
  c.lineTo(x - 8, y - 8);
  c.stroke();
  c.setLineCap("butt");
}
void pushpin(Canvas& c, double x, double y) {
  stroke(c, QColor(0x99, 0x99, 0xa0), 2);
  c.beginPath();
  c.moveTo(x, y + 6);
  c.lineTo(x - 6, y + 22);
  c.stroke();
  QRadialGradient g(x, y, 15, x - 5, y - 5, 2);
  g.setColorAt(0, QColor(0xff, 0x8a, 0x8a));
  g.setColorAt(1, QColor(0xc4, 0x14, 0x24));
  c.setFill(QBrush(g));
  c.beginPath();
  c.arc(x, y, 15, 0, TAU);
  c.fill();
}

// --- the pages --------------------------------------------------------------------------

using Slots = TeacherSlots;
void put(Slots& s, const QString& key, double x, double y, double w) {
  if (!s.map.contains(key)) s.order << key;
  s.map[key] = {x, y, w};
}

/// Label | value cells, two pairs a row (right pair first); `keys` name the values the daftar fills.
void pairs(Canvas& c, Slots& out, double top, double rowH, const std::vector<std::array<QString, 2>>& rows, const QStringList& keys) {
  const std::vector<Column> cols = split(60, W - 60, {0.2, 0.3, 0.2, 0.3});
  const int n = int(rows.size()) / 2 + int(rows.size()) % 2;
  fill(c, QColor(255, 255, 255, 225));
  c.fillRect(60, top, W - 120, n * rowH);
  for (int i = 0; i < n; i++)
    for (int side = 0; side < 2; side++) {
      const int k = i * 2 + side;
      if (k >= int(rows.size())) continue;
      const Column& lab = cols[size_t(side * 2)];
      const Column& val = cols[size_t(side * 2 + 1)];
      fill(c, alpha(LAV_SOFT, 0.9));
      c.fillRect(lab.x0, top + i * rowH, lab.x1 - lab.x0, rowH);
      say(c, rows[size_t(k)][0], lab.x1 - 8, top + i * rowH + rowH / 2 + 5, 14, INK);
      if (!keys.value(k).isEmpty()) put(out, keys[k], val.x0 + 4, top + i * rowH + (rowH - 17) / 2, val.x1 - val.x0 - 8);
    }
  stroke(c, alpha(GREY, 0.6), 0.8);
  for (int i = 0; i <= n; i++) hline(c, 60, W - 60, top + i * rowH, alpha(GREY, 0.6), 0.8);
  for (const Column& k : cols) vline(c, k.x0, top, top + n * rowH, alpha(GREY, 0.6), 0.8);
  vline(c, W - 60, top, top + n * rowH, alpha(GREY, 0.6), 0.8);
}

void profile(Canvas& c, Slots& out) {
  wash(c, 21, 0.75);
  banner(c, QStringLiteral("الورقة الشخصية"), 40);
  section(c, QStringLiteral("المعلومات الشخصية:"), 160);
  pairs(c, out, 176, 40,
        {{QStringLiteral("الاسم الكامل :"), {}}, {QStringLiteral("رقم الهاتف :"), {}}, {QStringLiteral("تاريخ ومكان الازدياد :"), {}}, {QStringLiteral("رقم ب. و. ت :"), {}},
         {QStringLiteral("البريد الإلكتروني :"), {}}, {QStringLiteral("الحالة العائلية :"), {}}},
        {"teacher"});
  section(c, QStringLiteral("المعلومات الإدارية:"), 344);
  pairs(c, out, 360, 40,
        {{QStringLiteral("الأكاديمية الجهوية :"), {}}, {QStringLiteral("السلم والدرجة والرتبة :"), {}}, {QStringLiteral("مديرية التعيين :"), {}}, {QStringLiteral("التخصص :"), {}},
         {QStringLiteral("رقم التأجير :"), {}}, {QStringLiteral("الإطار الحالي :"), {}}, {QStringLiteral("مؤسسة التعيين :"), {}}, {QStringLiteral("سلك التدريس :"), {}},
         {QStringLiteral("تاريخ التعيين :"), {}}, {QStringLiteral("المادة المدرّسة :"), {}}},
        {"region", "", "directorate", "", "payroll", "", "school", "", "", "subject"});
  section(c, QStringLiteral("الشهادات المحصل عليها:"), 610);
  const std::vector<Column> cols = split(60, W - 60, {0.32, 0.43, 0.25});
  grid(c, cols, 626, 38, 46, 6, alpha(GREY, 0.6), alpha(LAV_SOFT, 0.95), {QStringLiteral("الشهادة"), QStringLiteral("المؤسسة"), QStringLiteral("تاريخ الحصول عليها")});
}

constexpr double HOL_TOP = 128, HOL_HEAD = 40;
constexpr int HOL_ROWS = 15;
double holRowH() { return (H - 60 - HOL_TOP - HOL_HEAD) / HOL_ROWS; }
std::vector<Column> holCols() { return split(48, W - 48, {0.08, 0.32, 0.44, 0.16}); }

void holidays(Canvas& c) {
  wash(c, 33, 0.7);
  banner(c, QStringLiteral("لائحة العطل"), 36);
  grid(c, holCols(), HOL_TOP, HOL_HEAD, holRowH(), HOL_ROWS, alpha(GREY, 0.65), alpha(LAV_MID, 0.75),
       {QStringLiteral("ر.ت"), QStringLiteral("العطلة المدرسية"), QStringLiteral("تواريخها"), QStringLiteral("عدد الأيام")}, 16);
  for (int i = 0; i < HOL_ROWS; i++) say(c, QString::number(i + 1), (holCols()[0].x0 + holCols()[0].x1) / 2, HOL_TOP + HOL_HEAD + i * holRowH() + holRowH() / 2 + 5, 13, GREY, 'c', Face::Sans);
}

constexpr double CLS_TOP = 120, CLS_ROW = 64, CLS_GAP = 14;
constexpr int CLS_LEVELS = 4, CLS_CELLS = 6;
constexpr double TT_TOP = 560;

void classes(Canvas& c) {
  wash(c, 45, 0.7);
  banner(c, QStringLiteral("الأقسام المسندة"), 36, 380);
  const ClassRows R = teacherClassRows();
  for (const ClassRows::Row& row : R.rows) {
    fill(c, QColor(255, 255, 255, 220));
    c.fillRect(R.rows[0].cells.back().x0, row.y0, row.label.x1 - R.rows[0].cells.back().x0, row.y1 - row.y0);
    fill(c, alpha(LAV_SOFT, 0.95));
    c.fillRect(row.label.x0, row.y0, row.label.x1 - row.label.x0, row.y1 - row.y0);
    stroke(c, alpha(GREY, 0.55), 0.9);
    c.strokeRect(row.cells.back().x0, row.y0, row.label.x1 - row.cells.back().x0, row.y1 - row.y0);
    for (const Column& k : row.cells) vline(c, k.x1, row.y0, row.y1, alpha(GREY, 0.55), 0.9);
  }
  banner(c, QStringLiteral("جدول الحصص"), TT_TOP - 86, 340);
  const SessionGrid G = teacherSessions();
  const double x0 = G.sessions.back().x0, x1 = W - 48, dayX0 = G.sessions.front().x1;
  const double top = TT_TOP, bottom = G.dayTop.back() + G.rowH;
  fill(c, QColor(255, 255, 255, 225));
  c.fillRect(x0, top, x1 - x0, bottom - top);
  fill(c, alpha(LAV_SOFT, 0.95));
  c.fillRect(x0, top, x1 - x0, G.dayTop[0] - top);
  c.fillRect(dayX0, top, x1 - dayX0, bottom - top);
  const double half = (G.dayTop[0] - top) / 2;
  say(c, QStringLiteral("الفترة الصباحية"), (G.sessions[0].x1 + G.sessions[3].x0) / 2, top + half - 7, 17, INK, 'c', Face::Callig, true);
  say(c, QStringLiteral("الفترة المسائية"), (G.sessions[4].x1 + G.sessions[7].x0) / 2, top + half - 7, 17, INK, 'c', Face::Callig, true);
  for (int k = 0; k < 8; k++) say(c, QStringLiteral("ح%1").arg(k % 4 + 1), (G.sessions[size_t(k)].x0 + G.sessions[size_t(k)].x1) / 2, top + half * 2 - 8, 14, INK, 'c');
  static const char* DAYS[] = {"الإثنين", "الثلاثاء", "الأربعاء", "الخميس", "الجمعة", "السبت"};
  for (int d = 0; d < 6; d++) say(c, QString::fromUtf8(DAYS[d]), (dayX0 + x1) / 2, G.dayTop[size_t(d)] + G.rowH / 2 + 6, 16, INK, 'c', Face::Callig, true);
  const QColor line = alpha(GREY, 0.6);
  for (double y : G.dayTop) hline(c, x0, x1, y, line, 0.9);
  hline(c, x0, x1, bottom, line, 0.9);
  hline(c, x0, dayX0, top + half, line, 0.9);
  hline(c, x0, x1, top, line, 0.9);
  for (int k = 0; k < 8; k++) vline(c, G.sessions[size_t(k)].x0, k == 3 || k == 7 ? top : top + half, bottom, line, k == 3 ? 1.8 : 0.9);
  vline(c, dayX0, top, bottom, line, 0.9);
  vline(c, x1, top, bottom, line, 0.9);
}

/// The months, as said in Morocco.
const char* MONTHS[] = {"يناير", "فبراير", "مارس", "أبريل", "ماي", "يونيو", "يوليوز", "غشت", "شتنبر", "أكتوبر", "نونبر", "دجنبر"};
constexpr double CAL_TOP = 120, CAL_GAP = 14, CAL_X0 = 40;
double calW() { return (W - 2 * CAL_X0 - 2 * CAL_GAP) / 3; }
constexpr double CAL_H = 232, CAL_HEAD = 26, CAL_DAYS = 18;

/// The box of the month `k` (0 = September … 10 = July): three a row, right to left.
QRectF monthBox(int k) {
  const int row = k / 3, col = k % 3;
  const double x1 = W - CAL_X0 - col * (calW() + CAL_GAP);
  return {x1 - calW(), CAL_TOP + row * (CAL_H + CAL_GAP), calW(), CAL_H};
}

void calendar(Canvas& c, int year) {
  wash(c, 57, 0.6);
  banner(c, QStringLiteral("اليومية المدرسية"), 36, 400);
  static const char* WD[] = {"ن", "ث", "ر", "خ", "ج", "س", "ح"};  // Monday … Sunday, right to left
  for (int k = 0; k < 11; k++) {
    const QRectF b = monthBox(k);
    const int m = (8 + k) % 12 + 1, y = m >= 9 ? year : year + 1;
    fill(c, QColor(255, 255, 255, 230));
    c.fillRect(b.x(), b.y(), b.width(), b.height());
    fill(c, alpha(LAV_MID, 0.85));
    c.fillRect(b.x(), b.y(), b.width(), CAL_HEAD);
    say(c, QString::fromUtf8(MONTHS[m - 1]) + " " + QString::number(y), b.center().x(), b.y() + 19, 16, INK, 'c', Face::Callig, true);
    const double cw = b.width() / 7;
    fill(c, alpha(LAV_SOFT, 0.95));
    c.fillRect(b.x(), b.y() + CAL_HEAD, b.width(), CAL_DAYS);
    for (int d = 0; d < 7; d++) say(c, QString::fromUtf8(WD[d]), b.right() - (d + 0.5) * cw, b.y() + CAL_HEAD + 13, 12, INK, 'c', Face::SansBold);
    const QDate first(y, m, 1);
    const double rh = (b.height() - CAL_HEAD - CAL_DAYS) / 6;
    for (QDate d = first; d.month() == m; d = d.addDays(1)) {
      const DayCell cell = calendarCell(year, d);
      if (d.dayOfWeek() == 7) {
        fill(c, alpha(LAV_SOFT, 0.8));
        c.fillRect(cell.x, cell.y, cell.w, cell.h);
      }
      say(c, QString::number(d.day()), cell.x + cell.w / 2, cell.y + rh / 2 + 4.5, 11.5, INK, 'c', Face::Sans);
    }
    const QColor line = alpha(GREY, 0.35);
    for (int r = 0; r <= 6; r++) hline(c, b.x(), b.right(), b.y() + CAL_HEAD + CAL_DAYS + r * rh, line, 0.6);
    for (int d = 1; d < 7; d++) vline(c, b.right() - d * cw, b.y() + CAL_HEAD, b.bottom(), line, 0.6);
    stroke(c, alpha(GREY, 0.6), 1);
    c.strokeRect(b.x(), b.y(), b.width(), b.height());
  }
}

void dates(Canvas& c) {
  wash(c, 69, 0.6);
  const std::vector<Column> cols = split(40, W - 40, {1, 1, 1});
  const double top = 40, head = 74, body = 560;
  fill(c, QColor(255, 255, 255, 225));
  c.fillRect(40, top, W - 80, head + body);
  fill(c, alpha(LAV_MID, 0.8));
  c.fillRect(40, top, W - 80, head);
  const QStringList t1 = {QStringLiteral("تواريخ اللقاءات"), QStringLiteral("تواريخ الاختبارات"), QStringLiteral("تواريخ المداولات")};
  const QStringList t2 = {QStringLiteral("والاجتماعات"), QString(), QString()};
  for (int i = 0; i < 3; i++) {
    const double cx = (cols[size_t(i)].x0 + cols[size_t(i)].x1) / 2;
    say(c, t1[i], cx, top + (t2[i].isEmpty() ? 46 : 32), 21, INK, 'c', Face::Callig, true);
    if (!t2[i].isEmpty()) say(c, t2[i], cx, top + 60, 21, INK, 'c', Face::Callig, true);
    for (double y = top + head + 28; y < top + head + body - 6; y += 26) dots(c, cols[size_t(i)].x0 + 14, cols[size_t(i)].x1 - 14, y);
  }
  stroke(c, alpha(GREY, 0.6), 1);
  c.strokeRect(40, top, W - 80, head + body);
  for (int i = 1; i < 3; i++) vline(c, cols[size_t(i)].x1, top, top + head + body, alpha(GREY, 0.6), 1);
  hline(c, 40, W - 40, top + head, alpha(GREY, 0.6), 1);
  banner(c, QStringLiteral("الرخص الطبية والشخصية"), 700, 440, 40);
  const double t3 = 790, h3 = 300;
  fill(c, QColor(255, 255, 255, 225));
  c.fillRect(40, t3, W - 80, h3);
  fill(c, alpha(LAV_MID, 0.8));
  c.fillRect(40, t3, W - 80, 48);
  const QStringList t4 = {QStringLiteral("نوع الرخصة"), QStringLiteral("المدة"), QStringLiteral("الجهة المانحة ورقمها")};
  for (int i = 0; i < 3; i++) {
    say(c, t4[i], (cols[size_t(i)].x0 + cols[size_t(i)].x1) / 2, t3 + 33, 21, INK, 'c', Face::Callig, true);
    for (double y = t3 + 48 + 24; y < t3 + h3 - 6; y += 26) dots(c, cols[size_t(i)].x0 + 14, cols[size_t(i)].x1 - 14, y);
  }
  stroke(c, alpha(GREY, 0.6), 1);
  c.strokeRect(40, t3, W - 80, h3);
  for (int i = 1; i < 3; i++) vline(c, cols[size_t(i)].x1, t3, t3 + h3, alpha(GREY, 0.6), 1);
  hline(c, 40, W - 40, t3 + 48, alpha(GREY, 0.6), 1);
}

void charter(Canvas& c) {
  wash(c, 81, 0.8);
  banner(c, QStringLiteral("ميثاق القسم"), 34, 440, 52);
  // Four sheets of notepaper: rights, duties, then the rules (the text is the daftar's, editable).
  notepaper(c, 410, 150, 330, 340, 0.015, QColor(0xbc, 0xd4, 0xee));
  notepaper(c, 52, 150, 330, 340, -0.012, QColor(0xbc, 0xd4, 0xee));
  notepaper(c, 410, 560, 330, 330, 0.0, QColor(0xd9, 0xce, 0xec));
  notepaper(c, 52, 560, 330, 330, 0.01, QColor(0xd9, 0xce, 0xec));
  paperclip(c, 560, 150);
  binderClip(c, 140, 160);
  pushpin(c, 450, 572);
  pushpin(c, 700, 880);
  pushpin(c, 90, 572);
}

void level(Canvas& c, const QString& key) {
  wash(c, 93 + uint32_t(key.size()), 1);
  QString number, word = QStringLiteral("إعدادي");
  if (key == "1ac" || key == "1bac") number = QStringLiteral("١");
  else if (key == "2ac" || key == "2bac") number = QStringLiteral("٢");
  else if (key == "3ac") number = QStringLiteral("٣");
  if (key.endsWith("bac")) word = QStringLiteral("باكالوريا");
  else if (key == "tc") word = QStringLiteral("الجذع المشترك");
  else if (key == "x") word = QStringLiteral("أقسامي");
  QLinearGradient g(0, 120, 0, 560);
  g.setColorAt(0, QColor(0xb6, 0x9c, 0xdc));
  g.setColorAt(1, QColor(0x8a, 0x6a, 0xbd));
  c.save();
  c.setShadowColor(QStringLiteral("rgba(60, 40, 90, 0.45)"));
  c.setShadowBlur(8);
  c.setShadowOffsetX(3);
  c.setShadowOffsetY(4);
  if (!number.isEmpty()) {
    c.setFont(fontOf(Face::Callig, 300, number));
    c.setTextAlign("center");
    c.setTextBaseline("alphabetic");
    c.setFill(QBrush(g));
    c.fillText(number, W * 0.66, 380);
  }
  const double size = word.size() > 8 ? 110 : 150;
  c.setFont(fontOf(Face::Callig, size, word));
  c.setDirection("rtl");
  c.setTextAlign("center");
  c.setStroke(QBrush(QColor(0x4d, 0x36, 0x70)));
  c.setLineWidth(3);
  c.setLineJoin("round");
  c.strokeText(word, W / 2, number.isEmpty() ? 420 : 560);
  c.setFill(QBrush(g));
  c.fillText(word, W / 2, number.isEmpty() ? 420 : 560);
  c.restore();
  books(c, W * 0.62, H - 90, 1.35);
}

void lessons(Canvas& c) {
  fill(c, QColor(255, 255, 255));
  c.fillRect(0, 0, W, H);
  const LessonLayout L = teacherLessonLayout();
  const QColor line(0x2a, 0x26, 0x30);
  c.save();
  c.setDash({6, 3, 1.5, 3});
  stroke(c, line, 1);
  const double top = L.bodyTop - 40;
  c.strokeRect(L.x0, top, L.x1 - L.x0, L.bodyBottom - top);
  hline(c, L.x0, L.x1, L.bodyTop, line, 1);
  for (const LessonLayout::Col& k : L.cols) vline(c, k.x0, top, L.bodyBottom, line, 1);
  const double by = L.bodyBottom + 14, bh = H - 18 - by;
  c.strokeRect(L.x0, by, L.x1 - L.x0, bh);
  vline(c, (L.x0 + L.x1) / 2, by, by + bh, line, 1);
  c.restore();
  static const QHash<QString, QString> titles = {{"class", "القسم"}, {"date", "التاريخ"}, {"activities", "المحتوى"}, {"notes", "الملاحظات"}};
  for (const LessonLayout::Col& k : L.cols) {
    say(c, titles.value(k.key), (k.x0 + k.x1) / 2, top + 27, 18, INK, 'c');
    for (int r = 1; r <= L.rows; r++) hline(c, k.x0 + 5, k.x1 - 5, L.bodyTop + r * L.step - 2, QColor(0x9a, 0x96, 0xa2), 0.5);
  }
  say(c, QStringLiteral("ملاحظات رئيس(ة) المؤسسة:"), L.x1 - 12, by + 28, 16, INK);
  say(c, QStringLiteral("ملاحظات مفتش(ة) المادة:"), (L.x0 + L.x1) / 2 - 12, by + 28, 16, INK);
}

// The mark sheets: N° and the names on the right, then the first term's
// columns, then the second's.
struct MarkCol {
  QString label;
  double f;
  int group;  ///< 0: none; 1: the activities' criteria; 2: recitation (inside 1)
};
std::vector<MarkCol> termCols(bool exams, int term) {
  if (exams)
    return {{QStringLiteral("الفرض الأول"), 1, 0}, {QStringLiteral("الفرض الثاني"), 1, 0}, {QStringLiteral("الأنشطة المندمجة"), 1, 0},
            {term == 1 ? QStringLiteral("الامتحان المحلي") : QStringLiteral("الامتحان الجهوي"), 2.2, 0}};
  return {{QStringLiteral("الفرض الأول"), 1, 0},     {QStringLiteral("الفرض الثاني"), 1, 0}, {QStringLiteral("الأنشطة المندمجة"), 1, 0},
          {QStringLiteral("الشفوي 1"), 1, 2},       {QStringLiteral("الشفوي 2"), 1, 2},    {QStringLiteral("الشفوي 3"), 1, 2},
          {QStringLiteral("العناية بالدفتر"), 1, 1}, {QStringLiteral("المشاركة"), 1, 1},     {QStringLiteral("المواظبة والسلوك"), 1, 1}};
}
constexpr double MK_X0 = 22, MK_X1 = W - 22, MK_TOP = 22, MK_HEAD = 168;
struct MarksGeom {
  Column num, name;
  std::vector<Column> marks;
  std::vector<MarkCol> spec;  ///< both terms
  double bodyTop, rowH;
};
MarksGeom marksGeom(const QString& t) {
  const bool exams = t == "daftar-t-marks-b";
  MarksGeom g;
  g.num = {MK_X1 - 26, MK_X1};
  g.name = {g.num.x0 - (exams ? 200 : 150), g.num.x0};
  for (int term : {1, 2})
    for (const MarkCol& m : termCols(exams, term)) g.spec.push_back(m);
  double total = 0;
  for (const MarkCol& m : g.spec) total += m.f;
  double x = g.name.x0;
  for (const MarkCol& m : g.spec) {
    const double w = (g.name.x0 - MK_X0) * m.f / total;
    g.marks.push_back({x - w, x});
    x -= w;
  }
  g.bodyTop = MK_TOP + MK_HEAD;
  g.rowH = (H - 22 - g.bodyTop) / TEACHER_MARKS_ROWS;
  return g;
}

void marks(Canvas& c, const QString& t, Slots& out) {
  fill(c, QColor(255, 255, 255));
  c.fillRect(0, 0, W, H);
  const MarksGeom g = marksGeom(t);
  const int per = int(g.spec.size()) / 2;
  const double bandH = 24, top = MK_TOP, bottom = g.bodyTop + g.rowH * TEACHER_MARKS_ROWS;
  const QColor line(0x22, 0x22, 0x28);
  // The terms' bands.
  for (int term = 0; term < 2; term++) {
    const double x1 = g.marks[size_t(term * per)].x1, x0 = g.marks[size_t(term * per + per - 1)].x0;
    fill(c, term == 0 ? TERM1 : TERM2);
    c.fillRect(x0, top, x1 - x0, bandH);
    say(c, term == 0 ? QStringLiteral("الدورة الأولى") : QStringLiteral("الدورة الثانية"), (x0 + x1) / 2, top + 18, 17, INK, 'c');
    hline(c, x0, x1, top + bandH, line, 0.9);
    // The criteria of the activities' mark, and the recitation inside them.
    int c0 = -1, c1 = -1, r0 = -1, r1 = -1;
    for (int k = 0; k < per; k++) {
      const MarkCol& m = g.spec[size_t(term * per + k)];
      if (m.group >= 1) {
        if (c0 < 0) c0 = k;
        c1 = k;
      }
      if (m.group == 2) {
        if (r0 < 0) r0 = k;
        r1 = k;
      }
    }
    if (c0 >= 0) {
      const double gx1 = g.marks[size_t(term * per + c0)].x1, gx0 = g.marks[size_t(term * per + c1)].x0;
      say(c, QStringLiteral("معايير نقطة الأنشطة المندمجة"), (gx0 + gx1) / 2, top + bandH + 16, 12.5, term == 0 ? TERM1_INK : TERM2_INK, 'c');
      hline(c, gx0, gx1, top + bandH + 22, line, 0.7);
      if (r0 >= 0) {
        const double rx1 = g.marks[size_t(term * per + r0)].x1, rx0 = g.marks[size_t(term * per + r1)].x0;
        say(c, QStringLiteral("الاستظهار"), (rx0 + rx1) / 2, top + bandH + 40, 13, INK, 'c');
        hline(c, rx0, rx1, top + bandH + 46, line, 0.7);
      }
    }
    for (int k = 0; k < per; k++) {
      const MarkCol& m = g.spec[size_t(term * per + k)];
      const Column& col = g.marks[size_t(term * per + k)];
      const double from = top + bandH + (m.group == 2 ? 46 : m.group == 1 ? 22 : 0);
      const QColor ink = m.group ? (term == 0 ? TERM2_INK : TERM1_INK) : k == 2 ? TERM1_INK : INK;
      sayUp(c, m.label, (col.x0 + col.x1) / 2, (from + g.bodyTop) / 2, std::min(15.0, (col.x1 - col.x0) * 0.6), ink, g.bodyTop - from - 10);
      vline(c, col.x0, from, bottom, line, k == per - 1 ? 1.6 : 0.8);
    }
  }
  // The class, the names' column, N°.
  hline(c, g.name.x0, g.name.x1, top + bandH + 4, line, 0.9);
  say(c, QStringLiteral("القسم:"), g.name.x1 - 6, top + 19, 15, TERM1_INK);
  put(out, "class", g.name.x0 + 4, top + 3, g.name.x1 - g.name.x0 - 58);
  say(c, QStringLiteral("أسماء المتعلمين"), (g.name.x0 + g.name.x1) / 2, (top + bandH + g.bodyTop) / 2, 16, TERM1_INK, 'c');
  say(c, QStringLiteral("والمتعلمات"), (g.name.x0 + g.name.x1) / 2, (top + bandH + g.bodyTop) / 2 + 22, 16, TERM1_INK, 'c');
  sayUp(c, QStringLiteral("الرقم الترتيبي"), (g.num.x0 + g.num.x1) / 2, (top + g.bodyTop) / 2, 15, QColor(0x2a, 0x6e, 0x9a), g.bodyTop - top - 10);
  vline(c, g.name.x0, top, bottom, line, 1.4);
  vline(c, g.num.x0, top, bottom, line, 1);
  for (int r = 0; r <= TEACHER_MARKS_ROWS; r++) hline(c, MK_X0, MK_X1, g.bodyTop + r * g.rowH, line, r == 0 ? 1.4 : 0.8);
  for (int r = 0; r < TEACHER_MARKS_ROWS; r++) say(c, QString::number(r + 1), g.num.x1 - 4, g.bodyTop + r * g.rowH + g.rowH / 2 + 4.5, 12, INK, 'r', Face::SansBold);
  stroke(c, line, 1.4);
  c.strokeRect(MK_X0, top, MK_X1 - MK_X0, bottom - top);
}

}  // namespace


// --- the cover --------------------------------------------------------------------------

void lavenderCover(Canvas& c, const QColor& color) {
  // The wash in the cover's colour (lavender by default).
  fill(c, QColor(0xfd, 0xfb, 0xff));
  c.fillRect(0, 0, W, H);
  Rng r(7);
  const QColor tints[] = {color.lighter(150), color.lighter(125), color.lighter(175), color};
  for (int i = 0; i < 40; i++) {
    const double t = std::pow(r(), 0.5);
    const double x = r() * W, y = H * (0.15 + 0.95 * t) - 40, rad = 130 + r() * 250;
    QRadialGradient g(x, y, rad, x, y, rad * 0.1);
    const QColor tint = tints[i % 4];
    g.setColorAt(0, alpha(tint, 0.1 + r() * 0.16));
    g.setColorAt(0.7, alpha(tint, 0.05));
    g.setColorAt(1, alpha(tint, 0));
    c.setFill(QBrush(g));
    c.beginPath();
    c.ellipse(x, y, rad, rad * (0.55 + r() * 0.5), r() * M_PI, 0, TAU);
    c.fill();
  }
  c.save();
  c.translate(W * 0.55, H * 0.66);
  c.rotate(-0.1);
  say(c, QStringLiteral("وَقُل رَّبِّ زِدْنِي عِلْمًا"), 0, 0, 130, alpha(color.darker(130), 0.06), 'c');
  c.restore();
  // The title's band, its edges soft as a brush stroke.
  c.save();
  c.setShadowColor(QStringLiteral("rgba(%1, %2, %3, 0.75)").arg(color.red()).arg(color.green()).arg(color.blue()));
  c.setShadowBlur(22);
  c.setShadowOffsetX(4);
  c.setShadowOffsetY(6);
  fill(c, alpha(color.lighter(165), 0.92));
  c.fillRect(-20, 395, 690, 200);
  c.restore();
  stroke(c, alpha(color.darker(120), 0.35), 1);
  c.strokeRect(-20, 405, 680, 180);
  // A bunch of lavender and a closed book in the corner.
  books(c, W - 120, H - 34, 0.55);
}

// --- the public side --------------------------------------------------------------------

bool isTeacherTemplate(const QString& t) { return t.startsWith(QLatin1String("daftar-t-")); }
bool isTeacherMarks(const QString& t) { return t == "daftar-t-marks-a" || t == "daftar-t-marks-b"; }

QString levelOf(const QString& cls) {
  const QString s = cls.trimmed().toUpper();
  static const QRegularExpression bac(QStringLiteral("^([12])\\s*BAC"));
  static const QRegularExpression college(QStringLiteral("^([123])\\s*(APIC|AC|ASC|ASCG|AEP|/|-|\\.|$|\\s)"));
  static const QRegularExpression arabic(QStringLiteral("^(الأولى|الاولى|الثانية|الثالثة)"));
  if (const auto m = bac.match(s); m.hasMatch()) return m.captured(1) + "bac";
  if (s.startsWith("TC") || s.startsWith(QStringLiteral("ج"))) return "tc";
  if (const auto m = college.match(s); m.hasMatch()) return m.captured(1) + "ac";
  if (const auto m = arabic.match(cls.trimmed()); m.hasMatch()) {
    const QString w = m.captured(1);
    return w.contains(QStringLiteral("ثالث")) ? "3ac" : w.contains(QStringLiteral("ثاني")) ? "2ac" : "1ac";
  }
  return "x";
}
QString levelTemplate(const QString& level) { return "daftar-t-level-" + level; }
QString levelName(const QString& level) {
  static const QHash<QString, QString> names = {{"1ac", "الأولى إعدادي"}, {"2ac", "الثانية إعدادي"}, {"3ac", "الثالثة إعدادي"},
                                                 {"tc", "الجذع المشترك"},  {"1bac", "الأولى باكالوريا"}, {"2bac", "الثانية باكالوريا"}};
  return names.value(level);
}
QString teacherMarksTemplate(const QString& cls) { return levelOf(cls) == "3ac" ? "daftar-t-marks-b" : "daftar-t-marks-a"; }
QString calendarTemplate(int year) { return QStringLiteral("daftar-t-calendar-%1").arg(year); }

void drawLavenderCover(Canvas& c, const QString& color) {
  const QColor q(color.trimmed());
  lavenderCover(c, q.isValid() ? q : LAV);
}

TeacherSlots drawTeacherPage(Canvas& c, const QString& t) {
  TeacherSlots out;
  if (t == "daftar-t-profile") profile(c, out);
  else if (t == "daftar-t-holidays") holidays(c);
  else if (t == "daftar-t-classes") classes(c);
  else if (t.startsWith("daftar-t-calendar-")) calendar(c, t.mid(18).toInt());
  else if (t == "daftar-t-dates") dates(c);
  else if (t == "daftar-t-charter") charter(c);
  else if (t.startsWith("daftar-t-level-")) level(c, t.mid(15));
  else if (t == "daftar-t-lessons") lessons(c);
  else if (isTeacherMarks(t)) marks(c, t, out);
  return out;
}

TableLayout teacherHolidaysTable() { return {holCols(), HOL_TOP + HOL_HEAD, holRowH(), HOL_ROWS}; }

TableLayout teacherMarksTable(const QString& tmpl) {
  const MarksGeom g = marksGeom(tmpl);
  std::vector<Column> cols = {g.num, g.name};
  for (const Column& k : g.marks) cols.push_back(k);
  return {cols, g.bodyTop, g.rowH, TEACHER_MARKS_ROWS};
}

ClassRows teacherClassRows() {
  ClassRows out;
  const double x1 = W - 48, x0 = 48, labelW = 130;
  for (int i = 0; i < CLS_LEVELS; i++) {
    ClassRows::Row row;
    row.y0 = CLS_TOP + i * (CLS_ROW + CLS_GAP);
    row.y1 = row.y0 + CLS_ROW;
    row.label = {x1 - labelW, x1};
    const double cw = (x1 - labelW - x0) / CLS_CELLS;
    for (int k = 0; k < CLS_CELLS; k++) row.cells.push_back({x1 - labelW - (k + 1) * cw, x1 - labelW - k * cw});
    out.rows.push_back(row);
  }
  return out;
}

int SessionGrid::sessionOf(int hour) {
  if (hour >= 8 && hour < 12) return hour - 8;
  if (hour >= 14 && hour < 18) return 4 + hour - 14;
  return -1;
}

SessionGrid teacherSessions() {
  SessionGrid g;
  const double x0 = 48, x1 = W - 48, dayW = 96, head = 64;
  const double sw = (x1 - dayW - x0) / 8;
  for (int k = 0; k < 8; k++) g.sessions.push_back({x1 - dayW - (k + 1) * sw, x1 - dayW - k * sw});
  g.rowH = 66;
  for (int d = 0; d < 6; d++) g.dayTop.push_back(TT_TOP + head + d * g.rowH);
  return g;
}

DayCell calendarCell(int year, const QDate& d) {
  const int m = d.month();
  const int k = m >= 9 ? m - 9 : m + 3;  // September = 0
  if (k < 0 || k > 10 || d.year() != (m >= 9 ? year : year + 1)) return {};
  const QRectF b = monthBox(k);
  const double cw = b.width() / 7, rh = (b.height() - CAL_HEAD - CAL_DAYS) / 6;
  const int lead = QDate(d.year(), m, 1).dayOfWeek() - 1;  // Monday first
  const int i = lead + d.day() - 1;
  return {b.right() - (i % 7 + 1) * cw, b.y() + CAL_HEAD + CAL_DAYS + (i / 7) * rh, cw, rh, true};
}

LessonLayout teacherLessonLayout() {
  LessonLayout L;
  L.x0 = 20;
  L.x1 = W - 20;
  const std::vector<Column> cols = split(L.x0, L.x1, {0.075, 0.125, 0.56, 0.24});
  const char* keys[] = {"class", "date", "activities", "notes"};
  for (size_t i = 0; i < cols.size(); i++) L.cols.push_back({keys[i], cols[i].x0, cols[i].x1});
  L.bodyTop = 62;
  L.step = (5 / 25.4) * 96;
  L.rows = int(std::floor((H - 230 - L.bodyTop) / L.step));
  L.bodyBottom = L.bodyTop + L.rows * L.step;
  return L;
}

}  // namespace draw
