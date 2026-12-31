// The daftar tankiit (دفتر التنقيط, a mark book): made from the setup's values,
// a mark sheet for each term of each class, the students on them (more sheets
// for a big class), and the columns or classes changed later.
#include "../daftar/Daftar.h"
#include "../daftar/DaftarApi.h"
#include "../daftar/Store.h"
#include "../draw/DaftarCovers.h"
#include "../draw/DaftarPapers.h"
#include "CanvasDesk.h"
#include "SelfTest.h"

using namespace daftar;

namespace {

QVariantMap values(const QString& classes) {
  return {{"variant", "tankiit"}, {"teacher", "فاطمة الزهراء"}, {"school", "ثانوية ابن خلدون"}, {"subject", "الرياضيات"}, {"year", "2026-2027"},
          {"classes", classes},  {"timetable", "[]"},            {"holidays", "[]"},          {"cover", "#245f73"},     {"design", "tajlid"},
          {"renames", "{}"},     {"classColors", "{}"},          {"tests", 2},                {"activities", true},    {"average", false}};
}

/// The notebook's pages as "template/section".
QStringList layout(const QString& id) {
  QStringList out;
  for (const QJsonValue& v : store::pages(id)) out << v.toObject()["template"].toString() + "/" + v.toObject()["section"].toString();
  return out;
}

QStringList students(const QString& pageId) {
  QStringList out;
  for (const ed::El& e : store::elements(pageId))
    if (e.role == QStringLiteral("daftar-student")) out << e.text;
  return out;
}

}  // namespace

TEST("tankiit", "made with a mark sheet for each term of each class, in the chosen columns") {
  desk::Desk d;  // (a library of its own)
  CHECK(d.ok);
  DaftarApi api;
  const QString id = api.create(values("1BAC1, TC3"), QString()).value("id").toString();
  CHECK(!id.isEmpty());
  if (id.isEmpty()) return;
  CHECK_EQ(layout(id), QStringList({"cover-tajlid/", "daftar-tankiit-title/", "daftar-marks-s1-2a/1BAC1", "daftar-marks-s2-2a/1BAC1", "daftar-marks-s1-2a/TC3",
                                    "daftar-marks-s2-2a/TC3"}));
  const auto meta = parseDaftar(store::notebook(id)["meta"]);
  CHECK(meta && meta->isTankiit());
  if (!meta) return;
  CHECK_EQ(meta->tests, 2);
  CHECK(meta->activities && !meta->average);
  // The sheet's details are filled in: the class, the subject…
  QStringList fields;
  for (const ed::El& e : store::elements(store::pages(id)[2].toObject()["id"].toString()))
    if (e.role == QStringLiteral("daftar-field")) fields << e.text;
  CHECK(fields.contains("1BAC1"));
  CHECK(fields.contains("الرياضيات"));
}

TEST("tankiit", "a class's students go on both terms' sheets, and a big class gets more sheets") {
  desk::Desk d;
  CHECK(d.ok);
  DaftarApi api;
  const QString id = api.create(values("1BAC1, TC3"), QString()).value("id").toString();
  CHECK(!id.isEmpty());
  if (id.isEmpty()) return;
  QString list;
  for (int i = 1; i <= 45; ++i) list += QStringLiteral("D1300%1\tAlaoui Student%2\n").arg(10000 + i).arg(i);
  const auto meta = parseDaftar(store::notebook(id)["meta"]);
  fillStudents(store::notebook(id), *meta, "1BAC1", parseStudents(list));
  // 45 students: two sheets a term (40 + 5), each term's sheets together.
  CHECK_EQ(layout(id).mid(2, 4), QStringList({"daftar-marks-s1-2a/1BAC1", "daftar-marks-s1-2a/1BAC1", "daftar-marks-s2-2a/1BAC1", "daftar-marks-s2-2a/1BAC1"}));
  const QJsonArray pages = store::pages(id);
  const QStringList first = students(pages[2].toObject()["id"].toString()), second = students(pages[3].toObject()["id"].toString());
  CHECK_EQ(int(first.size()), 40 * 3);  // number, code, name
  CHECK_EQ(int(second.size()), 5 * 3);
  CHECK(second.contains("41") && second.contains("Alaoui Student45"));
  CHECK_EQ(students(pages[4].toObject()["id"].toString()), first);  // the second term's, the same names
  // The other class's sheets are untouched.
  CHECK(students(pages[6].toObject()["id"].toString()).isEmpty());
}

