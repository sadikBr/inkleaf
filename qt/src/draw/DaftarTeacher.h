// The daftars in the teacher's own layout ("daftar-t-…"), modelled on the
// lavender daftars an Islamic education teacher made for herself: watercolour
// pages with calligraphy headings — her personal page, the holidays, the
// classes and timetable, the school calendar, the dates to keep, the class
// charter, a divider for each level, the lesson log and, for the tankiit, a
// mark sheet with both terms. Drawn on A4 portrait (the caller scales).
#pragma once

#include <QDate>
#include <QHash>
#include <QString>
#include <QStringList>
#include <vector>

#include "DaftarPapers.h"

class Canvas;

namespace draw {

bool isTeacherTemplate(const QString& t);

/// A class's level, for the dividers and the mark sheets: "1ac", "2ac", "3ac"
/// (collège), "tc", "1bac", "2bac", or "x" when the name doesn't say.
QString levelOf(const QString& cls);
/// Its divider page.
QString levelTemplate(const QString& level);
/// Its name ("الأولى إعدادي"…; empty for "x").
QString levelName(const QString& level);
/// The mark sheet for a class (both terms on one page): the integrated
/// activities' criteria, or (3rd year of collège) the local and regional exams.
QString teacherMarksTemplate(const QString& cls);
bool isTeacherMarks(const QString& t);
/// Students on one of those sheets.
constexpr int TEACHER_MARKS_ROWS = 38;
/// The school calendar of the year starting in September `year`.
QString calendarTemplate(int year);

/// What a teacher page draws, and where its values go (A4 coordinates).
struct TeacherSlots {
  QHash<QString, Slot> map;
  QStringList order;
};
TeacherSlots drawTeacherPage(Canvas& c, const QString& t);
/// The cover in her style (a watercolour wash, the title on a soft band), on A4.
void drawLavenderCover(Canvas& c, const QString& color);

// Where the daftar's values go on the pages that list them (A4 coordinates; the caller scales).
TableLayout teacherHolidaysTable();
TableLayout teacherMarksTable(const QString& tmpl);
/// The classes page: a row per level, its name's cell then its classes' cells.
struct ClassRows {
  struct Row {
    Column label;
    std::vector<Column> cells;
    double y0, y1;
  };
  std::vector<Row> rows;
};
ClassRows teacherClassRows();
/// The timetable on the classes page: Monday to Saturday, four morning and four afternoon sessions.
struct SessionGrid {
  std::vector<double> dayTop;  ///< Monday first
  double rowH;
  std::vector<Column> sessions;  ///< morning 1–4, then afternoon 1–4
  /// The session an hour falls in (-1: none).
  static int sessionOf(int hour);
};
SessionGrid teacherSessions();
/// The calendar page: a day's cell (empty when the day isn't on it).
struct DayCell {
  double x = 0, y = 0, w = 0, h = 0;
  bool ok = false;
};
DayCell calendarCell(int year, const QDate& d);
/// The lesson log's columns (right to left: class, date, content, notes).
LessonLayout teacherLessonLayout();

}  // namespace draw
