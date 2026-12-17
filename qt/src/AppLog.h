// The app's log, for when something goes wrong on someone's device: what
// Qt and the app report (warnings, errors), plus a few things noted on
// purpose (the device, memory, the app held up, a stroke turned into a
// shape). Never what's in the notes. Kept in the library folder's logs/
// (a few files of up to 1 MB, the oldest let go); Settings → Updates →
// "Save logs…" puts them in one zip to send (zipLogs, core/src/export.rs).
#pragma once

#include <QString>
#include <functional>

namespace applog {

/// Starts the log in `dir` (made if missing): from now on Qt's messages go
/// there too, after a few lines about the device and this version.
void start(const QString& dir);
/// Whether the log is on (it isn't in tests and developer checks).
bool on();
/// A line in the log (nothing when it isn't on).
void note(const QString& what);
/// What was going on, added to a "held up" line (the page canvas: pen down, pages loaded).
void setContext(std::function<QString()> what);
/// This process's memory in use (resident), in MB; -1 where unknown.
int memoryMb();

}  // namespace applog
