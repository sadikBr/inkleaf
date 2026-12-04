// Undo and redo (qt/src/editor/EditorCore): one history, in the order things
// happened, page changes (outside steps) included; what's undone can't come
// back once something new is done; opening a text box isn't a step.
#include "../editor/EditorCore.h"
#include "SelfTest.h"

using namespace ed;

namespace {
QJsonArray pagesJson(int n) {
  QJsonArray out;
  for (int i = 0; i < n; ++i) out.append(QJsonObject{{"id", QString("p%1").arg(i)}, {"width", 794}, {"height", 1123}, {"template", "blank"}});
  return out;
}
/// A core with `n` empty pages (none read from the store).
struct Core {
  EditorCore c;
  explicit Core(int n) : c(pagesJson(n)) {
    for (auto& p : c.pages) p.elements = Els{};
  }
};
ElPtr dot(const QString& id, double x, double y) {
  El el;
  el.id = id;
  el.kind = Kind::Stroke;
  el.tool = "pen";
  el.color = "#111827";
  el.width = 3;
  el.points = {{x, y, 0.5}, {x + 4, y + 2, 0.5}};
  return makeEl(std::move(el));
}
void draw(EditorCore& c, int page, const QString& id) {
  c.activate(page);
  c.addElement(dot(id, 100, 100));
}
}  // namespace

TEST("undo", "page changes and ink come back in the order they happened") {
  Core k(2);
  EditorCore& c = k.c;
  draw(c, 0, "a");
  c.recordOutside(7);  // a page added
  draw(c, 1, "b");     // written on it
  CHECK_EQ(c.undo(), -1);  // the writing first
  CHECK_EQ(int(c.load(1).size()), 0);
  CHECK_EQ(c.undo(), 7);   // then the page
  CHECK_EQ(c.undo(), -1);  // then the first stroke
  CHECK_EQ(int(c.load(0).size()), 0);
  CHECK(!c.canUndo());
  // And forward again, in the same order.
  CHECK_EQ(c.redo(), -1);
  CHECK_EQ(c.redo(), 7);
  CHECK_EQ(c.redo(), -1);
  CHECK_EQ(int(c.load(1).size()), 1);
}

TEST("undo", "a long history keeps its order (past its limit)") {
  Core k(2);
  EditorCore& c = k.c;
  for (int i = 0; i < 400; ++i) draw(c, 0, QString("s%1").arg(i));
  c.recordOutside(3);
  for (int i = 0; i < 5; ++i) draw(c, 1, QString("t%1").arg(i));
  // The five strokes after the page change are taken back before it.
  for (int i = 0; i < 5; ++i) CHECK_EQ(c.undo(), -1);
  CHECK_EQ(int(c.load(1).size()), 0);
  CHECK_EQ(c.undo(), 3);
}

TEST("undo", "something new done: nothing to redo (page changes too)") {
  Core k(1);
  EditorCore& c = k.c;
  draw(c, 0, "a");
  c.undo();
  CHECK(c.canRedo());
  c.recordOutside(1);  // a page change after the undo
  CHECK(!c.canRedo());
  CHECK_EQ(c.undo(), 1);
  CHECK(c.canRedo());
  draw(c, 0, "b");  // ink after undoing the page change
  CHECK(!c.canRedo());
}

TEST("undo", "opening a text box and leaving it as it was keeps redo") {
  Core k(1);
  EditorCore& c = k.c;
  draw(c, 0, "a");
  c.undo();
  CHECK(c.canRedo());
  // A tap with the text tool opens an empty box; leaving it is no change.
  c.down(0, 300, 300, 0.5, 0, "text", false);
  c.up();
  c.finishTextEdit();
  CHECK(c.canRedo());
  CHECK(!c.canUndo());
  CHECK_EQ(c.redo(), -1);
  CHECK_EQ(int(c.load(0).size()), 1);
}

