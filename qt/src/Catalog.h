// Lists and small helpers QML needs (were in the scripts): the paper
// templates, list detection for the text editor and instrument angle snapping.
#pragma once

#include <QHash>
#include <QJSValue>
#include <QObject>
#include <QVariant>
#include <QtQml/qqmlregistration.h>
#include <vector>

struct PaperTemplate {
  QString id, label, category;
  bool pagePreview, hidden;
};
/// Every paper, in the order the paper picker shows them.
const std::vector<PaperTemplate>& paperTemplates();

class Catalog : public QObject {
  Q_OBJECT
  QML_NAMED_ELEMENT(Catalog)
  QML_SINGLETON
public:
  explicit Catalog(QObject* parent = nullptr) : QObject(parent) {}
  /// [{id, label, category, preview ("page" or ""), hidden}].
  Q_INVOKABLE QVariantList templates() const;
  /// "bullet", "number" or "" for the paragraph the text ends in.
  Q_INVOKABLE QString currentList(const QString& text) const;
  /// An instrument angle snapped to whole (or, coarse, 15°) degrees.
  Q_INVOKABLE double snapAngle(double rad, bool coarse) const;
  /// A stored page's writing (its elements on white, no paper) as a PNG data:
  /// URL about `maxSide` pixels on its long side: for the AI to read.
  Q_INVOKABLE QString pageWriting(const QString& pageId, double width, double height, int maxSide = 1400) const;
  /// The same, drawn on another thread (a full page takes a while): `done(picture)` when it's ready.
  Q_INVOKABLE void pageWritingLater(const QString& pageId, double width, double height, int maxSide, const QJSValue& done);

private:
  // (Script values stay on this thread: the worker only knows a number.)
  QHash<quint64, QJSValue> m_waiting;
  quint64 m_nextWaiting = 0;
};
