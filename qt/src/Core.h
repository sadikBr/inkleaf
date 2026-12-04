// The Rust core for QML: every command of the old web front end, with the
// same names and arguments (see qt/native/src/lib.rs).
#pragma once

#include <QJSValue>
#include <QJsonValue>
#include <QHash>
#include <atomic>
#include <memory>
#include <QObject>
#include <QPointer>
#include <QJSEngine>
#include <QVariant>
#include <QtQml/qqmlregistration.h>

struct Core;  // opaque, from the Rust side

class InkleafCore : public QObject {
  Q_OBJECT
  QML_NAMED_ELEMENT(InkleafCore)
  QML_SINGLETON
public:
  explicit InkleafCore(QObject* parent = nullptr);
  ~InkleafCore() override;

  static InkleafCore* instance();
  static InkleafCore* create(class QQmlEngine*, class QJSEngine*);

  /// Runs a command; returns its JSON answer (QVariant) or throws a QML error.
  Q_INVOKABLE QVariant call(const QString& cmd, const QVariantMap& args = {});
  /// Runs a slow command (sync, backups) on a worker thread; then calls
  /// `callback(answer, error)` on the GUI thread (error "" on success).
  Q_INVOKABLE void callAsync(const QString& cmd, const QVariantMap& args, const QJSValue& callback);
  /// Asks the AI ({ system, messages, quick }) with the answer streamed:
  /// `onText(piece)` for each new piece, then `onDone(answer, error)`.
  /// Returns an id for `cancelAsk` (the answer so far then comes to onDone).
  Q_INVOKABLE int askStream(const QVariantMap& request, const QJSValue& onText, const QJSValue& onDone);
  Q_INVOKABLE void cancelAsk(int id);
  /// The same from C++: the answer as JSON, `error` set on failure.
  QJsonValue callJson(const QString& cmd, const QJsonObject& args, QString* error = nullptr, const QByteArray& bytes = {});
  /// A command that only reads (elements, pages…), from any thread: touches
  /// nothing of this object but the core itself. `ok` false on failure.
  QJsonValue readJson(const QString& cmd, const QJsonObject& args, bool* ok = nullptr) const;
  /// The answer's JSON text as it comes from the core (no parsing): for big answers.
  QByteArray callRaw(const QString& cmd, const QByteArray& argsJson, QString* error = nullptr);
  /// For commands that return a file (assetBytes, buildDocument, ...).
  QByteArray callBytes(const QString& cmd, const QJsonObject& args, QString* error = nullptr);

  /// Runs a command that makes a file (buildDocument…) and writes it to `path`
  /// (a path or file: URL); returns the path, or throws.
  Q_INVOKABLE QString saveBytes(const QString& path, const QString& cmd, const QVariantMap& args = {});
  /// The folder documents are usually saved in (for save dialogs).
  Q_INVOKABLE QString documentsFolder() const;

  QString dataDir() const { return m_dir; }
  Q_INVOKABLE QString lastError() const { return m_lastError; }

signals:
  /// A command changed the library (the library screen refreshes).
  void libraryChanged();

private:
  ::Core* m_core = nullptr;
  void finishAsync(quint64 id, const QString& cmd, const QByteArray& out, bool ok);
public:
  // (For the streaming worker's messages: GUI thread.)
  void streamText(int id, const QString& piece);
  void streamDone(int id, const QByteArray& out, bool ok);
private:
  QHash<quint64, QJSValue> m_callbacks;  // callAsync's, by id (GUI thread only)
  struct Stream { QJSValue onText, onDone; std::shared_ptr<std::atomic_bool> stop; };
  QHash<int, Stream> m_streams;  // askStream's, by id (GUI thread only)
  quint64 m_nextCall = 0;
  QPointer<QJSEngine> m_engine;
  QString m_dir;
  QString m_lastError;
};
