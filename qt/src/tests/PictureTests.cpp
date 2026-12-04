// Pictures on a page (qt/src/draw/Render): kept at a sensible size when put
// in, and drawn from one shared, bounded store.
#include <QBuffer>
#include <QImage>

#include "../draw/Render.h"
#include "SelfTest.h"


namespace {
QByteArray pictureBytes(int w, int h, const char* format, bool alpha = false) {
  QImage img(w, h, alpha ? QImage::Format_ARGB32 : QImage::Format_RGB32);
  img.fill(alpha ? QColor(200, 30, 30, 120) : QColor(200, 30, 30));
  QByteArray out;
  QBuffer buf(&out);
  buf.open(QIODevice::WriteOnly);
  img.save(&buf, format);
  return out;
}
}  // namespace

TEST("pictures", "a camera-sized picture is stored smaller, others as they are") {
  // Small: untouched, byte for byte.
  QByteArray bytes = pictureBytes(800, 600, "PNG");
  QImage img;
  img.loadFromData(bytes);
  QString mime = "image/png";
  CHECK(draw::storablePicture(bytes, img, mime) == bytes);
  CHECK_EQ(mime, QString("image/png"));
  // A photo: its longer side brought down, as a JPEG.
  bytes = pictureBytes(4800, 3600, "BMP");
  img.loadFromData(bytes);
  mime = "image/bmp";
  QByteArray kept = draw::storablePicture(bytes, img, mime);
  CHECK(kept.size() < bytes.size());
  CHECK_EQ(mime, QString("image/jpeg"));
  CHECK_EQ(img.width(), 2400);
  CHECK_EQ(img.height(), 1800);
  QImage back;
  CHECK(back.loadFromData(kept));
  CHECK_EQ(back.size(), QSize(2400, 1800));
  // One that's see-through stays so (a PNG).
  bytes = pictureBytes(3000, 1000, "BMP", true);
  bytes = pictureBytes(3000, 1000, "PNG", true);
  img.loadFromData(bytes);
  mime = "image/png";
  kept = draw::storablePicture(bytes, img, mime);
  CHECK_EQ(mime, QString("image/png"));
  CHECK(back.loadFromData(kept));
  CHECK(back.hasAlphaChannel());
}

TEST("pictures", "drawn from one shared store, very large ones smaller") {
  const auto url = [](const QByteArray& bytes) { return "data:image/png;base64," + QString::fromLatin1(bytes.toBase64()); };
  const QString small = url(pictureBytes(640, 480, "PNG"));
  CHECK_EQ(draw::imageFor(small).size(), QSize(640, 480));
  // Again: the same picture (kept, not read again).
  CHECK_EQ(draw::imageFor(small).cacheKey(), draw::imageFor(small).cacheKey());
  // Two pictures alike but for their middles are told apart.
  QImage a(700, 500, QImage::Format_RGB32), b(700, 500, QImage::Format_RGB32);
  for (int y = 0; y < 500; ++y)
    for (int x = 0; x < 700; ++x) {
      const QRgb v = qRgb((x * 7 + y * 13) % 256, (x * 3) % 256, (y * 5) % 256);
      a.setPixel(x, y, v);
      b.setPixel(x, y, v);
    }
  b.setPixel(350, 250, qRgb(1, 2, 3));
  QByteArray ab, bb;
  QBuffer abuf(&ab), bbuf(&bb);
  abuf.open(QIODevice::WriteOnly);
  bbuf.open(QIODevice::WriteOnly);
  a.save(&abuf, "BMP");
  b.save(&bbuf, "BMP");
  const QString ua = "data:image/bmp;base64," + QString::fromLatin1(ab.toBase64()), ub = "data:image/bmp;base64," + QString::fromLatin1(bb.toBase64());
  CHECK(draw::imageFor(ua).pixel(350, 250) != draw::imageFor(ub).pixel(350, 250));
  // A huge one comes no larger than a page can use.
  const QImage big = draw::imageFor(url(pictureBytes(6400, 1600, "PNG")));
  CHECK_EQ(big.width(), 3200);
  CHECK_EQ(big.height(), 800);
  CHECK(draw::imageFor("data:image/png;base64,AAAA").isNull());
}
