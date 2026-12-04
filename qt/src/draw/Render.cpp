#include "Render.h"
#include <QMutex>
#include <QImageReader>
#include <QCache>
#include <QBuffer>

#include <QElapsedTimer>
#include <QHash>
#include <cmath>
#include <list>
#include <utility>

#include "../Core.h"
#include "../Canvas.h"
#include "Elements.h"
#include "Papers.h"

namespace draw {

double clockMs() {
  static QElapsedTimer t = [] {
    QElapsedTimer e;
    e.start();
    return e;
  }();
  return double(t.nsecsElapsed()) / 1e6;
}

QImage paperImage(const QString& tmpl, const QString& color, double w, double h, double scale, QRectF region) {
  thread_local std::list<std::pair<QString, QImage>> cache;  // most recent first (per thread)
  if (region.isEmpty()) region = QRectF(0, 0, w, h);
  // The paper depends only on these: pages alike share one picture (drawn once).
  const QString key = tmpl + QLatin1Char('|') + color + QStringLiteral("|%1|%2|%3|%4|%5|%6|%7").arg(w).arg(h).arg(scale).arg(region.x()).arg(region.y()).arg(region.width()).arg(region.height());
  for (auto it = cache.begin(); it != cache.end(); ++it)
    if (it->first == key) {
      QImage hit = it->second;
      cache.erase(it);
      cache.push_front({key, hit});
      return hit;
    }
  Canvas canvas(std::max(1, int(std::ceil(region.width() * scale))), std::max(1, int(std::ceil(region.height() * scale))));
  canvas.setTransform(scale, 0, 0, scale, -region.x() * scale, -region.y() * scale);
  drawPaper(canvas, tmpl, w, h, color);
  QImage out = canvas.image();
  cache.push_front({key, out});
  if (cache.size() > 10) cache.pop_back();
  return out;
}

QImage elementsImage(const QJsonArray& els, double scale, QRectF region) {
  Canvas canvas(std::max(1, int(std::ceil(region.width() * scale))), std::max(1, int(std::ceil(region.height() * scale))));
  canvas.setTransform(scale, 0, 0, scale, -region.x() * scale, -region.y() * scale);
  for (const QJsonValue& v : els) drawElement(canvas, v.toObject());
  return canvas.image();
}

namespace {

/// A picture's source (a data URL runs to megabytes) as a short key: its
/// length and two hashes of all of it.
QByteArray sourceKey(const QString& src) {
  if (src.size() <= 256) return src.toUtf8();
  return QByteArray::number(src.size()) + ':' + QByteArray::number(qulonglong(qHash(src, size_t(0x9e3779b97f4a7c15ULL))), 36) + ':' +
         QByteArray::number(qulonglong(qHash(src, size_t(0xc2b2ae3d27d4eb4fULL))), 36);
}

/// No picture is kept larger than this (its longer side): a phone's photo is
/// several times what a page can show, and 48 MB decoded.
constexpr int kMaxPictureSide = 3200;

QImage decodePicture(const QByteArray& bytes) {
  QBuffer buf;
  buf.setData(bytes);
  buf.open(QIODevice::ReadOnly);
  QImageReader reader(&buf);
  const QSize size = reader.size();
  // (Asked of the decoder: a JPEG is then read small, not read whole and shrunk.)
  if (size.isValid() && std::max(size.width(), size.height()) > kMaxPictureSide) reader.setScaledSize(size.scaled(kMaxPictureSide, kMaxPictureSide, Qt::KeepAspectRatio));
  QImage img = reader.read();
  if (!img.isNull() && std::max(img.width(), img.height()) > kMaxPictureSide) img = img.scaled(kMaxPictureSide, kMaxPictureSide, Qt::KeepAspectRatio, Qt::SmoothTransformation);
  return img;
}

}  // namespace

QImage imageFor(const QString& src) {
  // One store for every thread that draws (the page, the frame's thread, the
  // thumbnails'), the least lately used let go: each thread keeping its own,
  // for good, held every picture ever shown two or three times over.
  static QMutex lock;
  static QCache<QByteArray, QImage> cache(192 * 1024);  // KB of pixels
  if (src.isEmpty()) return {};
  const QByteArray key = sourceKey(src);
  {
    QMutexLocker l(&lock);
    if (const QImage* hit = cache.object(key)) return *hit;
  }
  QImage img;
  if (src.startsWith("data:")) {
    const int comma = src.indexOf(',');
    if (comma > 0) {
      const QByteArray raw = src.mid(comma + 1).toLatin1();
      img = decodePicture(src.left(comma).endsWith(";base64") ? QByteArray::fromBase64(raw) : QByteArray::fromPercentEncoding(raw));
    }
  } else {
    QString error;
    const QByteArray bytes = InkleafCore::instance()->callBytes("assetBytes", {{"id", src}}, &error);
    if (!bytes.isEmpty()) img = decodePicture(bytes);
  }
  if (img.isNull()) return {};
  img = img.convertToFormat(QImage::Format_ARGB32_Premultiplied);
  QMutexLocker l(&lock);
  cache.insert(key, new QImage(img), std::max<qsizetype>(1, img.sizeInBytes() / 1024));
  return img;
}

QByteArray storablePicture(const QByteArray& bytes, QImage& img, QString& mime) {
  // A camera's photo is several times what a page can show: kept at a size
  // that still prints sharply, so the notebook stays light (to save, to sync,
  // to open). Smaller pictures are kept exactly as they are.
  constexpr int kKeepSide = 2400;
  if (img.isNull() || std::max(img.width(), img.height()) <= kKeepSide) return bytes;
  const QImage small = img.scaled(kKeepSide, kKeepSide, Qt::KeepAspectRatio, Qt::SmoothTransformation);
  QByteArray packed;
  QBuffer buf(&packed);
  buf.open(QIODevice::WriteOnly);
  const bool alpha = small.hasAlphaChannel();
  if (!small.save(&buf, alpha ? "PNG" : "JPEG", alpha ? -1 : 90) || packed.size() >= bytes.size()) return bytes;
  mime = alpha ? QStringLiteral("image/png") : QStringLiteral("image/jpeg");
  img = small;
  return packed;
}

}  // namespace draw