TEST("tankiit", "changed columns redraw every sheet; the names stay; a new class gets its sheets") {
  desk::Desk d;
  CHECK(d.ok);
  DaftarApi api;
  const QString id = api.create(values("1BAC1"), QString()).value("id").toString();
  CHECK(!id.isEmpty());
  if (id.isEmpty()) return;
  const auto before = parseDaftar(store::notebook(id)["meta"]);
  fillStudents(store::notebook(id), *before, "1BAC1", parseStudents("Alaoui Sara\nBennani Omar"));
  const QString sheet = store::pages(id)[2].toObject()["id"].toString();
  QVariantMap v = values("1BAC1, 2BAC3");
  v["tests"] = 4;
  v["average"] = true;
  api.update(id, v);
  CHECK_EQ(layout(id), QStringList({"cover-tajlid/", "daftar-tankiit-title/", "daftar-marks-s1-4am/1BAC1", "daftar-marks-s2-4am/1BAC1", "daftar-marks-s1-4am/2BAC3",
                                    "daftar-marks-s2-4am/2BAC3"}));
  CHECK_EQ(students(sheet), QStringList({"1", "Alaoui Sara", "2", "Bennani Omar"}));
  // Each name still sits in the name column of the new layout.
  const draw::TableLayout T = draw::marksLayout("daftar-marks-s1-4am", 794, 1123);
  for (const ed::El& e : store::elements(sheet))
    if (e.role == QStringLiteral("daftar-student") && e.text.startsWith("A")) CHECK(e.x >= T.cols[2].x0 && e.x + e.w <= T.cols[2].x1 + 0.5);
}

TEST("tankiit", "every mark sheet's columns fit the page") {
  for (int tests = 1; tests <= 4; ++tests)
    for (bool act : {false, true})
      for (bool avg : {false, true}) {
        const QString t = draw::marksTemplate(1, tests, act, avg);
        CHECK(draw::isMarksTemplate(t) && draw::isDaftarTemplate(t));
        const draw::TableLayout T = draw::marksLayout(t, 794, 1123);
        CHECK_EQ(int(T.cols.size()), 3 + tests + (act ? 1 : 0) + (avg ? 1 : 0) + 1);
        // Right to left, no gaps, the notes at least 60 wide, the last row on the page.
        for (size_t k = 1; k < T.cols.size(); ++k) CHECK(std::abs(T.cols[k].x1 - T.cols[k - 1].x0) < 0.01);
        CHECK(T.cols.back().x1 - T.cols.back().x0 >= 60);
        CHECK(T.top + T.rows * T.rowH < 1123 - 40);
      }
  CHECK_EQ(draw::marksTerm("daftar-marks-s2-3am"), 2);
  CHECK_EQ(draw::marksTerm("daftar"), 0);
}

TEST("tankiit", "the daftar's font: what it writes is in it, and a new font rewrites the names") {
  desk::Desk d;
  CHECK(d.ok);
  DaftarApi api;
  QVariantMap v = values("1BAC1");
  v["font"] = "school";
  const QString id = api.create(v, QString()).value("id").toString();
  CHECK(!id.isEmpty());
  if (id.isEmpty()) return;
  const auto meta = parseDaftar(store::notebook(id)["meta"]);
  CHECK(meta && meta->font == "school");
  fillStudents(store::notebook(id), *meta, "1BAC1", parseStudents("Alaoui Sara"));
  const QString sheet = store::pages(id)[2].toObject()["id"].toString();
  auto fonts = [&] {
    QSet<QString> out;
    for (const ed::El& e : store::elements(sheet))
      if (e.isTextish()) out.insert(e.font.value_or(QString()));
    return out;
  };
  CHECK_EQ(fonts(), QSet<QString>({"school"}));
  v["font"] = "neat";
  api.update(id, v);
  CHECK_EQ(fonts(), QSet<QString>({"neat"}));
  CHECK_EQ(parseDaftar(store::notebook(id)["meta"])->font, QString("neat"));
}

