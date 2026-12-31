// The pages of a daftar annossous (was src/editor/daftarPapers.ts), modelled
// on the printed books Moroccan teachers use: title page, the teacher's
// card, timetable, holidays, diagnostic report, student lists, memos,
// absences and the lesson pages. Arabic first, right to left. Pages are
// designed on A4 portrait and scaled to fit other sizes.
#pragma once

#include <QHash>
#include <QString>
#include <utility>
#include <vector>

class Canvas;

namespace draw {

bool isLessonTemplate(const QString& t);
bool isDaftarTemplate(const QString& t);
/// A daftar tankiit's mark sheet (one term of one class's marks).
bool isMarksTemplate(const QString& t);
/// Its term: 1 or 2 (0: not a mark sheet).
int marksTerm(const QString& t);
/// The mark sheet for a term with these columns: `tests` (1–4) tests, the
/// integrated activities and the average (both written by hand).
QString marksTemplate(int term, int tests, bool activities, bool average);
/// Students on a mark sheet.
constexpr int MARKS_ROWS = 40;
/// The lesson page colour of the class at `classIndex`.
QString lessonTemplateFor(int classIndex);

/// Where a filled-in value goes: a text box (x, top y, width).
struct Slot {
  double x = 0, y = 0, w = 0;
};

/// Draws a daftar page (paper first), scaled from A4 to the page.
void drawDaftarPage(Canvas& c, const QString& tmpl, double w, double h, const QString& paper);
/// Where a daftar page's filled-in values go (keys like "school", "class", "year").
QHash<QString, Slot> daftarSlots(const QString& tmpl, double w, double h);
/// The same, in the order the page lays them out.
std::vector<std::pair<QString, Slot>> daftarSlotList(const QString& tmpl, double w, double h);

struct Column {
  double x0, x1;
};
/// A table's cells in page coordinates: columns right to left, rows from `top`.
struct TableLayout {
  std::vector<Column> cols;
  double top, rowH;
  int rows;
};
TableLayout holidaysLayout(double w, double h);
/// The timetable page's table of the classes by grade: grade, its classes, how many.
TableLayout classTableLayout(double w, double h, const QString& tmpl = QString());

/// A lesson page's table (page coordinates): columns right to left (date,
/// class, time, activities, sign) over a squared body of `rows` rows.
struct LessonLayout {
  struct Col {
    QString key;
    double x0, x1;
  };
  std::vector<Col> cols;
  double x0, x1, bodyTop, bodyBottom, step;
  int rows;
  const Col& col(const QString& key) const;
};
LessonLayout lessonLayout(double w, double h);

/// The timetable page (page coordinates): Monday to Saturday right to left, 08:00 to 18:00.
struct TimetableLayout {
  struct Day {
    int day;  ///< 1 = Monday … 6 = Saturday
    double x0, x1;
  };
  std::vector<Day> days;
  /// Where a time ("HH:MM") falls.
  double yOf(const QString& hhmm) const;
  double k = 1, oy = 0, bodyTop = 0, bottom = 0, from = 8, to = 18;
};
/// (`tmpl`: the timetable page's template, which says how many grades its classes' table has.)
TimetableLayout timetableLayout(double w, double h, const QString& tmpl = QString());
/// A timetable page: the rows of its classes' table, a row per grade (0: not one).
int timetableGrades(const QString& t);
/// The timetable page for this many grades (1 to 6).
QString timetableTemplate(int grades);
/// A mark sheet's table (page coordinates): N°, Massar code, name, the marks, notes.
TableLayout marksLayout(const QString& tmpl, double w, double h);
/// The student list's two tables (right one first).
std::vector<TableLayout> studentsLayout(double w, double h);

}  // namespace draw