TEST("undo", "typing in a text box is one step, and clears redo") {
  Core k(1);
  EditorCore& c = k.c;
  draw(c, 0, "a");
  c.undo();
  c.down(0, 300, 300, 0.5, 0, "text", false);
  c.up();
  c.updateEdit("hello");
  c.finishTextEdit();
  CHECK(!c.canRedo());
  CHECK_EQ(int(c.load(0).size()), 1);
  CHECK_EQ(c.undo(), -1);
  CHECK_EQ(int(c.load(0).size()), 0);
}

TEST("undo", "it says where it changed things") {
  Core k(3);
  EditorCore& c = k.c;
  c.activate(2);
  c.addElement(dot("far", 400, 900));
  c.activate(0);
  c.undo();
  CHECK_EQ(c.lastChange.page, 2);
  CHECK(c.lastChange.box.y > 880 && c.lastChange.box.y < 910);
  CHECK(c.lastChange.box.w > 0);
}

TEST("undo", "a deleted page's steps go; page changes stay in place") {
  Core k(3);
  EditorCore& c = k.c;
  draw(c, 0, "a");
  draw(c, 2, "b");
  c.recordOutside(5);
  draw(c, 1, "c");
  // Page p2 deleted: its step goes, the rest keep their order.
  QJsonArray two = pagesJson(3);
  two.removeAt(2);
  c.setPages(two);
  CHECK_EQ(c.undo(), -1);  // c, on p1
  CHECK_EQ(c.undo(), 5);
  CHECK_EQ(c.undo(), -1);  // a, on p0
  CHECK(!c.canUndo());
}

TEST("undo", "a page changed from elsewhere loses only its own history") {
  Core k(2);
  EditorCore& c = k.c;
  draw(c, 0, "a");
  draw(c, 1, "b");
  c.recordOutside(2);
  c.forgetPage(0);
  c.pages[0].elements = Els{};
  CHECK_EQ(c.undo(), 2);
  CHECK_EQ(c.undo(), -1);  // b
  CHECK(!c.canUndo());     // a's step went with its page
}

TEST("undo", "a page that comes back brings its history with it") {
  Core k(2);
  EditorCore& c = k.c;
  draw(c, 1, "w");
  // Page p1 goes (deleted, or a new page taken back) and comes back.
  QJsonArray one = pagesJson(2);
  one.removeAt(1);
  c.setPages(one);
  CHECK(!c.canUndo());  // nothing to undo while it's away
  CHECK(c.hasStepsFor("p1"));
  c.setPages(pagesJson(2));
  c.pages[1].elements = Els{dot("w", 100, 100)};
  CHECK(c.canUndo());
  CHECK_EQ(c.undo(), -1);
  CHECK_EQ(int(c.load(1).size()), 0);
}

// --- saving only what changed ---------------------------------------------------------

namespace {
QStringList ids(const Els& els) {
  QStringList out;
  for (const ElPtr& e : els) out << e->id;
  out.sort();
  return out;
}
}  // namespace

TEST("saving", "a page whose stored state isn't known is written whole") {
  Core k(1);
  EditorCore& c = k.c;
  draw(c, 0, "a");
  draw(c, 0, "b");
  const auto ch = c.changesToStore(0);
  CHECK(ch.whole);
  CHECK_EQ(ids(ch.upsert), QStringList({"a", "b"}));
}