TEST("daftar covers", "a printed-daftar cover: the title in the cover's colour, the details where its design puts them") {
  desk::Desk d;
  CHECK(d.ok);
  DaftarApi api;
  QVariantMap v = values("1APIC");
  v.remove("variant");
  v["design"] = "koutoubia";
  v["subject"] = "التربية الإسلامية";
  v["cover"] = "#8a1c2c";
  const QString id = api.create(v, QString()).value("id").toString();
  CHECK(!id.isEmpty());
  if (id.isEmpty()) return;
  const QJsonObject cover = store::pages(id)[0].toObject();
  CHECK_EQ(cover["template"].toString(), QString("cover-koutoubia"));
  auto texts = [&] {
    QHash<QString, ed::El> out;
    for (const ed::El& e : store::elements(cover["id"].toString())) out.insert(e.text, e);
    return out;
  };
  QHash<QString, ed::El> t = texts();
  // The subject on the ribbon (with «مادة»), the teacher in the label, the year in the band.
  CHECK(t.contains("مادة التربية الإسلامية"));
  // The header's lines say what they are (the school's name doesn't).
  CHECK(t.contains("المؤسسة : ثانوية ابن خلدون"));
  CHECK(t.contains("فاطمة الزهراء"));
  CHECK(t.contains("الموسم الدراسي"));
  CHECK(t.contains("2026-2027") && t.value("2026-2027").role == QStringLiteral("cover-date"));
  CHECK(t.contains("دفتر النصوص") && t.value("دفتر النصوص").color != QStringLiteral("#1f2937"));
  CHECK(t.value("مادة التربية الإسلامية").y > 280 && t.value("مادة التربية الإسلامية").y < 340);
  // Changed later: the details follow, nothing doubled.
  v["teacher"] = "مريم";
  api.update(id, v);
  t = texts();
  CHECK(t.contains("مريم") && !t.contains("فاطمة الزهراء"));
  int ribbons = 0;
  for (const ed::El& e : store::elements(cover["id"].toString())) ribbons += e.text == QStringLiteral("مادة التربية الإسلامية");
  CHECK_EQ(ribbons, 1);
}

TEST("daftar covers", "Golden night: the details in its cartouche") {
  desk::Desk d;
  DaftarApi api;
  QVariantMap v = values("TC3");
  v["design"] = "nuit";
  const QString id = api.create(v, QString()).value("id").toString();
  if (id.isEmpty()) return;
  const QJsonObject cover = store::pages(id)[0].toObject();
  CHECK_EQ(cover["template"].toString(), QString("cover-nuit"));
  const draw::Box p = draw::nightPanel(cover["width"].toDouble(), cover["height"].toDouble());
  for (const ed::El& e : store::elements(cover["id"].toString())) {
    if (!e.isTextish()) continue;
    CHECK(e.x >= p.x && e.x + e.w <= p.x + p.w + 1);
    CHECK(e.y >= p.y && e.y <= p.y + p.h);
  }
}

TEST("daftar covers", "a daftar is offered the daftars' covers only, other notebooks the others'") {
  desk::Desk d;
  DaftarApi api;
  QVariantMap v = values("1APIC");
  v.remove("variant");
  const QString daftarId = api.create(v, QString()).value("id").toString();
  const QJsonObject nb = store::createNotebook({{"title", "Notes"}, {"folderId", QJsonValue()}, {"coverColor", "#2563eb"}, {"template", "ruled"}, {"paperColor", "#ffffff"}, {"coverPage", true}});
  auto ids = [&](const QString& id) {
    QStringList out;
    for (const QVariant& x : api.coverDesignsFor(id)) out << x.toMap().value("id").toString();
    return out;
  };
  const QStringList forDaftar = ids(daftarId), forNotes = ids(nb["id"].toString());
  CHECK_EQ(forDaftar.value(0), QString("hassan"));
  CHECK(forDaftar.contains("zellige") && forDaftar.contains("nuit"));
  CHECK(!forDaftar.contains("classic") && !forDaftar.contains("waves"));
  CHECK(forNotes.contains("classic") && forNotes.contains("waves"));
  CHECK(!forNotes.contains("hassan") && !forNotes.contains("zellige") && !forNotes.contains("nuit"));
}

TEST("daftar", "the timetable page's classes table has a row for each grade, and follows a new one") {
  desk::Desk d;
  DaftarApi api;
  QVariantMap v = values("1/1, 1/2, 3/1");
  v.remove("variant");
  const QString id = api.create(v, QString()).value("id").toString();
  if (id.isEmpty()) return;
  auto timetable = [&] {
    for (const QJsonValue& p : store::pages(id))
      if (draw::timetableGrades(p.toObject()["template"].toString())) return p.toObject();
    return QJsonObject();
  };
  CHECK_EQ(timetable()["template"].toString(), QString("daftar-timetable-g2"));
  v["classes"] = "1/1, 1/2, 3/1, TC4";
  api.update(id, v);
  const QJsonObject t = timetable();
  CHECK_EQ(t["template"].toString(), QString("daftar-timetable-g3"));
  QStringList texts;
  for (const ed::El& e : store::elements(t["id"].toString())) texts << e.text;
  CHECK(texts.contains("الجذع المشترك"));
  CHECK(texts.contains("1/1  ·  1/2"));
}