TEST("saving", "after that, only what changed is written") {
  Core k(1);
  EditorCore& c = k.c;
  draw(c, 0, "a");
  draw(c, 0, "b");
  c.markStored(0);
  CHECK(c.changesToStore(0).empty());
  // One more stroke: it alone.
  draw(c, 0, "c");
  auto ch = c.changesToStore(0);
  CHECK(!ch.whole);
  CHECK_EQ(ids(ch.upsert), QStringList({"c"}));
  CHECK(ch.remove.isEmpty());
  c.markStored(0);
  // Undone: it goes; done again: it's back (the same stroke).
  c.undo();
  ch = c.changesToStore(0);
  CHECK(ch.upsert.empty());
  CHECK_EQ(ch.remove, QStringList({"c"}));
  c.markStored(0);
  c.redo();
  ch = c.changesToStore(0);
  CHECK_EQ(ids(ch.upsert), QStringList({"c"}));
  c.markStored(0);
  // Everything moved: everything is written again, nothing taken out.
  c.selectAll();
  c.nudge(3, 0);
  ch = c.changesToStore(0);
  CHECK_EQ(ids(ch.upsert), QStringList({"a", "b", "c"}));
  CHECK(ch.remove.isEmpty());
  c.markStored(0);
  // Everything deleted.
  c.deleteSelection();
  ch = c.changesToStore(0);
  CHECK(ch.upsert.empty());
  CHECK_EQ(ch.remove.size(), 3);
}

TEST("saving", "what's stored isn't trusted once it may have changed from elsewhere") {
  Core k(2);
  EditorCore& c = k.c;
  draw(c, 0, "a");
  c.markStored(0);
  draw(c, 0, "b");  // (unsaved: the page is kept, as it is here)
  c.forgetAll();
  const auto ch = c.changesToStore(0);
  CHECK(ch.whole);
  CHECK_EQ(ids(ch.upsert), QStringList({"a", "b"}));
}

TEST("saving", "a text box being typed in is always written") {
  Core k(1);
  EditorCore& c = k.c;
  c.markStored(0);
  c.down(0, 300, 300, 0.5, 0, "text", false);
  c.up();
  c.updateEdit("he");
  auto ch = c.changesToStore(0);
  CHECK_EQ(int(ch.upsert.size()), 1);
  c.markStored(0);
  // More typed into the same box (changed in place): written again.
  c.updateEdit("hello");
  ch = c.changesToStore(0);
  CHECK_EQ(int(ch.upsert.size()), 1);
  CHECK_EQ(ch.upsert[0]->text, QString("hello"));
  c.markStored(0);
  c.finishTextEdit();
  ch = c.changesToStore(0);
  CHECK_EQ(int(ch.upsert.size()), 1);
  c.markStored(0);
  CHECK(c.changesToStore(0).empty());
}

// --- keeping only the pages near the view loaded -------------------------------------------

TEST("saving", "a page is let go only when the store has all of it") {
  Core k(3);
  EditorCore& c = k.c;
  draw(c, 1, "a");
  c.activate(0);
  // Written on and not saved: it stays.
  CHECK(!c.unloadPage(1));
  c.markStored(1);
  c.pages[1].dirty = false;
  // The page being worked on stays, whatever its state.
  c.activate(1);
  CHECK(!c.unloadPage(1));
  c.activate(0);
  // Saved, and not the one being worked on: it goes, and nothing of it is kept.
  CHECK(c.unloadPage(1));
  CHECK(!c.pages[1].elements);
  CHECK(!c.unloadPage(1));  // (already gone)
}

TEST("saving", "a page read in the background doesn't replace one already here") {
  Core k(2);
  EditorCore& c = k.c;
  draw(c, 0, "mine");
  // Read while it was being written on: what's here wins.
  CHECK(!c.adoptPage(0, Els{dot("old", 10, 10)}));
  CHECK_EQ(ids(c.load(0)), QStringList({"mine"}));
  // A page that isn't loaded takes what was read, as the store has it:
  // nothing to save.
  c.pages[1].elements.reset();
  c.pages[1].stored.reset();
  CHECK(c.adoptPage(1, Els{dot("read", 10, 10)}));
  CHECK_EQ(ids(c.load(1)), QStringList({"read"}));
  CHECK(c.changesToStore(1).empty());
  // And its undo history still works after it's let go and read again.
  c.activate(1);
  c.addElement(dot("new", 50, 50));
  c.markStored(1);
  c.pages[1].dirty = false;
  c.activate(0);
  CHECK(c.unloadPage(1));
}
