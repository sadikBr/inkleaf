#include "draw/Elements.h"
#include <QPointer>
#include <thread>
#include <atomic>
#include <QThreadPool>
#include "draw/Strokes.h"
#include "InkCanvas.h"
#include "AppLog.h"
#include <QGuiApplication>
#include "FindText.h"
#include "editor/Table.h"
#include "ContentsPage.h"
#include "PdfOutline.h"
#include <QJSValue>
#include <QTemporaryDir>
#include "PaperImage.h"
#include "editor/Geometry.h"

#include "daftar/DaftarEditor.h"
#include "daftar/Daftar.h"
#include "draw/DaftarPapers.h"

#include <QBuffer>
#include <QClipboard>
#include <QMimeData>
#include <QCursor>
#include <QFile>
#include <QImageReader>
#include <QJsonDocument>
#include <QMatrix4x4>
#include <QPainter>
#include <QPdfWriter>
#include <QPixmap>
#include <QQuickWindow>
#include <QSGClipNode>
#include <QSGFlatColorMaterial>
#include <QSGGeometryNode>
#include <QSGImageNode>
#include <QSGSimpleRectNode>
#include <QSGTransformNode>
#include <QLineF>
#include <QTabletEvent>
#include <QUrl>
#include <QUuid>
#include <algorithm>
#include <cmath>

#include "Core.h"
#ifdef Q_OS_ANDROID
#include <QJniObject>
#include <QtCore/qcoreapplication_platform.h>
#endif
#include "draw/Render.h"
#include "Canvas.h"
#include "Pdf.h"

/// Page pictures drawn the current way start with this (a data: URL parameter):
/// older ones are redrawn in the background.
static constexpr const char* kThumbPrefix = "data:image/jpeg;v=2;base64,";
/// How long the pen stays still on ink to select it, and on blank paper to place a point.
static constexpr int kHoldSelectMs = 500, kHoldPointMs = 900;
/// How much of each thumbnail the pages come with (the core's THUMBNAIL_BRIEF).
static constexpr int kThumbBrief = 48;

namespace {
constexpr float kPageGap = 28;     // page units between pages
constexpr qreal kPad = 32;         // screen pixels beside the pages
constexpr qreal kPadTop = 74;      // above them (room for the tool drawer)
constexpr qreal kPadBottom = 84;
constexpr qreal kTouchpadScale = 3;  // screen pixels scrolled per touchpad pixel (at 100%)   // below them (room for the page controls)
constexpr qreal kMinZoom = 0.25, kMaxZoom = 6;
constexpr float kLazyPen = 1.1f;   // screen pixels the ink may trail the pen
constexpr int kMaxTexture = 4096;  // pixels per side of one picture
constexpr double kLaserHold = 900, kLaserFade = 300, kLaserCoreFade = 480;

double nowMs() { return draw::clockMs(); }
// How often a pen's moves erase (or move things) and move the eraser's ring: about the screen's rate.
constexpr int kMoveEveryMs = 7;

QSGGeometryNode* meshNode(const std::vector<QPointF>& tris, const QColor& color) {
  auto* g = new QSGGeometry(QSGGeometry::defaultAttributes_Point2D(), int(tris.size()));
  g->setDrawingMode(QSGGeometry::DrawTriangles);
  QSGGeometry::Point2D* v = g->vertexDataAsPoint2D();
  for (size_t i = 0; i < tris.size(); ++i) v[i].set(float(tris[i].x()), float(tris[i].y()));
  auto* m = new QSGFlatColorMaterial;
  m->setColor(color);
  auto* n = new QSGGeometryNode;
  n->setGeometry(g);
  n->setMaterial(m);
  n->setFlags(QSGNode::OwnsGeometry | QSGNode::OwnsMaterial);
  return n;
}

/// The same, from corners kept as floats (x, y, x, y, …).
QSGGeometryNode* meshNode(const std::vector<float>& xy, const QColor& color) {
  auto* g = new QSGGeometry(QSGGeometry::defaultAttributes_Point2D(), int(xy.size() / 2));
  g->setDrawingMode(QSGGeometry::DrawTriangles);
  if (!xy.empty()) memcpy(g->vertexData(), xy.data(), xy.size() * sizeof(float));
  auto* m = new QSGFlatColorMaterial;
  m->setColor(color);
  auto* n = new QSGGeometryNode;
  n->setGeometry(g);
  n->setMaterial(m);
  n->setFlags(QSGNode::OwnsGeometry | QSGNode::OwnsMaterial);
  return n;
}

/// A stroke drawn as a mesh (pen and highlighter ink, not dashed)?
bool meshStroke(const ed::El& el) {
  return el.kind == ed::Kind::Stroke && ink::meshDrawn(el.style.value_or(QString()), el.tool == "highlighter") && !el.extra.contains("dash");
}

/// A stroke's mesh, as when it was written. (Reads the element only: safe on any thread.)
std::shared_ptr<std::vector<float>> meshOf(const ed::El& el) {
  std::vector<ink::Point> p;
  p.reserve(el.points.size());
  for (const ed::Pt& q : el.points) p.push_back({float(q[0]), float(q[1]), float(q[2])});
  ink::Mesh m;
  ink::strokeMesh(p, ink::penFromName(el.style.value_or(QString()), el.tool == "highlighter"), float(el.width), el.smooth ? float(*el.smooth) : ink::kSmoothNormal, m);
  auto out = std::make_shared<std::vector<float>>();
  out->reserve(m.tris.size() * 2);
  for (const QPointF& v : m.tris) {
    out->push_back(float(v.x()));
    out->push_back(float(v.y()));
  }
  return out;
}

/// Many strokes' meshes at once, on several threads (this one too).
std::vector<std::shared_ptr<std::vector<float>>> meshesOf(const std::vector<ed::ElPtr>& els, int threads) {
  std::vector<std::shared_ptr<std::vector<float>>> out(els.size());
  std::atomic<size_t> next{0};
  const auto work = [&] {
    for (size_t k = next.fetch_add(16); k < els.size(); k = next.fetch_add(16))
      for (size_t j = k; j < std::min(els.size(), k + 16); ++j) out[j] = meshOf(*els[j]);
  };
  std::vector<std::thread> pool;
  for (int t = 1; t < threads; ++t) pool.emplace_back(work);
  work();
  for (std::thread& t : pool) t.join();
  return out;
}

/// A page's elements, read from the store (from any thread). `ok` false if they couldn't be.
ed::Els readPage(const QString& pageId, bool* ok) {
  ed::Els out;
  const QJsonValue v = InkleafCore::instance()->readJson(QStringLiteral("elements"), {{"pageId", pageId}}, ok);
  if (ok && !*ok) return out;
  for (ed::El& e : ed::fromStored(v.toArray())) out.push_back(ed::makeEl(std::move(e)));
  return out;
}

/// The one thread pages' meshes are worked out on ahead of time.
QThreadPool& meshPool() {
  static QThreadPool* pool = [] {
    auto* p = new QThreadPool(qApp);
    p->setMaxThreadCount(1);
    QObject::connect(qApp, &QCoreApplication::aboutToQuit, p, [p] { p->clear(); p->waitForDone(3000); });
    return p;
  }();
  return *pool;
}

void setMesh(QSGGeometryNode* n, const std::vector<QPointF>& tris, const QColor& color) {
  QSGGeometry* g = n->geometry();
  g->allocate(int(tris.size()));
  QSGGeometry::Point2D* v = g->vertexDataAsPoint2D();
  for (size_t i = 0; i < tris.size(); ++i) v[i].set(float(tris[i].x()), float(tris[i].y()));
  n->markDirty(QSGNode::DirtyGeometry);
  auto* m = static_cast<QSGFlatColorMaterial*>(n->material());
  if (m->color() != color) {
    m->setColor(color);
    n->markDirty(QSGNode::DirtyMaterial);
  }
}

QColor inkColor(const QColor& c, ink::Pen pen) { return ink::liveColor(c, pen); }

void clearChildren(QSGNode* n) {
  while (QSGNode* c = n->firstChild()) {
    n->removeChildNode(c);
    delete c;
  }
}

/// Picture scales in steps of √2, so small zoom changes reuse what's drawn.
double bucket(double s) { return std::clamp(std::pow(2.0, std::ceil(std::log2(std::max(s, 0.05)) * 2) / 2), 0.25, 16.0); }

}  // namespace

// --- setup ------------------------------------------------------------------------

InkCanvas::InkCanvas(QQuickItem* parent) : QQuickItem(parent) {
  makeLayers();
  setAcceptedMouseButtons(Qt::AllButtons);
  setAcceptTouchEvents(true);
  setAcceptHoverEvents(true);
  m_colors = {{"pen", "#111827"}, {"brush", "#111827"}, {"highlighter", "#facc15"}, {"shape", "#111827"}, {"text", "#111827"}, {"sticky", "#fef08a"}, {"laser", "#ff1f1f"}};
  m_widths = {{"pen", 3}, {"brush", 5}, {"highlighter", 18}, {"eraser", 14}, {"shape", 3}, {"text", 20}, {"sticky", 18}};
  updateCursor();
  // A new desk colour (dark mode) repaints the strips around the pages.
  connect(this, &InkCanvas::settingsChanged, this, [this] { repaint(); });
  m_saveTimer.setSingleShot(true);
  m_saveTimer.setInterval(600);
  connect(&m_saveTimer, &QTimer::timeout, this, &InkCanvas::flush);
  // Saved before the app quits, and whenever it stops being the one in use
  // (another window, the phone's home screen): nothing written waits on a timer then.
  connect(qApp, &QCoreApplication::aboutToQuit, this, &InkCanvas::flush);
  if (auto* gui = qobject_cast<QGuiApplication*>(QCoreApplication::instance()))
    connect(gui, &QGuiApplication::applicationStateChanged, this, [this](Qt::ApplicationState st) {
      if (st != Qt::ApplicationActive) flush();
    });
  // Imported PDF pages get their thumbnails in the background, one at a time.
  m_scrollGlide.setInterval(8);
  m_scrollGlide.setTimerType(Qt::PreciseTimer);
  connect(&m_scrollGlide, &QTimer::timeout, this, [this] {
    const QPointF before = m_scroll;
    // Eases out over about a tenth of a second, however often this runs.
    const double now = nowMs();
    const double dt = std::clamp(now - m_glideLast, 1.0, 50.0);
    m_glideLast = now;
    m_scroll += (m_glideTarget - m_scroll) * (1.0 - std::exp(-dt / 32.0));
    if (QLineF(m_scroll, m_glideTarget).length() < 0.75) m_scroll = m_glideTarget;
    clampScroll();
    if (m_scroll == before || m_scroll == m_glideTarget) m_scrollGlide.stop();
    m_overlayDirty = true;
    emit viewChanged();
    refresh();
  });
  // While nothing happens, the pages around the view (several screens either
  // way) are loaded and drawn one at a time, so scrolling never waits for them.
  m_prefetch.setSingleShot(true);
  m_prefetch.setInterval(180);
  connect(&m_prefetch, &QTimer::timeout, this, [this] {
    if (prefetchStep()) m_prefetch.start(15);
  });
  // For the log's "held up" lines: what the page canvas was doing then.
  applog::setContext([self = QPointer<InkCanvas>(this)] {
    if (!self) return QString();
    int built = 0;
    size_t items = 0;
    for (const Page& p : self->m_pages)
      if (!p.items.empty()) ++built, items += p.items.size();
    return QStringLiteral("%1, page %2 of %3, %4 pages drawn (%5 items)")
        .arg(self->m_g.kind != Gesture::None ? QStringLiteral("pen down") : QStringLiteral("pen up"))
        .arg(self->currentPage() + 1)
        .arg(self->m_pages.size())
        .arg(built)
        .arg(items);
  });
  // (INKLEAF_TRACE: every time this thread, the one the pen is read on, was held up.)
  if (qEnvironmentVariableIsSet("INKLEAF_TRACE")) {
    auto* beat = new QTimer(this);
    beat->setTimerType(Qt::PreciseTimer);
    beat->setInterval(4);
    connect(beat, &QTimer::timeout, this, [this] {
      const double now = nowMs();
      if (m_beatMs > 0 && now - m_beatMs > 30) qInfo("stall %.0f ms%s", now - m_beatMs, m_g.kind != Gesture::None ? " (pen down)" : "");
      m_beatMs = now;
    });
    beat->start();
  }
  m_settleInk.setSingleShot(true);
  m_settleInk.setInterval(2000);
  connect(&m_settleInk, &QTimer::timeout, this, [this] {
    // Not between two strokes: when the pen has rested.
    if (m_g.kind != Gesture::None || nowMs() - m_lastInputMs < 1800) return m_settleInk.start();
    settleRecent();
  });
  m_thumbSoon.setSingleShot(true);
  m_thumbSoon.setInterval(1500);
  connect(&m_thumbSoon, &QTimer::timeout, this, &InkCanvas::makeStaleThumbnails);
  m_thumbFill.setSingleShot(true);
  m_thumbFill.setInterval(250);
  // Pages without a picture yet (new pages, the daftar's, imported PDFs'):
  // one at a time while nothing else is going on.
  connect(&m_thumbFill, &QTimer::timeout, this, [this] {
    // Not while you write or scroll (between strokes too): a moment after.
    if (m_g.kind != Gesture::None || m_scrollGlide.isActive() || nowMs() - m_lastInputMs < 1500) return m_thumbFill.start(400);
    // PDF pages drawn for their thumbnails: made into them, a few at a time.
    if (!m_thumbReady.isEmpty()) {
      QElapsedTimer made;
      made.start();
      int n = 0;
      // (Their ink and the JPEG on the thumbnails' thread; only the paper here.)
      for (auto it = m_thumbReady.begin(); it != m_thumbReady.end() && made.elapsed() < 16;) {
        const int at = pageIndexOf(it.key());
        if (at >= 0) thumbnailLater(at, &it.value()), ++n;
        it = m_thumbReady.erase(it);
      }
      return m_thumbFill.start(40);
    }
    // The pages nearest the one you're on first, as many as fit in a short
    // moment; then a breath, so writing and scrolling never wait for them.
    auto stale = [this](int i) {
      const QString t = m_pages[size_t(i)].meta["thumbnail"].toString();
      return !(t.startsWith(QLatin1String(kThumbPrefix)) || (m_pages[size_t(i)].tmpl.startsWith("cover") && !t.isEmpty()));
    };
    std::vector<int> order;
    for (int i = 0; i < int(m_pages.size()); ++i)
      if (stale(i)) order.push_back(i);
    if (order.empty()) return;
    const int here = std::max(0, currentPage());
    std::stable_sort(order.begin(), order.end(), [here](int a, int b) { return std::abs(a - here) < std::abs(b - here); });
    QElapsedTimer spent;
    spent.start();
    int done = 0, drawn = 0;
    for (int i : order) {
      Page& p = m_pages[size_t(i)];
      // A PDF page: its PDF drawn on the renderer's thread, a few at a time
      // (after the pages on screen); the thumbnail is made when it's back.
      if (p.hasPdf()) {
        // (One at each stage at most: asked for, drawn and waiting, being made.)
        if (!m_thumbPending.contains(p.id) && !m_thumbReady.contains(p.id) && !m_thumbMaking.contains(p.id) && !m_thumbFailed.contains(p.id) && m_thumbMaking.size() < 3 &&
            PdfRenderQueue::instance().waiting(PdfRenderQueue::Thumbnail) < 6)
          askThumbnail(i);
        continue;
      }
      // The rest: drawn on the thumbnails' thread, a few at a time.
      if (m_thumbMaking.contains(p.id) || m_thumbFailed.contains(p.id)) continue;
      if (m_thumbMaking.size() >= 3) break;
      thumbnailLater(i);
      ++done;
      ++drawn;
      if (spent.elapsed() > 12) break;
    }
    if (drawn || !m_thumbMaking.isEmpty()) m_thumbFill.start(120);
  });
  m_settle.setSingleShot(true);
  m_settle.setInterval(160);
  connect(&m_settle, &QTimer::timeout, this, [this] {
    renderPictures();
    repaint();
  });
  // What a scratch-out took fades away (about a third of a second).
  m_fadeTick.setInterval(16);
  connect(&m_fadeTick, &QTimer::timeout, this, [this] {
    if (!m_ed) return m_fadeTick.stop();
    const double level = 1 - (nowMs() - m_fadeStart) / 320.0;
    if (level <= 0) {
      m_fadeTick.stop();
      m_ed->clearFade();
    } else {
      m_ed->setFade(level);
    }
    afterCore();
    repaint();
  });
  m_pendingMoveTimer.setSingleShot(true);
  m_pendingMoveTimer.setTimerType(Qt::PreciseTimer);
  m_pendingMoveTimer.setInterval(kMoveEveryMs);
  connect(&m_pendingMoveTimer, &QTimer::timeout, this, &InkCanvas::flushPendingMove);
  m_holdSelect.setSingleShot(true);
  m_holdSelect.setInterval(kHoldSelectMs);
  connect(&m_holdSelect, &QTimer::timeout, this, [this] {
    // Held still on ink: no dot, that word selected.
    if (!m_ed || m_g.kind != Gesture::Draw || m_holdIds.isEmpty()) return;
    if (holdLate(m_holdSelect, kHoldSelectMs)) return;
    m_ed->cancel();
    const bool stylus = m_g.stylus, touch = m_g.touch;
    m_g = Gesture();
    m_liveChanged = true;
    setWriting(false);
    m_ed->selectIds(m_holdPage, m_holdIds);
    m_holdIds.clear();
    // The same press goes on as a move: drag to take the word somewhere else.
    const QPointF p = toPageOf(m_holdPage, m_holdFrom);
    m_ed->down(m_holdPage, p.x(), p.y(), 0.5f, inputMs(), QStringLiteral("lasso"), false);
    m_g.kind = Gesture::Core;
    m_g.page = m_holdPage;
    m_g.stylus = stylus;
    m_g.touch = touch;
    m_g.lastScreen = m_holdFrom;
    afterCore();
    emit selectedByTap();
  });
  m_snapPoll.setInterval(30);
  connect(&m_snapPoll, &QTimer::timeout, this, [this] {
    if (!m_ed) return m_snapPoll.stop();
    if (m_ed->snapTicks != m_snapSeen) {
      m_snapSeen = m_ed->snapTicks;
      hapticTick();
    }
    if (m_g.kind == Gesture::None) m_snapPoll.stop();
  });
  m_holdPoint.setSingleShot(true);
  // (Longer than a firm dot lasts: dotting never makes points.)
  m_holdPoint.setInterval(kHoldPointMs);
  connect(&m_holdPoint, &QTimer::timeout, this, [this] {
    // Held still with the pen where there's nothing: no dot of ink, a point.
    if (!m_ed || m_g.kind != Gesture::Draw || m_holdPage < 0) return;
    if (holdLate(m_holdPoint, kHoldPointMs)) return;
    applog::note(QStringLiteral("pen held still: a point placed"));
    m_ed->cancel();
    m_g = Gesture();
    m_liveChanged = true;
    setWriting(false);
    const QPointF p = toPageOf(m_holdPage, m_holdFrom);
    m_ed->activate(m_holdPage);
    m_ed->addPoint(p.x(), p.y());
    afterCore();
  });
  m_hoverTimer.setSingleShot(true);
  m_hoverTimer.setTimerType(Qt::PreciseTimer);
  m_hoverTimer.setInterval(kMoveEveryMs);
  connect(&m_hoverTimer, &QTimer::timeout, this, [this] { m_hoverAt = nowMs(); emit pointerChanged(); });
  m_laserTick.setInterval(16);
  connect(&m_laserTick, &QTimer::timeout, this, [this] {
    const double now = nowMs();
    // The trail stays while the pen is down and a moment after, then fades.
    if (m_g.kind != Gesture::Laser && m_laserUp >= 0 && now - m_laserUp > kLaserHold + kLaserCoreFade) {
      m_laser.clear();
      m_laserUp = -1;
    }
    const bool fading = m_laserUp >= 0;
    if (m_laser.empty() || !fading) m_laserTick.stop();
    emit laserChanged();
  });
}

namespace {

/// One of the canvas's two layers: its nodes are the canvas's.
class CanvasLayer : public QQuickItem {
public:
  CanvasLayer(InkCanvas* canvas, bool live) : QQuickItem(canvas), m_canvas(canvas), m_live(live) { setFlag(ItemHasContents); }

protected:
  QSGNode* updatePaintNode(QSGNode* old, UpdatePaintNodeData*) override { return m_live ? m_canvas->updateLiveNode(old) : m_canvas->updatePagesNode(old); }

private:
  InkCanvas* m_canvas;
  bool m_live;
};

}  // namespace

void InkCanvas::makeLayers() {
  m_pagesItem = new CanvasLayer(this, false);
  m_liveItem = new CanvasLayer(this, true);
  for (QQuickItem* it : {m_pagesItem, m_liveItem}) {
    it->setSize(size());
    // Smooth ink edges: each is drawn 4× multisampled.
    if (QObject* layer = it->property("layer").value<QObject*>()) {
      layer->setProperty("samples", 4);
      layer->setProperty("enabled", true);
    }
  }
  const auto fit = [this] {
    m_pagesItem->setSize(size());
    m_liveItem->setSize(size());
  };
  connect(this, &QQuickItem::widthChanged, this, fit);
  connect(this, &QQuickItem::heightChanged, this, fit);
}

void InkCanvas::repaint() {
  // (The pages' nodes change only when the pages do: their layer keeps its picture otherwise.)
  if (m_pagesItem) m_pagesItem->update();
  if (m_liveItem) m_liveItem->update();
}

InkCanvas::~InkCanvas() {
  flush();
  if (makePicturesNow()) emit InkleafCore::instance()->libraryChanged();
}

void InkCanvas::itemChange(ItemChange change, const ItemChangeData& value) {
  if (change == ItemSceneChange) {
    if (m_window) m_window->removeEventFilter(this);
    m_window = value.window;
    if (m_window) m_window->installEventFilter(this);
  }
  QQuickItem::itemChange(change, value);
}

// --- the editor core ----------------------------------------------------------------------

void InkCanvas::pushToolState() {
  if (!m_ed) return;
  ed::EditorCore& c = *m_ed;
  // The brush is a pen to the core, with the brush's own kind, colour and size.
  const bool brush = m_tool == "brush";
  c.tool = brush ? QStringLiteral("pen") : m_tool;
  for (auto it = m_colors.begin(); it != m_colors.end(); ++it) c.colors[it.key()] = it.value().toString();
  for (auto it = m_widths.begin(); it != m_widths.end(); ++it) c.widths[it.key()] = it.value().toDouble();
  if (brush) {
    c.colors["pen"] = m_colors.value("brush", m_colors.value("pen")).toString();
    c.widths["pen"] = m_widths.value("brush", m_widths.value("pen", 3)).toDouble();
  }
  c.penStyle = styleNow();
  c.penDash = m_penDash;
  c.penGap = m_penGap;
  c.streamline = m_smoothing;
  c.shapeKind = m_shapeKind;
  c.shapeFill = m_shapeFill;
  c.eraserMode = m_eraserMode;
  c.textFont = m_textFont;
  c.zoom = m_zoom;
  c.viewWidth = width();
}

void InkCanvas::afterCore() {
  if (!m_ed) return;
  static const bool traceCore = qEnvironmentVariableIsSet("INKLEAF_TRACE");
  QElapsedTimer coreTimer;
  coreTimer.start();
  struct CoreDone {
    QElapsedTimer& t;
    ~CoreDone() {
      if (traceCore && t.nsecsElapsed() > 4e6) qInfo("afterCore %.1f ms", t.nsecsElapsed() / 1e6);
    }
  } coreDone{coreTimer};
  ed::EditorCore& c = *m_ed;
  if (double(c.rev) != m_coreRev) {
    m_coreRev = double(c.rev);
    for (int i = 0; i < int(m_pages.size()); ++i)
      if (m_pages[i].synced) syncPage(i);
    emit historyChanged();
    if (c.dirty()) m_saveTimer.start();
  }
  if (c.scratches != m_scratches) {
    m_scratches = c.scratches;
    m_fadeStart = nowMs();
    m_fadeTick.start();
    emit scratchedOut();
  }
  bool shown = false;
  if (double(c.overlayRev) != m_overlayRev) {
    m_overlayRev = double(c.overlayRev);
    m_overlayDirty = true;
    shown = true;
  }
  if (double(c.instrumentRev) != m_instrumentRev) {
    m_instrumentRev = double(c.instrumentRev);
    m_instrument = c.instrument();
    emit instrumentChanged();
  }
  if (double(c.selectionRev) != m_selectionRev) {
    m_selectionRev = double(c.selectionRev);
    syncSelection();
  }
  // Selected items following the pointer.
  QHash<QString, QTransform> next;
  if (const auto lt = c.liveTransform()) {
    const QTransform t(lt->m.a, lt->m.b, lt->m.c, lt->m.d, lt->m.e, lt->m.f);
    for (const QString& id : lt->ids) next.insert(id, t);
  }
  if (next != m_liveTransform) {
    m_liveTransform = next;
    m_liveTransformDirty = true;
    shown = true;
  }
  const bool hidden = c.liveHidden();
  if (hidden != m_liveHidden) {
    m_liveHidden = hidden;
    m_liveChanged = true;
    shown = true;
  }
  // A stroke drawn as a picture is redrawn in the overlay as it grows (and
  // taken away from it once it's on the page).
  const bool pic = livePicture();
  if (pic || m_livePicShown) {
    m_overlayDirty = true;
    m_livePicShown = pic;
  }
  if (shown) {
    ++m_gestureRev;
    emit gestureShown();
  }
  refresh();
}

void InkCanvas::syncSelection() {
  m_selection = m_ed ? m_ed->selectionInfo() : QVariantMap();
  emit selectionChanged();
}

void InkCanvas::syncEditing() {
  QVariantMap next;
  if (m_ed && m_ed->editing()) {
    next = m_ed->editing()->toJson().toVariantMap();
    next["page"] = m_ed->active;
  }
  if (next != m_editing) {
    m_editing = next;
    emit editingChanged();
  }
}

/// Brings page `i`'s items in line with the core's elements (only changed ones are rebuilt).
void InkCanvas::syncPage(int i) {
  static const bool trace = qEnvironmentVariableIsSet("INKLEAF_TRACE");
  QElapsedTimer timer;
  timer.start();
  Page& pg = m_pages[i];
  // What changed since the page's items were built (an element's rev
  // changes when it does), in z order; hidden ones (being edited, or part
  // of a gesture) left out.
  struct Want {
    QString id;
    double rev;
  };
  std::vector<Want> want;
  std::unordered_map<QString, std::shared_ptr<Item>> fresh;
  const ed::Els& els = m_ed->load(i);
  // A page not being worked on whose elements are the very same ones as when
  // its items were last built: nothing to do. (Every stroke asks this of each
  // loaded page; looking each element up again took longer the more pages
  // and ink the notebook had.)
  const bool resting = i != m_ed->active;
  if (resting && pg.synced && pg.syncedEls && *pg.syncedEls == els) return;
  if (resting) pg.syncedEls = els;
  else pg.syncedEls.reset();
  want.reserve(els.size());
  int fetched = 0;
  const bool wasSynced = pg.synced;
  // Many meshes to work out (a page of ink shown for the first time): on
  // several threads at once, so the wait is a fraction of what one would take.
  {
    std::vector<ed::ElPtr> need;
    for (const ed::ElPtr& el : els) {
      if (!meshStroke(*el) || m_meshReady.contains(el->rev)) continue;
      const auto found = pg.byId.find(el->id);
      if (found != pg.byId.end() && found->second->rev == double(el->rev)) continue;
      need.push_back(el);
    }
    if (need.size() >= 48) {
      const int threads = std::clamp(int(std::thread::hardware_concurrency()) - 1, 1, 6);
      const auto made = meshesOf(need, threads);
      for (size_t k = 0; k < need.size(); ++k) m_meshReady.insert(need[k]->rev, made[k]);
    }
  }
  for (const ed::ElPtr& el : els) {
    if (m_ed->isHidden(i, el->id)) continue;
    const double rev = double(el->rev);
    want.push_back({el->id, rev});
    auto found = pg.byId.find(el->id);
    if (found != pg.byId.end() && found->second->rev == rev) continue;
    ++fetched;
    auto it = std::make_shared<Item>();
    it->id = el->id;
    it->rev = rev;
    const ed::Rect& b = ed::EditorCore::boxOf(*el);
    const QRectF box(b.x, b.y, b.w, b.h);
    if (el->kind == ed::Kind::Stroke) {
      const QString style = el->style.value_or(QString());
      const bool hl = el->tool == "highlighter";
      if (meshStroke(*el)) {
        // Pen and highlighter ink: a mesh, as when it was written (dashed lines are pictures).
        it->mesh = true;
        const ink::Pen pen = ink::penFromName(style, hl);
        // (Worked out already, ahead of time or just above; else here.)
        if (const auto ready = m_meshReady.constFind(el->rev); ready != m_meshReady.constEnd()) {
          it->verts = *ready;
          m_meshReady.erase(ready);
        } else {
          it->verts = meshOf(*el);
        }
        it->color = inkColor(Canvas::parseColor(el->color.isEmpty() ? QStringLiteral("#111827") : el->color), pen);
        // A new stroke on the page being written on: recent (if it's on top, below).
        it->recent = wasSynced && !resting && found == pg.byId.end();
      } else {
        // Textured nibs: drawn as pictures.
        it->data = el->toJson();
        it->rect = box.adjusted(-6, -6, 6, 6);
      }
    } else {
      it->data = el->toJson();
      const double pad = el->kind == ed::Kind::Sticky ? 18 : el->kind == ed::Kind::Shape ? 12 : 6;
      // Text: room for what fonts draw outside the line (Arabic dots and marks
      // above, tails below, swashes at the sides), which grows with the size.
      const double fs = el->kind == ed::Kind::Text ? el->fontSize.value_or(20) : 0;
      const double v = std::max(pad, fs * 0.75), h = std::max(pad, fs * 0.4);
      it->rect = box.adjusted(-h, -v, h, v);
    }
    fresh.emplace(it->id, it);
  }
  std::vector<std::shared_ptr<Item>> items;
  items.reserve(want.size());
  std::unordered_map<QString, std::shared_ptr<Item>> byId;
  bool changed = !pg.synced || want.size() != pg.items.size();
  for (const Want& w : want) {
    std::shared_ptr<Item> it;
    if (auto nf = fresh.find(w.id); nf != fresh.end()) {
      it = nf->second;
      changed = true;
      if (auto old = pg.byId.find(w.id); old != pg.byId.end()) m_graveyard.push_back(old->second);
    } else if (auto old = pg.byId.find(w.id); old != pg.byId.end()) {
      it = old->second;
    } else {
      continue;
    }
    if (!changed && (items.size() >= pg.items.size() || pg.items[items.size()] != it)) changed = true;
    items.push_back(it);
    byId.emplace(w.id, it);
  }
  for (auto& [id, it] : pg.byId)
    if (!byId.count(id) && !fresh.count(id)) {
      m_graveyard.push_back(it);
      changed = true;
    }
  // The recent strokes are the ones on top of the page being written on: one
  // with settled ink over it, or on a page that's been left, joins its page.
  {
    bool top = !resting;
    int count = 0;
    for (auto k = items.rbegin(); k != items.rend(); ++k) {
      Item& it = **k;
      if (!it.recent) top = false;
      else if (!top) it.recent = false;
      else ++count;
    }
    // (Many: they join the page now, rather than weigh on every frame.)
    if (count > 400)
      for (auto& it : items) it->recent = false;
  }
  std::vector<std::shared_ptr<Item>> settled;
  settled.reserve(items.size());
  for (const auto& it : items)
    if (!it->recent) settled.push_back(it);
  pg.items = std::move(items);
  pg.byId = std::move(byId);
  pg.synced = true;
  if (changed) {
    pg.changes++;
    ++m_recentRev;
  }
  // The page's own picture is made again only when its settled items changed.
  if (!wasSynced || settled != pg.settled) {
    pg.settled = std::move(settled);
    pg.version++;
  }
  if (!resting && std::any_of(pg.items.begin(), pg.items.end(), [](const auto& it) { return it->recent; })) m_settleInk.start();
  if (trace && timer.nsecsElapsed() > 3e6) qInfo("syncPage %d %.1f ms (%d fetched)", i, timer.nsecsElapsed() / 1e6, fetched);
}

void InkCanvas::settleRecent() {
  bool any = false;
  for (Page& pg : m_pages) {
    bool here = false;
    for (auto& it : pg.items)
      if (it->recent) it->recent = false, here = true;
    if (!here) continue;
    pg.settled = pg.items;
    pg.version++;
    any = true;
  }
  if (!any) return;
  ++m_recentRev;
  repaint();
}

double InkCanvas::idleMs() const { return nowMs() - m_lastInputMs; }

qreal InkCanvas::nearReach() const { return std::max<qreal>(height() / std::max(0.05, m_zoom) * 2.5, 3000); }

void InkCanvas::dropItems(int i) {
  Page& p = m_pages[size_t(i)];
  if (p.items.empty() && !p.synced) return;
  for (auto& it : p.items) m_graveyard.push_back(it);
  p.items.clear();
  p.byId.clear();
  p.settled.clear();
  p.syncedEls.reset();
  p.synced = false;
  p.version++;
  p.changes++;
  ++m_recentRev;
  // Its elements too (read again when it comes near), unless something of it isn't saved.
  if (m_ed) m_ed->unloadPage(i);
}

bool InkCanvas::meshLater(int i) {
  if (!m_ed || i < 0 || i >= int(m_pages.size())) return false;
  const Page& pg = m_pages[size_t(i)];
  if (m_meshing.contains(pg.id)) return true;
  if (m_loadFailed.contains(pg.id)) return false;
  // Not read yet: read there too (reading a full page takes longer than its meshes).
  const bool loaded = m_ed->pages[size_t(i)].elements.has_value();
  std::vector<ed::ElPtr> need;
  if (loaded) {
    for (const ed::ElPtr& el : m_ed->load(i)) {
      if (!meshStroke(*el) || m_meshReady.contains(el->rev)) continue;
      const auto found = pg.byId.find(el->id);
      if (found != pg.byId.end() && found->second->rev == double(el->rev)) continue;
      need.push_back(el);
    }
    if (need.size() < 48) return false;
  }
  // (Those of pages scrolled past before they were used don't pile up.)
  if (m_meshReady.size() > 30000) m_meshReady.clear();
  const QString id = pg.id;
  m_meshing.insert(id);
  const quint64 pageGen = m_pageGen.value(id), storeGen = m_storeGen;
  QPointer<InkCanvas> self(this);
  meshPool().start([self, id, need, loaded, pageGen, storeGen]() mutable {
    ed::Els els;
    bool ok = true;
    if (!loaded) {
      els = readPage(id, &ok);
      for (const ed::ElPtr& el : els)
        if (meshStroke(*el)) need.push_back(el);
    }
    const auto made = meshesOf(need, 1);
    QMetaObject::invokeMethod(qApp, [self, id, need, made, els, loaded, ok, pageGen, storeGen] {
      if (!self) return;
      InkCanvas& c = *self;
      c.m_meshing.remove(id);
      const int at = c.pageIndexOf(id);
      // (Still wanted: not left behind, nor drawn meanwhile, nor scrolled far past.)
      if (at < 0 || !c.m_ed || c.m_pages[size_t(at)].synced) return;
      {
        const Page& pg = c.m_pages[size_t(at)];
        const QPointF o = c.origin();
        const qreal viewTop = -o.y() / c.m_zoom, viewBottom = (c.height() - o.y()) / c.m_zoom;
        const qreal d = pg.top > viewBottom ? pg.top - viewBottom : pg.top + pg.h < viewTop ? viewTop - (pg.top + pg.h) : 0;
        if (d > c.nearReach() * 1.8) return;
      }
      if (!loaded) {
        if (!ok) {
          // It couldn't be read there: read here, the usual way.
          c.m_loadFailed.insert(id);
          return c.refresh();
        }
        // What the store holds of it changed meanwhile (saved, reloaded): asked again.
        if (pageGen != c.m_pageGen.value(id) || storeGen != c.m_storeGen || !c.m_ed->adoptPage(at, els)) return c.refresh();
      }
      for (size_t k = 0; k < need.size(); ++k) c.m_meshReady.insert(need[k]->rev, made[k]);
      c.refresh();
    }, Qt::QueuedConnection);
  });
  return true;
}

// --- loading --------------------------------------------------------------------------

void InkCanvas::setNotebookId(const QString& id) {
  if (id == m_notebookId) return;
  flush();
  finishPictures();
  m_thumbStale.clear();
  m_notebookId = id;
  // Another notebook: none of this one's history.
  ++m_storeGen;
  m_loadFailed.clear();
  m_meshReady.clear();
  if (m_ed) m_ed->forgetAll();
  m_ops.clear();
  emit notebookIdChanged();
  loadNotebook();
}

void InkCanvas::loadNotebook() {
  m_pages.clear();
  m_g = Gesture();
  m_scroll = {};
  m_fitPending = true;
  m_ed.reset();
  m_coreRev = m_overlayRev = m_selectionRev = -1;
  QJsonArray pages;
  if (!m_notebookId.isEmpty()) {
    QString err;
    pages = InkleafCore::instance()->callJson("pages", {{"notebookId", m_notebookId}, {"brief", true}}, &err).toArray();
    if (!err.isEmpty()) emit message(err, true);
    m_ed = std::make_unique<ed::EditorCore>(pages);
    // Holding a stroke still turns it into a shape when the timer fires.
    m_ed->onTimer = [this] { afterCore(); };
    pushToolState();
  }
  applyPages(pages);
  if (!m_notebookId.isEmpty()) applog::note(QStringLiteral("notebook opened: %1 pages (memory in use: %2 MB)").arg(pages.size()).arg(applog::memoryMb()));
  if (width() > 0) fitWidth();
  m_rebuildAll = true;
  afterCore();
  syncSelection();
  syncEditing();
  emit viewChanged();
}

void InkCanvas::applyPages(const QJsonArray& pages) {
  std::vector<Page> next;
  for (const auto& v : pages) {
    const QJsonObject o = v.toObject();
    Page p;
    p.id = o["id"].toString();
    // Keep what's built for pages already shown.
    auto was = std::find_if(m_pages.begin(), m_pages.end(), [&](const Page& q) { return q.id == p.id; });
    if (was != m_pages.end()) p = std::move(*was);
    const bool paperChanged = p.tmpl != o["template"].toString("blank") || p.paper != o["paperColor"].toString("#fffdf7") || p.w != float(o["width"].toDouble(794));
    p.meta = o;
    p.w = float(o["width"].toDouble(794));
    p.h = float(o["height"].toDouble(1123));
    p.tmpl = o["template"].toString("blank");
    p.paper = o["paperColor"].toString("#fffdf7");
    if (paperChanged) p.paperScale = p.detailScale = 0;
    next.push_back(std::move(p));
  }
  for (Page& old : m_pages)
    for (auto& it : old.items) m_graveyard.push_back(it);
  m_pages = std::move(next);
  layoutPages();
  m_rebuildAll = true;
  pagesNowChanged();
  refresh();
  m_thumbFill.start(300);
}

QString InkCanvas::thumbOf(int index) const {
  if (index < 0 || index >= int(m_pages.size())) return {};
  const Page& p = m_pages[size_t(index)];
  // The pages come with each thumbnail only begun (hundreds of pictures would
  // make a long PDF slow to open): the whole one is read when it's shown.
  const QString t = p.meta["thumbnail"].toString();
  if (t.size() > kThumbBrief) return t;
  if (t.isEmpty()) return {};
  if (auto it = m_thumbs.constFind(p.id); it != m_thumbs.constEnd()) return *it;
  QString err;
  const QString whole = InkleafCore::instance()->callJson("pageThumbnail", {{"pageId", p.id}}, &err).toString();
  rememberThumb(p.id, whole);
  return whole;
}

void InkCanvas::pagesNowChanged() {
  // The list QML reads made anew first: a binding on `pages` (the page
  // sidebar's) reads it as the signal goes out, before any slot connected to
  // it runs. (Cleared in a slot, the sidebar got the list as it was, one page
  // short after adding one.)
  m_pagesCached = false;
  emit pagesChanged();
}

QVariantList InkCanvas::pages() const {
  // Kept until the pages change: QML reads it for every page it looks at
  // (`pages[i]`), and building it anew each time is slow with hundreds of pages.
  if (!m_pagesCached) {
    m_pagesCache.clear();
    m_pagesCache.reserve(qsizetype(m_pages.size()));
    for (const Page& p : m_pages) m_pagesCache << p.meta.toVariantMap();
    m_pagesCached = true;
  }
  return m_pagesCache;
}

void InkCanvas::reloadPages(bool elementsToo) {
  if (m_notebookId.isEmpty()) return;
  flush();
  // (A page being read in the background may be of before this: let go.)
  ++m_storeGen;
  m_loadFailed.clear();
  if (elementsToo) {
    // Changed from elsewhere (the assistant, the daftar): the history is of
    // pages as they were, so it goes.
    if (m_ed) m_ed->forgetAll();
    m_ops.clear();
    for (Page& p : m_pages) {
      for (auto& it : p.items) m_graveyard.push_back(it);
      p.items.clear();
      p.byId.clear();
      p.synced = false;
    }
  }
  QString err;
  const QJsonArray pages = InkleafCore::instance()->callJson("pages", {{"notebookId", m_notebookId}, {"brief", true}}, &err).toArray();
  if (!err.isEmpty()) return emit message(err, true);
  if (m_ed) m_ed->setPages(pages);
  applyPages(pages);
  for (int i = 0; i < int(m_pages.size()); ++i) m_pages[i].synced = false;
  m_coreRev = -1;
  afterCore();
}

void InkCanvas::reloadCover() {
  if (m_notebookId.isEmpty() || !m_ed) return;
  flush();
  // Only the cover changed (its title or design, in the store): its history
  // goes, every other page's stays.
  QString err;
  const QJsonArray pages = InkleafCore::instance()->callJson("pages", {{"notebookId", m_notebookId}, {"brief", true}}, &err).toArray();
  if (!err.isEmpty()) return emit message(err, true);
  m_ed->setPages(pages);
  applyPages(pages);
  for (int i = 0; i < int(m_pages.size()); ++i) {
    if (!m_pages[i].tmpl.startsWith("cover")) continue;
    ++m_storeGen;
    m_ed->forgetPage(i);
    Page& p = m_pages[i];
    for (auto& it : p.items) m_graveyard.push_back(it);
    p.items.clear();
    p.byId.clear();
  }
  for (int i = 0; i < int(m_pages.size()); ++i) m_pages[i].synced = false;
  m_coreRev = -1;
  afterCore();
  emit historyChanged();
}

QVariant InkCanvas::daftarQuery(const QString& fn, const QVariantList& args) {
  if (!m_ed) return {};
  return daftar::runInEditor(*m_ed, fn, args);
}

QVariantMap InkCanvas::daftar(const QString& fn, const QVariantList& args) {
  if (!m_ed) return {};
  flush();
  QVariantMap r = daftarQuery(fn, args).toMap();
  if (r.value("reloadAll").toBool() || r.value("reload").toBool()) {
    reloadPages(r.value("reloadAll").toBool());
    const QString id = r.value("pageId").toString();
    for (int i = 0; i < int(m_pages.size()); ++i)
      if (m_pages[i].meta.value("id").toString() == id) r.insert("goTo", i);
  }
  if (r.value("again").toBool()) return daftar(fn, args);
  afterCore();
  if (r.contains("goTo") && !r.value("goTo").isNull()) {
    const int i = r.value("goTo").toInt();
    if (r.contains("y") && i >= 0 && i < int(m_pages.size())) {
      // The line written, a third of the way down the view.
      m_scroll.setY((m_pages[i].top + r.value("y").toDouble()) * m_zoom - height() * 0.35);
      clampScroll();
      emit viewChanged();
      refresh();
    } else {
      goToPage(i);
    }
  }
  if (r.contains("toast")) emit message(r.value("toast").toString(), false);
  if (r.contains("error")) emit message(r.value("error").toString(), true);
  return r;
}

namespace {

/// A JSON string (quoted, escaped).
QByteArray jsonString(const QString& v) { return QJsonDocument(QJsonArray{v}).toJson(QJsonDocument::Compact).mid(1).chopped(1); }

/// One element as the store keeps it, added to `out`: { id, kind, z, data:
/// element }, a stroke's points written short.
void appendStored(QByteArray& out, const ed::El& e) {
  auto num = [&](double v, int decimals) {
    // Short decimals, like the web app's stored points.
    QByteArray t = QByteArray::number(double(float(v)), 'f', decimals);
    if (t.contains('.')) {
      while (t.endsWith('0')) t.chop(1);
      if (t.endsWith('.')) t.chop(1);
    }
    if (t == "-0") t = "0";
    out += t;
  };
  const bool stroke = e.kind == ed::Kind::Stroke;
  const QJsonObject el = e.toJson(false);
  out += "{\"id\":" + QJsonDocument(QJsonArray{el["id"]}).toJson(QJsonDocument::Compact).mid(1).chopped(1);
  out += ",\"kind\":" + QJsonDocument(QJsonArray{el["kind"]}).toJson(QJsonDocument::Compact).mid(1).chopped(1);
  out += ",\"z\":" + QByteArray::number(el["z"].toDouble());
  out += ",\"data\":";
  QByteArray data = QJsonDocument(el).toJson(QJsonDocument::Compact);
  if (stroke) {
    data.chop(1);  // the closing brace: the points go in before it
    out += data;
    out += data.endsWith('{') ? "\"points\":[" : ",\"points\":[";
    for (size_t q = 0; q < e.points.size(); ++q) {
      if (q) out += ',';
      out += '[';
      num(e.points[q][0], 2);
      out += ',';
      num(e.points[q][1], 2);
      out += ',';
      num(e.points[q][2], 3);
      out += ']';
    }
    out += "]}";
  } else {
    out += data;
  }
  out += '}';
}

}  // namespace

void InkCanvas::flush() {
  m_saveTimer.stop();
  if (!m_ed) return;
  const std::vector<int> dirty = m_ed->takeDirty();
  if (dirty.empty()) return;
  static const bool trace = qEnvironmentVariableIsSet("INKLEAF_TRACE");
  QElapsedTimer saveTimer;
  saveTimer.start();
  qint64 wrote = 0;
  int changedEls = 0;
  for (const int i : dirty) {
    if (i < 0 || i >= int(m_pages.size())) continue;
    // Only what changed since the page was read or last saved. (Writing
    // everything each time, a page full of ink and pictures made every pause
    // in writing a wait.)
    const ed::EditorCore::StoreChanges ch = m_ed->changesToStore(i);
    const bool nothing = ch.empty();
    QByteArray out;
    out.reserve(4096);
    out += "{\"pageId\":" + jsonString(m_pages[i].id);
    out += ch.whole ? ",\"elements\":[" : ",\"upsert\":[";
    bool first = true;
    for (const ed::ElPtr& e : ch.upsert) {
      if (!first) out += ',';
      first = false;
      appendStored(out, *e);
    }
    out += ']';
    if (!ch.whole) {
      out += ",\"remove\":[";
      for (qsizetype k = 0; k < ch.remove.size(); ++k) {
        if (k) out += ',';
        out += jsonString(ch.remove[k]);
      }
      out += ']';
    }
    out += '}';
    const QString cmd = ch.whole ? QStringLiteral("saveElements") : QStringLiteral("saveElementsDelta");
    changedEls += int(ch.upsert.size()) + int(ch.remove.size());
    QString err;
    if (!nothing) {
      wrote += out.size();
      InkleafCore::instance()->callRaw(cmd, out, &err);
    }
    if (!err.isEmpty()) {
      if (!m_saveFailing) applog::note(QStringLiteral("couldn't save page %1: %2").arg(i + 1).arg(err));
      // Kept, and tried again in a few seconds (said once, not every try).
      m_ed->markDirty(i);
      if (!m_saveFailing) emit message(QStringLiteral("Couldn't save page %1 (%2). Inkleaf keeps your changes and will keep trying.").arg(i + 1).arg(err), true);
      m_saveFailing = true;
      QTimer::singleShot(5000, this, [this] { if (m_saveFailing) flush(); });
      continue;
    }
    m_ed->markStored(i);
    ++m_pageGen[m_pages[i].id];
    if (m_saveFailing) {
      m_saveFailing = false;
      emit message(QStringLiteral("Saved"), false);
    }
    // A new page picture for the library and the sidebar: made in the
    // background, a moment later (not here, between two words).
    if (!nothing) thumbnailSoon(m_pages[i].id);
  }
  if (trace) qInfo("save %.1f ms (%d elements, %.0f KB)", saveTimer.nsecsElapsed() / 1e6, changedEls, wrote / 1e3);
  if (const double ms = saveTimer.nsecsElapsed() / 1e6; ms > 300)
    applog::note(QStringLiteral("a slow save: %1 ms (%2 elements, %3 KB)").arg(qRound(ms)).arg(changedEls).arg(qRound(wrote / 1e3)));
}

void InkCanvas::askThumbnail(int i) {
  if (i < 0 || i >= int(m_pages.size())) return;
  Page& p = m_pages[size_t(i)];
  if (!p.hasPdf() || m_thumbPending.contains(p.id) || m_thumbMaking.contains(p.id) || m_thumbFailed.contains(p.id)) return;
  const double s = (p.tmpl.startsWith("cover") ? 420.0 : 300.0) / p.w;
  const QString asset = p.meta["backgroundAsset"].toString();
  const int bp = p.meta["backgroundPage"].toInt();
  const QSizeF ps = PdfDocs::instance().pageSize(asset, bp);
  if (ps.isEmpty()) return;
  const QString id = p.id;
  m_thumbPending.insert(id);
  PdfRenderQueue::instance().request(QString("%1/%2/t").arg(quintptr(this)).arg(id), PdfRenderQueue::Thumbnail, asset, bp, s * p.w / ps.width(), {}, this,
                                     [this, id](const QImage& bg, bool tried) {
                                       m_thumbPending.remove(id);
                                       // (Couldn't be drawn: not tried again this time.)
                                       if (bg.isNull() && tried) m_thumbFailed.insert(id);
                                       // Made into a thumbnail later, when nothing's going on.
                                       if (!bg.isNull()) m_thumbReady.insert(id, bg);
                                       if (!m_thumbFill.isActive()) m_thumbFill.start(40);
                                     });
}

namespace {

/// The one thread page thumbnails are drawn on (one, so its drawing caches are kept).
QThreadPool& thumbnailPool() {
  static QThreadPool* pool = [] {
    auto* p = new QThreadPool(qApp);
    p->setMaxThreadCount(1);
    p->setExpiryTimeout(-1);
    // (Not left drawing while the app's statics go.)
    QObject::connect(qApp, &QCoreApplication::aboutToQuit, p, [p] { p->clear(); p->waitForDone(3000); });
    return p;
  }();
  return *pool;
}

/// A page's thumbnail: its elements over its paper (`base`, made `size` big first), as a JPEG data URL.
QString drawThumbnail(QImage base, QSize size, double scale, const ed::Els& els) {
  if (base.size() != size) base = base.scaled(size, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
  Canvas c(size.width(), size.height());
  c.drawImage(base, 0, 0, size.width(), size.height());
  c.scale(scale, scale);
  for (const ed::ElPtr& e : els) draw::drawElement(c, e->toJson());
  QByteArray bytes;
  QBuffer buf(&bytes);
  buf.open(QIODevice::WriteOnly);
  c.image().save(&buf, "JPEG", 85);
  return QString::fromLatin1(kThumbPrefix) + QString::fromLatin1(bytes.toBase64());
}

}  // namespace

void InkCanvas::thumbnailSoon(const QString& pageId) {
  m_thumbStale.insert(pageId);
  if (!m_thumbSoon.isActive()) m_thumbSoon.start();
}

void InkCanvas::makeStaleThumbnails() {
  const QSet<QString> stale = m_thumbStale;
  for (const QString& id : stale) {
    // (One being drawn already: again when it's back, if still out of date.)
    if (m_thumbMaking.contains(id)) continue;
    m_thumbStale.remove(id);
    const int at = pageIndexOf(id);
    if (at >= 0) thumbnailLater(at);
  }
}

void InkCanvas::thumbnailLater(int i, const QImage* pdf) {
  if (i < 0 || i >= int(m_pages.size()) || !m_ed) return;
  Page& p = m_pages[size_t(i)];
  // One being made already: once more when it's back (never two at once of a page).
  if (m_thumbMaking.contains(p.id)) {
    m_thumbStale.insert(p.id);
    return;
  }
  const bool cover = p.tmpl.startsWith("cover");
  const double s = (cover ? 420.0 : 300.0) / p.w;
  const QSize size(int(std::ceil(p.w * s)), int(std::ceil(p.h * s)));
  // Its paper, here (papers are drawn on this thread); the rest on the thumbnails' thread.
  QImage base;
  if (pdf) {
    base = draw::paperImage(p.tmpl, p.paper, p.w, p.h, s, {});
    QPainter painter(&base);
    painter.setRenderHint(QPainter::SmoothPixmapTransform);
    painter.drawImage(QRectF(0, 0, base.width(), base.height()), *pdf);
  } else if (p.hasPdf()) {
    // The page as it's shown (its PDF already drawn), made small there. Not drawn yet: asked for.
    if (p.paperImg.isNull() || p.paperScale <= 0) return askThumbnail(i);
    base = p.paperImg;
  } else {
    base = draw::paperImage(p.tmpl, p.paper, p.w, p.h, s, {});
  }
  const QString id = p.id;
  // (Elements are never changed in place, so they're safe to draw from there:
  // all but the text box being typed in, which goes as a copy.)
  // (A page not read here is read there: reading a full page takes a while.)
  const bool loaded = m_ed->pages[size_t(i)].elements.has_value();
  ed::Els els;
  if (loaded) els = m_ed->load(i);
  if (const ed::ElPtr& typing = m_ed->editing())
    for (ed::ElPtr& e : els)
      if (e == typing) e = std::make_shared<ed::El>(*e);
  m_thumbMaking.insert(id);
  QPointer<InkCanvas> self(this);
  thumbnailPool().start([self, id, base, size, s, els, loaded] {
    bool ok = true;
    const QString url = drawThumbnail(base, size, s, loaded ? els : readPage(id, &ok));
    if (!ok) {
      QMetaObject::invokeMethod(qApp, [self, id] {
        if (self) self->m_thumbMaking.remove(id), self->m_thumbFailed.insert(id);
      }, Qt::QueuedConnection);
      return;
    }
    QMetaObject::invokeMethod(qApp, [self, id, url] {
      if (self) self->thumbnailMade(id, url);
    }, Qt::QueuedConnection);
  });
}

void InkCanvas::thumbnailMade(const QString& id, const QString& url) {
  m_thumbMaking.remove(id);
  const int at = pageIndexOf(id);
  if (at >= 0) {
    QString err;
    InkleafCore::instance()->callJson("setPageThumbnail", {{"pageId", id}, {"thumbnail", url}}, &err);
    if (err.isEmpty()) {
      rememberThumb(id, url);
      m_pages[size_t(at)].meta["thumbnail"] = url.left(kThumbBrief);
      ++m_thumbRev;
      emit thumbsChanged();
    }
  }
  // Changed again while it was drawn: once more, in a moment.
  if (!m_thumbStale.isEmpty() && !m_thumbSoon.isActive()) m_thumbSoon.start();
  // (And on with the pages that have none yet.)
  if (!m_thumbFill.isActive()) m_thumbFill.start(120);
}

bool InkCanvas::makePicturesNow() {
  if (m_thumbStale.isEmpty()) return false;
  const QSet<QString> stale = m_thumbStale;
  m_thumbStale.clear();
  m_thumbSoon.stop();
  bool any = false;
  for (const QString& id : stale) {
    const int at = pageIndexOf(id);
    if (at < 0) continue;
    storeThumbnail(at);
    any = true;
  }
  return any;
}

void InkCanvas::finishPictures() {
  // Leaving (the library shows them next): those still to make, made now.
  if (!makePicturesNow()) return;
  ++m_thumbRev;
  emit thumbsChanged();
  emit InkleafCore::instance()->libraryChanged();
}

void InkCanvas::storeThumbnail(int i, const QImage* pdf) {
  if (i < 0 || i >= int(m_pages.size())) return;
  Page& p = m_pages[i];
  // Covers are drawn sharper: the library shows them full-size. Drawn at the
  // picture's own size (not the screen's paper shrunk, which skipped rows: ruled
  // lines came out uneven and thin lines like the margin vanished).
  const bool cover = p.tmpl.startsWith("cover");
  const double s = (cover ? 420.0 : 300.0) / p.w;
  QImage bg;
  if (pdf) {
    // The PDF page drawn already (on the renderer's thread): over the paper.
    bg = draw::paperImage(p.tmpl, p.paper, p.w, p.h, s, {});
    QPainter painter(&bg);
    painter.setRenderHint(QPainter::SmoothPixmapTransform);
    painter.drawImage(QRectF(0, 0, bg.width(), bg.height()), *pdf);
  } else if (p.hasPdf()) {
    // The page as it's shown (its PDF already drawn), made small; never the
    // PDF drawn again here, on the thread you write on. Not drawn yet: in the
    // background, like a new PDF's.
    if (p.paperImg.isNull() || p.paperScale <= 0) return askThumbnail(i);
    bg = p.paperImg.scaled(QSize(int(std::ceil(p.w * s)), int(std::ceil(p.h * s))), Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
  }
  const auto c = draw::renderPage(p.tmpl, p.paper, p.w, p.h, sceneJson(i), s, bg);
  QByteArray bytes;
  QBuffer buf(&bytes);
  buf.open(QIODevice::WriteOnly);
  c->image().save(&buf, "JPEG", 85);
  const QString url = QString::fromLatin1(kThumbPrefix) + QString::fromLatin1(bytes.toBase64());
  QString err;
  InkleafCore::instance()->callJson("setPageThumbnail", {{"pageId", p.id}, {"thumbnail", url}}, &err);
  if (!err.isEmpty()) return emit message(err, true);
  rememberThumb(p.id, url);
  p.meta["thumbnail"] = url.left(kThumbBrief);
}

void InkCanvas::rememberThumb(const QString& id, const QString& url) const {
  // The most recent ones (a sidebar's worth and more).
  if (!m_thumbs.contains(id)) m_thumbOrder.push_back(id);
  m_thumbs.insert(id, url);
  while (m_thumbOrder.size() > 160) m_thumbs.remove(m_thumbOrder.takeFirst());
}

// --- page operations -------------------------------------------------------------------

void InkCanvas::addPage(int index, const QString& tmpl) {
  flush();
  QString err;
  QJsonObject args{{"notebookId", m_notebookId}, {"index", index < 0 ? QJsonValue() : QJsonValue(index)}, {"template", tmpl.isEmpty() ? QJsonValue() : QJsonValue(tmpl)}};
  const QJsonObject added = InkleafCore::instance()->callJson("addPage", args, &err).toObject();
  if (!err.isEmpty()) return emit message(err, true);
  reloadPages();
  recordPageOp("add", {{"pageId", added["id"]}, {"index", index < 0 ? QJsonValue() : QJsonValue(index)}, {"template", tmpl.isEmpty() ? QJsonValue() : QJsonValue(tmpl)}},
               QString("page %1 added").arg(pageIndexOf(added["id"].toString()) + 1));
  refreshContentsPage();
  goToPage(index < 0 ? int(m_pages.size()) - 1 : index);
}

void InkCanvas::duplicatePage(int index) {
  if (index < 0 || index >= int(m_pages.size())) return;
  flush();
  QString err;
  const QString source = m_pages[index].id;
  const QJsonObject copy = InkleafCore::instance()->callJson("duplicatePage", {{"pageId", source}}, &err).toObject();
  if (!err.isEmpty()) return emit message(err, true);
  reloadPages();
  recordPageOp("duplicate", {{"pageId", copy["id"]}, {"source", source}, {"index", index + 1}}, QString("page %1 duplicated").arg(index + 1));
  refreshContentsPage();
  goToPage(index + 1);
}

void InkCanvas::deletePage(int index) {
  if (index < 0 || index >= int(m_pages.size()) || m_pages.size() <= 1) return;
  flush();
  // A fresh picture of it for Recently deleted (a page never saved had none).
  storeThumbnail(index);
  QString err;
  const QString id = m_pages[index].id;
  InkleafCore::instance()->callJson("deletePage", {{"pageId", id}}, &err);
  if (!err.isEmpty()) return emit message(err, true);
  reloadPages();
  refreshContentsPage();
  recordPageOp("delete", {{"pageId", id}}, QString("page %1 deleted").arg(index + 1));
}

void InkCanvas::movePage(int index, int to) {
  if (index < 0 || index >= int(m_pages.size()) || to < 0 || to >= int(m_pages.size()) || index == to) return;
  flush();
  QString err;
  const QString id = m_pages[index].id;
  InkleafCore::instance()->callJson("movePage", {{"pageId", id}, {"newIndex", to}}, &err);
  if (!err.isEmpty()) return emit message(err, true);
  reloadPages();
  refreshContentsPage();
  recordPageOp("move", {{"pageId", id}, {"from", index}, {"to", to}}, QString("page %1 moved").arg(index + 1));
}

void InkCanvas::togglePageFavourite(int index) {
  if (index < 0 || index >= int(m_pages.size())) return;
  QString err;
  InkleafCore::instance()->callJson("setPageFavourite", {{"pageId", m_pages[index].id}, {"favourite", !m_pages[index].meta["favourite"].toBool()}}, &err);
  if (!err.isEmpty()) return emit message(err, true);
  reloadPages();
}

void InkCanvas::setPaper(int index, const QString& wanted, const QString& color, bool allPages) {
  flush();
  // A mark sheet in a daftar tankiit takes the daftar's columns (the picker shows one).
  QString tmpl = wanted;
  if (const int term = draw::marksTerm(wanted)) {
    QString err;
    const auto meta = daftar::parseDaftar(InkleafCore::instance()->callJson("notebook", {{"id", m_notebookId}}, &err).toObject()["meta"]);
    if (meta && meta->isTankiit()) tmpl = draw::marksTemplate(term, meta->tests, meta->activities, meta->average);
  }
  QJsonArray before, after;
  for (int i = 0; i < int(m_pages.size()); ++i) {
    if (!allPages && i != index) continue;
    const Page& p = m_pages[i];
    before.append(QJsonObject{{"id", p.id}, {"template", p.tmpl}, {"paper", p.paper}});
    after.append(QJsonObject{{"id", p.id}, {"template", tmpl.isEmpty() ? p.tmpl : tmpl}, {"paper", color.isEmpty() ? p.paper : color}});
  }
  recordPageOp("paper", {{"before", before}, {"after", after}}, allPages ? QStringLiteral("paper of every page") : QString("paper of page %1").arg(index + 1));
  for (int i = 0; i < int(m_pages.size()); ++i) {
    if (!allPages && i != index) continue;
    const Page& p = m_pages[i];
    QString err;
    InkleafCore::instance()->callJson("setPageTemplate", {{"pageId", p.id}, {"template", tmpl.isEmpty() ? p.tmpl : tmpl}, {"paperColor", color.isEmpty() ? QJsonValue(p.paper) : QJsonValue(color)}}, &err);
    if (!err.isEmpty()) return emit message(err, true);
  }
  reloadPages();
  // The library picture follows the new paper.
  for (int i = 0; i < int(m_pages.size()); ++i)
    if (allPages || i == index) {
      m_ed->load(i);
      m_ed->markDirty(i);
    }
  flush();
}

// --- the notebook's settings: contents -------------------------------------------------

QVariant InkCanvas::notebookSetting(const QString& key) {
  if (m_notebookId.isEmpty()) return {};
  const QJsonObject nb = InkleafCore::instance()->callJson("notebook", {{"id", m_notebookId}}).toObject();
  const QJsonObject meta = QJsonDocument::fromJson(nb["meta"].toString().toUtf8()).object();
  return meta.value(key).toVariant();
}

void InkCanvas::setNotebookSetting(const QString& key, const QVariant& value) {
  if (m_notebookId.isEmpty()) return;
  const QJsonObject nb = InkleafCore::instance()->callJson("notebook", {{"id", m_notebookId}}).toObject();
  QJsonObject meta = QJsonDocument::fromJson(nb["meta"].toString().toUtf8()).object();
  // (A list or object from QML comes wrapped as a script value.)
  const QVariant plain = value.canConvert<QJSValue>() ? value.value<QJSValue>().toVariant() : value;
  const QJsonValue v = QJsonValue::fromVariant(plain);
  if (v.isNull() || v.isUndefined() || (v.isArray() && v.toArray().isEmpty())) meta.remove(key);
  else meta[key] = v;
  QString err;
  InkleafCore::instance()->callJson("setNotebookMeta", {{"id", m_notebookId}, {"meta", meta.isEmpty() ? QJsonValue() : QJsonValue(QString::fromUtf8(QJsonDocument(meta).toJson(QJsonDocument::Compact)))}}, &err);
  if (!err.isEmpty()) return emit message(err, true);
  emit notebookSettingsChanged();
}

QVariantList InkCanvas::contents() {
  QJsonArray pages;
  for (const Page& p : m_pages) pages.append(p.meta);
  return contentspage::contents(pages, QJsonArray::fromVariantList(notebookSetting("contents").toList()));
}

int InkCanvas::contentsPageIndex() {
  const QString id = notebookSetting("contentsPage").toString();
  return id.isEmpty() ? -1 : pageIndexOf(id);
}

int InkCanvas::insertContentsPage() {
  if (m_notebookId.isEmpty()) return -1;
  int at = contentsPageIndex();
  if (at < 0) {
    finishEdit();
    flush();
    // At the front, after a cover.
    const int index = !m_pages.empty() && m_pages[0].tmpl.startsWith("cover") ? 1 : 0;
    QString err;
    const QJsonObject page = InkleafCore::instance()->callJson("addPage", {{"notebookId", m_notebookId}, {"index", index}, {"template", "blank"}}, &err).toObject();
    if (!err.isEmpty()) return emit message(err, true), -1;
    setNotebookSetting("contentsPage", page["id"].toString());
    reloadPages();
    at = contentsPageIndex();
  }
  refreshContentsPage();
  goToPage(at);
  return at;
}

void InkCanvas::refreshContentsPage() {
  const int at = contentsPageIndex();
  if (at < 0 || !m_ed) return;
  const Page& p = m_pages[at];
  QVariantList entries;
  for (const QVariant& v : contents())
    if (v.toMap().value("page").toInt() != at) entries.append(v);
  QStringList ids;
  for (const Page& q : m_pages) ids << q.id;
  std::vector<ed::El> add = contentspage::pageElements(p.w, p.h, entries, ids);
  // What's on it besides the list (your own writing) stays.
  m_ed->replaceOnPage(at, [](const ed::El& e) { return e.extra.value("contents").toBool(); }, std::move(add));
  afterCore();
  m_saveTimer.start();
}

void InkCanvas::addHeading(int index, const QString& title, int level) {
  if (index < 0 || index >= int(m_pages.size()) || title.trimmed().isEmpty()) return;
  QVariantList list = notebookSetting("contents").toList();
  list.append(QVariantMap{{"id", QUuid::createUuid().toString(QUuid::WithoutBraces)}, {"page", m_pages[index].id}, {"title", title.trimmed().left(200)}, {"level", std::clamp(level, 0, 3)}});
  setNotebookSetting("contents", list);
  refreshContentsPage();
}

void InkCanvas::changeHeading(const QString& id, const QVariantMap& change) {
  QVariantList list = notebookSetting("contents").toList();
  for (QVariant& h : list) {
    QVariantMap m = h.toMap();
    if (m.value("id").toString() != id) continue;
    if (change.contains("title") && !change.value("title").toString().trimmed().isEmpty()) m["title"] = change.value("title").toString().trimmed().left(200);
    if (change.contains("level")) m["level"] = std::clamp(change.value("level").toInt(), 0, 3);
    h = m;
  }
  setNotebookSetting("contents", list);
  refreshContentsPage();
}

void InkCanvas::removeHeading(const QString& id) {
  QVariantList list = notebookSetting("contents").toList();
  list.erase(std::remove_if(list.begin(), list.end(), [&](const QVariant& h) { return h.toMap().value("id").toString() == id; }), list.end());
  setNotebookSetting("contents", list);
  refreshContentsPage();
}

QString InkCanvas::savePageAsTemplate(int index, const QString& name) {
  if (index < 0 || index >= int(m_pages.size())) return "No page to keep";
  // The page as a one-page PDF (vectors: it stays sharp at any size).
  QTemporaryDir dir;
  if (!dir.isValid()) return "Couldn't keep the page";
  const QString file = dir.filePath("template.pdf");
  const QString err = exportPdf(file, {index}, name);
  if (!err.isEmpty()) return err;
  QFile f(file);
  if (!f.open(QIODevice::ReadOnly)) return "Couldn't keep the page";
  const QByteArray bytes = f.readAll();
  const Page& p = m_pages[index];
  const QString preview = exportPage(index, std::min(1.0, 360.0 / std::max(p.w, p.h)), false).value("dataUrl").toString();
  QString e;
  InkleafCore::instance()->callJson("savePageTemplate", {{"name", name}, {"preview", preview}, {"width", p.w}, {"height", p.h}, {"notebookId", m_notebookId}}, &e, bytes);
  return e;
}

void InkCanvas::usePageTemplate(int index, const QString& templateId) {
  if (index < 0 || index >= int(m_pages.size())) return;
  finishEdit();
  flush();
  QString err;
  InkleafCore::instance()->callJson("usePageTemplate", {{"pageId", m_pages[index].id}, {"templateId", templateId}}, &err);
  if (!err.isEmpty()) return emit message(err, true);
  reloadPages();
  // The library picture follows the new paper.
  m_ed->load(index);
  m_ed->markDirty(index);
  flush();
}

void InkCanvas::addTemplatePage(int index, const QString& templateId) {
  addPage(index);
  const int at = index < 0 ? int(m_pages.size()) - 1 : std::min(index, int(m_pages.size()) - 1);
  usePageTemplate(at, templateId);
  goToPage(at);
}

QJsonArray InkCanvas::sceneJson(int index) {
  QJsonArray out;
  if (!m_ed) return out;
  for (const ed::ElPtr& e : m_ed->load(index)) out.append(e->toJson());
  return out;
}

QString InkCanvas::pagePreview(int index, qreal scale) {
  if (index < 0 || index >= int(m_pages.size())) return {};
  const Page& p = m_pages[index];
  return draw::renderPage(p.tmpl, p.paper, p.w, p.h, sceneJson(index), scale)->toDataURL("image/png");
}

QString InkCanvas::exportSelection(const QString& path, const QString& format, bool transparent) {
  const QString file = QUrl(path).isLocalFile() ? QUrl(path).toLocalFile() : path;
  if (!m_ed) return "Nothing selected";
  const auto box = m_ed->selectionBounds();
  const int pi = activePage();
  if (!box || pi < 0 || pi >= int(m_pages.size())) return "Nothing selected";
  const Page& p = m_pages[size_t(pi)];
  // What's selected, in drawing order.
  ed::Els picked = m_ed->selectedNow();
  std::sort(picked.begin(), picked.end(), [](const ed::ElPtr& a, const ed::ElPtr& b) { return a->z < b->z; });
  QJsonArray els;
  for (const ed::ElPtr& e : picked) els.append(e->toJson());
  // A little room round it; with paper, never past the page's edges.
  const double pad = 12;
  QRectF r(box->x - pad, box->y - pad, box->w + 2 * pad, box->h + 2 * pad);
  if (!transparent) r = r.intersected(QRectF(0, 0, p.w, p.h));
  if (r.width() < 1 || r.height() < 1) return "Nothing to export";
  // The page's PDF, when it has one behind it (only with paper).
  auto background = [&](double scale) {
    QImage bg;
    const QString asset = p.meta["backgroundAsset"].toString();
    if (!transparent && !asset.isEmpty() && !p.meta["backgroundPage"].isNull()) {
      const int bp = p.meta["backgroundPage"].toInt();
      const QImage img = PdfDocs::instance().render(asset, bp, scale * p.w / std::max(1.0, PdfDocs::instance().pageSize(asset, bp).width()));
      if (!img.isNull()) bg = img.convertToFormat(QImage::Format_ARGB32_Premultiplied);
    }
    return bg;
  };
  auto paint = [&](Canvas& c) {
    if (transparent)
      for (const QJsonValue& e : els) draw::drawElement(c, e.toObject());
    else
      draw::paintPage(c, p.tmpl, p.paper, p.w, p.h, els, background(3));
  };
  if (format == "pdf") {
    QPdfWriter writer(file);
    writer.setResolution(96);
    writer.setCreator("Inkleaf");
    writer.setPageLayout(QPageLayout(QPageSize(QSizeF(r.width() * 0.75, r.height() * 0.75), QPageSize::Point, QString(), QPageSize::ExactMatch), QPageLayout::Portrait, QMarginsF(0, 0, 0, 0)));
    QPainter painter;
    if (!painter.begin(&writer)) return "Couldn't write " + file;
    painter.setClipRect(QRectF(0, 0, r.width(), r.height()));
    {
      Canvas canvas(&painter, int(std::ceil(r.width())), int(std::ceil(r.height())));
      canvas.translate(-r.x(), -r.y());
      paint(canvas);
    }
    painter.end();
    return {};
  }
  // A picture, three times the page's size (sharp on any screen); see-through where nothing is.
  const double s = 3;
  Canvas canvas(int(std::ceil(r.width() * s)), int(std::ceil(r.height() * s)));
  canvas.setTransform(s, 0, 0, s, -r.x() * s, -r.y() * s);
  paint(canvas);
  if (!canvas.image().save(file, "PNG")) return "Couldn't write " + file;
  return {};
}

QString InkCanvas::exportPdf(const QString& path, const QVariantList& indexes, const QString& title) {
  const QString file = QUrl(path).isLocalFile() ? QUrl(path).toLocalFile() : path;
  if (indexes.isEmpty()) return "Nothing to export";
  finishEdit();
  flush();
  // Pages are drawn by the same code as the screen, as vectors: lines and
  // ink stay sharp, text stays text (Qt embeds and shapes the fonts).
  QPdfWriter writer(file);
  writer.setResolution(96);  // 1 device unit = 1 page unit (CSS px)
  writer.setCreator("Inkleaf");
  writer.setTitle(title);
  const auto sizeOf = [&](int i) {
    const Page& p = m_pages[i];
    return QPageSize(QSizeF(p.w * 0.75, p.h * 0.75), QPageSize::Point, QString(), QPageSize::ExactMatch);
  };
  int first = -1;
  for (const QVariant& v : indexes)
    if (v.toInt() >= 0 && v.toInt() < int(m_pages.size())) {
      first = v.toInt();
      break;
    }
  if (first < 0) return "Nothing to export";
  writer.setPageLayout(QPageLayout(sizeOf(first), QPageLayout::Portrait, QMarginsF(0, 0, 0, 0)));
  QPainter painter;
  if (!painter.begin(&writer)) return "Couldn't write " + file;
  bool started = false;
  for (const QVariant& v : indexes) {
    const int i = v.toInt();
    if (i < 0 || i >= int(m_pages.size())) continue;
    const Page& p = m_pages[i];
    if (started) {
      writer.setPageLayout(QPageLayout(sizeOf(i), QPageLayout::Portrait, QMarginsF(0, 0, 0, 0)));
      writer.newPage();
    }
    started = true;
    QImage bg;
    const QString asset = p.meta["backgroundAsset"].toString();
    if (!asset.isEmpty() && !p.meta["backgroundPage"].isNull()) {
      const int bp = p.meta["backgroundPage"].toInt();
      const QImage img = PdfDocs::instance().render(asset, bp, 3 * p.w / std::max(1.0, PdfDocs::instance().pageSize(asset, bp).width()));
      if (!img.isNull()) bg = img.convertToFormat(QImage::Format_ARGB32_Premultiplied);
    }
    {
      Canvas canvas(&painter, int(std::ceil(p.w)), int(std::ceil(p.h)));
      draw::paintPage(canvas, p.tmpl, p.paper, p.w, p.h, sceneJson(i), bg);
    }  // the canvas restores the painter for the next page
  }
  painter.end();
  // The contents (a PDF's own chapters, a daftar's classes, your headings) as
  // the file's chapters, for the pages in it.
  QHash<int, int> at;
  for (int k = 0; k < indexes.size(); ++k)
    if (!at.contains(indexes[k].toInt())) at.insert(indexes[k].toInt(), k);
  std::vector<pdfoutline::Entry> chapters;
  for (const QVariant& v : contents()) {
    const QVariantMap e = v.toMap();
    const auto it = at.constFind(e.value("page").toInt());
    if (it != at.constEnd()) chapters.push_back({e.value("title").toString(), e.value("level").toInt(), *it});
  }
  if (!chapters.empty() && !pdfoutline::add(file, chapters)) qWarning("Couldn't add the contents to %s", qPrintable(file));
  return {};
}

QVariantMap InkCanvas::exportPage(int index, qreal scale, bool jpeg) {
  if (index < 0 || index >= int(m_pages.size())) return {};
  const Page& p = m_pages[index];
  // An imported PDF page as the background.
  QImage bg;
  const QString asset = p.meta["backgroundAsset"].toString();
  if (!asset.isEmpty() && !p.meta["backgroundPage"].isNull()) {
    const QImage img = PdfDocs::instance().render(asset, p.meta["backgroundPage"].toInt(), scale * p.w / std::max(1.0, PdfDocs::instance().pageSize(asset, p.meta["backgroundPage"].toInt()).width()));
    if (!img.isNull()) bg = img.convertToFormat(QImage::Format_ARGB32_Premultiplied);
  }
  const auto c = draw::renderPage(p.tmpl, p.paper, p.w, p.h, sceneJson(index), scale, bg);
  return {{"dataUrl", c->toDataURL(jpeg ? "image/jpeg" : "image/png", 0.9)}, {"widthPx", c->width()}, {"heightPx", c->height()}, {"pageWidth", p.w}, {"pageHeight", p.h}};
}

// --- tool state -------------------------------------------------------------------------

void InkCanvas::setTool(const QString& t) {
  if (t == m_tool) return;
  m_tool = t;
  if (m_ed) {
    m_ed->finishTextEdit();
    if (t != "lasso") m_ed->clearSelection();
  }
  pushToolState();
  updateCursor();
  emit toolChanged();
  syncEditing();
  afterCore();
}

void InkCanvas::setPenStyle(const QString& s) {
  if (s == m_penStyleName) return;
  m_penStyleName = s;
  pushToolState();
  emit toolStateChanged();
}
void InkCanvas::setBrushStyle(const QString& s) {
  if (s == m_brushStyleName) return;
  m_brushStyleName = s;
  pushToolState();
  emit toolStateChanged();
}
void InkCanvas::setPenDash(const QString& s) {
  if (s == m_penDash) return;
  m_penDash = s;
  pushToolState();
  emit toolStateChanged();
}
void InkCanvas::setPenGap(double g) {
  g = std::clamp(g, 0.5, 4.0);
  if (g == m_penGap) return;
  m_penGap = g;
  pushToolState();
  emit toolStateChanged();
}
void InkCanvas::setColors(const QVariantMap& c) {
  if (c == m_colors) return;
  m_colors = c;
  emit laserChanged();
  pushToolState();
  emit toolStateChanged();
}
void InkCanvas::setWidths(const QVariantMap& w) {
  if (w == m_widths) return;
  m_widths = w;
  pushToolState();
  emit toolStateChanged();
  refresh();
}
void InkCanvas::setShapeKind(const QString& k) {
  if (k == m_shapeKind) return;
  m_shapeKind = k;
  pushToolState();
  emit toolStateChanged();
}
void InkCanvas::setShapeFill(bool f) {
  if (f == m_shapeFill) return;
  m_shapeFill = f;
  pushToolState();
  emit toolStateChanged();
}
void InkCanvas::setEraserMode(const QString& m) {
  if (m == m_eraserMode) return;
  m_eraserMode = m;
  pushToolState();
  emit toolStateChanged();
}
void InkCanvas::setTextFont(const QString& f) {
  if (f == m_textFont) return;
  m_textFont = f;
  pushToolState();
  emit toolStateChanged();
}
void InkCanvas::setSmoothing(qreal s) {
  if (qFuzzyCompare(s + 1, m_smoothing + 1)) return;
  m_smoothing = s;
  pushToolState();
  emit toolStateChanged();
}
void InkCanvas::setPenOnly(bool on) {
  if (on == m_penOnly) return;
  m_penOnly = on;
  emit penOnlyChanged();
}
void InkCanvas::setPenCursor(const QString& c) {
  if (c == m_penCursor) return;
  m_penCursor = c;
  updateCursor();
  emit settingsChanged();
}
void InkCanvas::showInstrument(const QString& kind) {
  if (!m_ed) return;
  const bool shown = m_instrument.value("visible").toBool();
  if (kind.isEmpty() || (shown && m_instrument.value("kind").toString() == kind)) {
    m_ed->hideInstrument();
  } else {
    // In the middle of the view, on the page in view.
    const int pi = currentPage();
    m_ed->activate(pi);
    QPointF c = toPageOf(pi, QPointF(width() / 2, height() / 2));
    if (pi < int(m_pages.size())) c = QPointF(std::clamp<qreal>(c.x(), 0, m_pages[pi].w), std::clamp<qreal>(c.y(), 0, m_pages[pi].h));
    if (shown) m_ed->hideInstrument();
    m_ed->showInstrument(kind, c.x(), c.y());
  }
  afterCore();
}

void InkCanvas::placeInstrument(qreal cx, qreal cy, qreal angle) {
  if (m_ed) m_ed->placeInstrument(cx, cy, angle);
  afterCore();
}

void InkCanvas::setInstrumentArm(int arm, qreal degrees) {
  if (m_ed) m_ed->setArm(arm, degrees);
  afterCore();
}

bool InkCanvas::instrumentContains(qreal x, qreal y) { return m_ed && m_ed->instrumentContains(x, y); }

QPointF InkCanvas::itemToPage(QPointF p) const { return toPageOf(activePage(), p); }

float InkCanvas::curved(qreal pressure) const {
  const qreal gamma = m_pressureCurve == "light" ? 0.6 : m_pressureCurve == "firm" ? 1.6 : 1.0;
  return float(std::pow(std::clamp<qreal>(pressure, 0, 1), gamma));
}

// --- the laser (drawn by LaserTrail) ---------------------------------------------------

qreal InkCanvas::laserColorAlpha() const {
  if (m_laserUp < 0) return 1;
  const double t = nowMs() - m_laserUp - kLaserHold;
  return t <= 0 ? 1 : std::max(0.0, 1 - t / kLaserFade);
}

qreal InkCanvas::laserCoreAlpha() const {
  if (m_laserUp < 0) return 1;
  const double t = nowMs() - m_laserUp - kLaserHold;
  return t <= 0 ? 1 : std::max(0.0, 1 - t / kLaserCoreFade);
}

QColor InkCanvas::laserColor() const { return Canvas::parseColor(m_colors.value("laser", "#ff1f1f").toString()); }

void InkCanvas::updateCursor() {
  if (m_tool == "eraser") return setCursor(Qt::BlankCursor);
  if (m_tool == "hand") return setCursor(Qt::OpenHandCursor);
  if (m_tool == "lasso") return setCursor(Qt::ArrowCursor);
  if (m_tool == "text" || m_tool == "sticky") return setCursor(Qt::IBeamCursor);
  if (m_tool == "laser") return setCursor(Qt::BlankCursor);  // the dot is drawn (LaserTrail)
  if (m_penCursor == "none") return setCursor(Qt::BlankCursor);
  if (m_penCursor == "dot") {
    static const QCursor dot = [] {
      QPixmap pm(12, 12);
      pm.fill(Qt::transparent);
      QPainter p(&pm);
      p.setRenderHint(QPainter::Antialiasing);
      p.setPen(QPen(QColor(255, 255, 255, 230), 1.5));
      p.setBrush(QColor(20, 20, 20));
      p.drawEllipse(QPointF(6, 6), 3, 3);
      return QCursor(pm, 6, 6);
    }();
    return setCursor(dot);
  }
  setCursor(Qt::CrossCursor);
}

// --- editing commands --------------------------------------------------------------------

bool InkCanvas::canUndo() const { return m_ed && m_ed->canUndo(); }
bool InkCanvas::canRedo() const { return m_ed && m_ed->canRedo(); }

QString InkCanvas::lastPageChange() const {
  const int t = m_ed ? m_ed->lastOutside() : -1;
  return m_ops.contains(t) ? m_ops.value(t).label : QString();
}

void InkCanvas::undo() {
  if (!m_ed) return;
  m_ed->clearFade();
  int token = m_ed->undo();
  // (A page change that no longer makes sense is passed over.)
  while (token >= 0 && !m_ops.contains(token) && m_ed->canUndo()) token = m_ed->undo();
  if (token >= 0) {
    if (m_ops.contains(token)) {
      PageOp& op = m_ops[token];
      if (applyPageOp(op, true)) emit message("Undone: " + op.label, false);
      else m_ed->restoreOutside(token, true);
    }
    emit historyChanged();
    return;
  }
  syncEditing();
  afterCore();
  const auto ch = m_ed->lastChange;
  showChange(ch.page, ch.box.x, ch.box.y, ch.box.w, ch.box.h);
}
void InkCanvas::redo() {
  if (!m_ed) return;
  int token = m_ed->redo();
  while (token >= 0 && !m_ops.contains(token) && m_ed->canRedo()) token = m_ed->redo();
  if (token >= 0) {
    if (m_ops.contains(token)) {
      PageOp& op = m_ops[token];
      if (applyPageOp(op, false)) emit message("Redone: " + op.label, false);
      else m_ed->restoreOutside(token, false);
    }
    emit historyChanged();
    return;
  }
  syncEditing();
  afterCore();
  const auto ch = m_ed->lastChange;
  showChange(ch.page, ch.box.x, ch.box.y, ch.box.w, ch.box.h);
}

void InkCanvas::showChange(int page, double x, double y, double w, double h) {
  if (page < 0 || page >= int(m_pages.size())) return;
  // Nothing to point at (an empty change): the page itself.
  if (w <= 0 && h <= 0) x = 0, y = 0, w = m_pages[page].w, h = m_pages[page].h;
  const QRectF r = pageRectToItem(page, QRectF(x, y, w, h));
  const QRectF view(0, 0, width(), height());
  // Already in sight (most of it, or what fits): stay put.
  const QRectF seen = r.intersected(view);
  if (!seen.isEmpty() && seen.height() >= std::min(r.height(), view.height() * 0.5) * 0.6 && seen.width() >= std::min(r.width(), view.width() * 0.5) * 0.6) return;
  m_scrollGlide.stop();
  m_scroll.setY(m_scroll.y() + r.center().y() - view.height() / 2);
  if (m_maxPageW * m_zoom + 2 * kPad > width()) m_scroll.setX(m_scroll.x() + r.center().x() - view.width() / 2);
  clampScroll();
  emit viewChanged();
  refresh();
}

void InkCanvas::recordPageOp(const QString& kind, const QJsonObject& data, const QString& label) {
  if (!m_ed) return;
  const int token = ++m_nextOp;
  m_ops.insert(token, {kind, data, label});
  m_ed->recordOutside(token);
  // (Those that fell off the end of the history.)
  if (m_ops.size() > 400) {
    QSet<int> live = m_ed->outsideTokens();
    for (auto it = m_ops.begin(); it != m_ops.end();) it = live.contains(it.key()) ? std::next(it) : m_ops.erase(it);
  }
  emit historyChanged();
}

void InkCanvas::dropPageOps(const std::function<bool(const PageOp&)>& drop) {
  for (auto it = m_ops.begin(); it != m_ops.end();) it = drop(it.value()) ? m_ops.erase(it) : std::next(it);
  emit historyChanged();
}

bool InkCanvas::applyPageOp(const PageOp& op, bool back) {
  finishEdit();
  flush();
  QString err;
  auto call = [&](const QString& cmd, const QJsonObject& args) {
    if (!err.isEmpty()) return QJsonValue();
    return InkleafCore::instance()->callJson(cmd, args, &err);
  };
  const QJsonObject& d = op.data;
  int goTo = -1;
  if (op.kind == "add" || op.kind == "duplicate") {
    if (back) {
      // Taking back a new page: one with anything on it goes to Recently
      // deleted (never lost); a blank one simply goes.
      const int at = pageIndexOf(d["pageId"].toString());
      // (Not blank either: anything written on it in the history to redo.)
      bool blank = at >= 0 && m_pages[size_t(at)].meta["backgroundAsset"].toString().isEmpty();
      if (blank && m_ed) blank = m_ed->load(at).empty() && !m_ed->hasStepsFor(d["pageId"].toString());
      if (blank) {
        call("purgePage", {{"pageId", d["pageId"]}});
        const_cast<PageOp&>(op).data.remove("trashed");
      } else {
        if (at >= 0) storeThumbnail(at);
        call("deletePage", {{"pageId", d["pageId"]}});
        const_cast<PageOp&>(op).data["trashed"] = true;
      }
    } else if (d["trashed"].toBool()) {
      // Again: the same page, back from Recently deleted.
      call("restorePage", {{"pageId", d["pageId"]}});
      if (err.isEmpty()) const_cast<PageOp&>(op).data.remove("trashed");
    } else {
      // Again: a new page (a new id) in the same place, as it was made.
      const QJsonObject p = op.kind == "add" ? call("addPage", {{"notebookId", m_notebookId}, {"index", d["index"]}, {"template", d["template"]}}).toObject()
                                             : call("duplicatePage", {{"pageId", d["source"]}}).toObject();
      const_cast<PageOp&>(op).data["pageId"] = p["id"];
    }
  } else if (op.kind == "delete") {
    if (back) call("restorePage", {{"pageId", d["pageId"]}});
    else call("deletePage", {{"pageId", d["pageId"]}});
  } else if (op.kind == "move") {
    call("movePage", {{"pageId", d["pageId"]}, {"newIndex", back ? d["from"] : d["to"]}});
  } else if (op.kind == "paper") {
    for (const QJsonValue& v : d[back ? "before" : "after"].toArray()) {
      const QJsonObject p = v.toObject();
      call("setPageTemplate", {{"pageId", p["id"]}, {"template", p["template"]}, {"paperColor", p["paper"]}});
    }
  }
  if (!err.isEmpty()) {
    emit message(err, true);
    return false;
  }
  reloadPages();
  refreshContentsPage();
  // Show where it happened.
  const QString pid = d["pageId"].toString();
  if (!pid.isEmpty()) goTo = pageIndexOf(pid);
  if (goTo < 0 && op.kind == "paper" && !d["before"].toArray().isEmpty()) goTo = pageIndexOf(d["before"].toArray()[0].toObject()["id"].toString());
  if (goTo < 0 && (op.kind == "add" || op.kind == "duplicate")) goTo = std::min(d["index"].toInt(currentPage()), int(m_pages.size()) - 1);
  if (goTo >= 0) goToPage(goTo);
  if (op.kind == "paper")
    for (int i = 0; i < int(m_pages.size()); ++i) {
      m_ed->load(i);
      m_ed->markDirty(i);
    }
  flush();
  return true;
}

using findtext::foldForFind;
using findtext::findFolded;
using findtext::snippetAround;

QVariantList InkCanvas::find(const QString& query) {
  QVariantList out;
  const QString q = foldForFind(query.trimmed());
  if (!m_ed || q.size() < 1) return out;
  finishEdit();
  QHash<QString, int> pageOf;
  for (int i = 0; i < int(m_pages.size()); ++i) pageOf.insert(m_pages[i].id, i);
  QHash<QString, QString> ink;
  QString err;
  for (const QJsonValue& v : InkleafCore::instance()->callJson("inkTexts", {{"notebookId", m_notebookId}}, &err).toArray()) ink.insert(v.toObject()["pageId"].toString(), v.toObject()["text"].toString());
  for (int i = 0; i < int(m_pages.size()) && out.size() < 500; ++i) {
    const Page& p = m_pages[i];
    auto add = [&](const QString& kind, const QRectF& r, const QString& text, int at) {
      QVariantMap m = snippetAround(text, at, int(query.trimmed().size()));
      m["page"] = i;
      m["kind"] = kind;
      if (!r.isNull()) {
        m["x"] = r.x();
        m["y"] = r.y();
        m["w"] = r.width();
        m["h"] = r.height();
      }
      out.append(m);
    };
    // Typed text, notes and tables: each match, on its element.
    for (const ed::ElPtr& e : m_ed->load(i)) {
      QString text;
      if (e->kind == ed::Kind::Text || e->kind == ed::Kind::Sticky) text = e->text;
      else if (e->kind == ed::Kind::Table) {
        const ed::TableData t = ed::tableData(*e);
        QStringList cells;
        for (const QStringList& row : t.cells) cells << row.join("  ·  ");
        text = cells.join("\n");
      } else continue;
      if (text.isEmpty()) continue;
      const ed::Rect b = ed::bounds(*e);
      for (int at = findFolded(text, q); at >= 0; at = findFolded(text, q, at + 1)) add("text", QRectF(b.x, b.y, b.w, b.h), text, at);
    }
    // The PDF behind it: each match where it is on the page.
    const QString asset = p.meta["backgroundAsset"].toString();
    if (!asset.isEmpty() && !p.meta["backgroundPage"].isNull()) {
      const int bp = p.meta["backgroundPage"].toInt();
      const QSizeF ps = PdfDocs::instance().pageSize(asset, bp);
      const double sx = ps.width() > 0 ? p.w / ps.width() : 1, sy = ps.height() > 0 ? p.h / ps.height() : 1;
      const QString text = PdfDocs::instance().text(asset, bp);
      int at = -1;
      for (const auto& m : PdfDocs::instance().find(asset, bp, query.trimmed())) {
        QRectF r;
        for (const QRectF& x : m) r = r.united(QRectF(x.x() * sx, x.y() * sy, x.width() * sx, x.height() * sy));
        at = findFolded(text, q, at + 1);
        add("pdf", r, text, std::max(0, at));
      }
    }
    // Handwriting the AI has read: the page (no place on it).
    const QString hw = ink.value(p.id);
    if (!hw.isEmpty())
      for (int at = findFolded(hw, q); at >= 0; at = findFolded(hw, q, at + 1)) add("handwriting", QRectF(), hw, at);
  }
  return out;
}

QVariantMap InkCanvas::laserOnPage(int page) const {
  QVariantMap out;
  if (page < 0 || page >= int(m_pages.size())) return out;
  const bool on = m_laserDot.x() >= 0 && pageAt(m_laserDot) == page;
  if (on) {
    const QPointF p = toPageOf(page, m_laserDot);
    out["dot"] = QVariantMap{{"x", p.x()}, {"y", p.y()}};
  }
  QVariantList runs;
  for (const auto& run : m_laser) {
    QVariantList pts;
    for (const QPointF& q : run) {
      const QPointF p = toPageOf(page, q);
      pts << p.x() << p.y();
    }
    if (pts.size() >= 4) runs << QVariant(pts);
  }
  out["runs"] = runs;
  out["alpha"] = laserColorAlpha();
  out["color"] = laserColor().name();
  return out;
}

QVariantList InkCanvas::trashedPages() {
  if (m_notebookId.isEmpty()) return {};
  QString err;
  return InkleafCore::instance()->callJson("trashedPages", {{"notebookId", m_notebookId}}, &err).toArray().toVariantList();
}

void InkCanvas::restorePage(const QString& pageId) {
  finishEdit();
  flush();
  QString err;
  InkleafCore::instance()->callJson("restorePage", {{"pageId", pageId}}, &err);
  if (!err.isEmpty()) return emit message(err, true);
  // (Taking back its delete no longer makes sense: it's back.)
  dropPageOps([&](const PageOp& o) { return (o.kind == "delete" || o.data["trashed"].toBool()) && o.data["pageId"].toString() == pageId; });
  reloadPages();
  refreshContentsPage();
  const int at = pageIndexOf(pageId);
  if (at >= 0) goToPage(at);
  emit historyChanged();
}

void InkCanvas::forgetTrashedPage(const QString& pageId) {
  QString err;
  InkleafCore::instance()->callJson("emptyPageTrash", {{"notebookId", m_notebookId}, {"pageId", pageId}}, &err);
  if (!err.isEmpty()) return emit message(err, true);
  dropPageOps([&](const PageOp& o) { return o.data["pageId"].toString() == pageId; });
  pagesNowChanged();
  emit historyChanged();
}

void InkCanvas::emptyPageTrash() {
  QString err;
  InkleafCore::instance()->callJson("emptyPageTrash", {{"notebookId", m_notebookId}}, &err);
  if (!err.isEmpty()) return emit message(err, true);
  // (What's gone for good can't come back: deleted pages, and new ones taken back into the bin.)
  dropPageOps([](const PageOp& o) { return o.kind == "delete" || o.data["trashed"].toBool(); });
  pagesNowChanged();
  emit historyChanged();
}
void InkCanvas::deleteSelection() {
  if (m_ed) m_ed->deleteSelection();
  afterCore();
}
void InkCanvas::duplicateSelection() {
  if (m_ed) m_ed->duplicateSelection();
  afterCore();
}
// --- copy and paste ----------------------------------------------------------------------
//
// What's copied is kept in the app (every page view shares it) and also put
// on the system clipboard: as Inkleaf's own things (another Inkleaf window,
// or after a restart, pastes them as they were) and as a picture (any other
// app pastes that). A paste takes the newest of the two: a picture or text
// copied in another app since, or else what was copied here.
namespace {
constexpr char kPieceMime[] = "application/x-inkleaf-piece";
/// The system clipboard has something from another app, newer than what was copied here.
bool g_systemNewer = false;
void watchClipboard() {
  static const bool once = [] {
    QObject::connect(QGuiApplication::clipboard(), &QClipboard::dataChanged, [] {
      const QMimeData* md = QGuiApplication::clipboard()->mimeData();
      g_systemNewer = !md || !md->hasFormat(kPieceMime);
    });
    return true;
  }();
  (void)once;
}
/// A picture of a piece for other apps: its things on white (a see-through
/// picture comes out black behind black ink in some), twice the page's size.
QImage piecePicture(const QJsonObject& piece) {
  const double w = piece["width"].toDouble(), h = piece["height"].toDouble();
  if (w <= 0 || h <= 0) return {};
  const double pad = 12;
  const double scale = std::min(2.0, 3000.0 / std::max(w, h));
  QImage ink = draw::elementsImage(piece["elements"].toArray(), scale, QRectF(-pad, -pad, w + 2 * pad, h + 2 * pad));
  if (ink.isNull()) return {};
  QImage out(ink.size(), QImage::Format_RGB32);
  out.fill(Qt::white);
  QPainter painter(&out);
  painter.drawImage(0, 0, ink);
  painter.end();
  return out;
}
/// What Inkleaf puts on the clipboard: its things, and a picture of them
/// drawn only if another app asks for it (a whole page's worth takes a while).
class PieceMime : public QMimeData {
public:
  explicit PieceMime(QJsonObject piece) : m_piece(std::move(piece)) { setData(kPieceMime, QJsonDocument(m_piece).toJson(QJsonDocument::Compact)); }
  QStringList formats() const override { return {QString::fromLatin1(kPieceMime), QStringLiteral("application/x-qt-image"), QStringLiteral("image/png")}; }
  bool hasFormat(const QString& mime) const override { return formats().contains(mime); }

protected:
  QVariant retrieveData(const QString& mime, QMetaType type) const override {
    if (mime == QLatin1String(kPieceMime)) return QMimeData::retrieveData(mime, type);
    if (m_picture.isNull()) m_picture = piecePicture(m_piece);
    if (mime == QLatin1String("image/png")) {
      QByteArray bytes;
      QBuffer buf(&bytes);
      buf.open(QIODevice::WriteOnly);
      m_picture.save(&buf, "PNG");
      return bytes;
    }
    return m_picture;
  }

private:
  QJsonObject m_piece;
  mutable QImage m_picture;
};
/// The first picture file among copied files (copied in a file manager, or a picture another app shared).
QString copiedPictureFile(const QMimeData* md) {
  if (!md || !md->hasUrls()) return {};
  for (const QUrl& u : md->urls()) {
    // (On Android, a picture another app copied comes as a content:// link, which Qt opens as a file.)
    const QString path = u.isLocalFile() ? u.toLocalFile() : u.scheme() == QLatin1String("content") ? u.toString() : QString();
    if (!path.isEmpty() && !QImageReader::imageFormat(path).isEmpty()) return path;
  }
  return {};
}
}  // namespace

int InkCanvas::copySelection() {
  if (!m_ed) return 0;
  watchClipboard();
  const int n = m_ed->copySelection();
  if (!n) return 0;
  QJsonObject piece = ed::EditorCore::clipboardPiece();
  const int pi = activePage();
  if (pi >= 0 && pi < int(m_pages.size())) piece["page"] = m_pages[size_t(pi)].id;
  QGuiApplication::clipboard()->setMimeData(new PieceMime(piece));
  g_systemNewer = false;
  // (A new copy: its first paste goes next to it again.)
  m_lastPaste = {};
  return n;
}

int InkCanvas::cutSelection() {
  const int n = copySelection();
  if (n && m_ed) m_ed->deleteSelection();
  afterCore();
  return n;
}

int InkCanvas::paste() { return pasteInto(currentPage(), nullptr); }

int InkCanvas::pasteAt(qreal x, qreal y) {
  int pi = pageAt(QPointF(x, y));
  if (pi < 0) pi = pageNear(QPointF(x, y), 160);
  if (pi < 0) return 0;
  const QPointF at = toPageOf(pi, QPointF(x, y));
  return pasteInto(pi, &at);
}

QVariantMap InkCanvas::pasteInfo() const {
  watchClipboard();
  const QMimeData* md = QGuiApplication::clipboard()->mimeData();
  if (md && md->hasFormat(kPieceMime)) {
    const int n = int(QJsonDocument::fromJson(md->data(kPieceMime)).object()["elements"].toArray().size());
    if (n) return {{"kind", "ink"}, {"count", n}};
  }
  const QJsonObject piece = ed::EditorCore::clipboardPiece();
  if (md && (g_systemNewer || piece.isEmpty())) {
    if (md->hasImage() || !copiedPictureFile(md).isEmpty()) return {{"kind", "picture"}, {"count", 1}};
    if (md->hasText() && !md->text().trimmed().isEmpty()) return {{"kind", "text"}, {"count", 1}};
  }
  if (!piece.isEmpty()) return {{"kind", "ink"}, {"count", piece["elements"].toArray().size()}};
  return {};
}

int InkCanvas::pasteInto(int pi, const QPointF* at) {
  if (!m_ed || m_readOnly || pi < 0 || pi >= int(m_pages.size())) return 0;
  watchClipboard();
  finishEdit();
  const Page& pg = m_pages[size_t(pi)];
  const double pw = pg.w, ph = pg.h;
  const QMimeData* md = QGuiApplication::clipboard()->mimeData();
  // Where things go when no place was given: the middle of the view (on this page).
  const QPointF viewMid = toPageOf(pi, QPointF(width() / 2, height() / 2));
  const QPointF mid = at ? *at : QPointF(std::clamp(viewMid.x(), 0.0, pw), std::clamp(viewMid.y(), 0.0, ph));

  QJsonObject piece;
  if (md && md->hasFormat(kPieceMime)) piece = QJsonDocument::fromJson(md->data(kPieceMime)).object();
  if (piece.isEmpty() && md && (g_systemNewer || ed::EditorCore::clipboardPiece().isEmpty())) {
    // Copied in another app: a picture, a picture file, or text.
    QImage img;
    QByteArray bytes;
    QString mime = "image/png";
    if (const QString file = copiedPictureFile(md); !file.isEmpty()) {
      QFile f(file);
      if (f.open(QIODevice::ReadOnly) && f.size() <= 15 * 1024 * 1024) bytes = f.readAll();
      if (!img.loadFromData(bytes)) bytes.clear();
      const QByteArray fmt = QImageReader::imageFormat(file);
      if (fmt == "jpeg" || fmt == "jpg") mime = "image/jpeg";
      else if (fmt == "gif") mime = "image/gif";
      else if (fmt == "webp") mime = "image/webp";
    } else if (md->hasImage()) {
      img = qvariant_cast<QImage>(md->imageData());
      if (!img.isNull()) {
        QBuffer buf(&bytes);
        buf.open(QIODevice::WriteOnly);
        img.save(&buf, "PNG");
      }
    }
    if (!img.isNull() && !bytes.isEmpty()) {
      const QByteArray stored = draw::storablePicture(bytes, img, mime);
      const QString src = "data:" + mime + ";base64," + QString::fromLatin1(stored.toBase64());
      m_ed->activate(pi);
      setTool("lasso");
      m_ed->insertImage(src, img.width(), img.height(), mid.x(), mid.y());
      afterCore();
      return 1;
    }
    if (md->hasText() && !md->text().trimmed().isEmpty()) {
      const QString text = md->text().trimmed();
      const double w = std::min(pw * 0.6, std::max(240.0, pw - mid.x() - 24));
      m_ed->activate(pi);
      setTool("lasso");
      m_ed->insertText(text, at ? mid.x() : mid.x() - w / 2, mid.y(), w);
      afterCore();
      return 1;
    }
  }
  if (piece.isEmpty()) piece = ed::EditorCore::clipboardPiece();
  const QJsonArray els = piece["elements"].toArray();
  if (els.isEmpty()) {
    emit message("Nothing to paste: select something and copy it first", false);
    return 0;
  }
  const double w = piece["width"].toDouble(), h = piece["height"].toDouble();
  QPointF to;
  if (at) {
    to = *at - QPointF(w / 2, h / 2);
  } else {
    // Next to where it was, when that's in view; else the middle of the view.
    const QRectF view(toPageOf(pi, QPointF(0, 0)), toPageOf(pi, QPointF(width(), height())));
    const QPointF beside(piece["x"].toDouble() + 24, piece["y"].toDouble() + 24);
    const bool samePage = piece["page"].toString() == pg.id || (piece["page"].isUndefined() && pi == activePage());
    to = samePage && view.contains(QRectF(beside, QSizeF(w, h)).center()) ? beside : mid - QPointF(w / 2, h / 2);
    // Pasted again: a step on from the last one (not on top of it).
    if (m_lastPaste.page == pi && std::abs(m_lastPaste.box.width() - w) < 0.5 && std::abs(m_lastPaste.box.height() - h) < 0.5 &&
        QLineF(m_lastPaste.box.topLeft(), to).length() < 24 * 4)
      to = m_lastPaste.box.topLeft() + QPointF(24, 24);
  }
  // On the paper.
  to.setX(std::clamp(to.x(), 0.0, std::max(0.0, pw - w)));
  to.setY(std::clamp(to.y(), 0.0, std::max(0.0, ph - h)));
  m_ed->activate(pi);
  setTool("lasso");
  m_ed->insertPiece(els, to.x(), to.y());
  m_lastPaste = {pi, QRectF(to, QSizeF(w, h))};
  afterCore();
  return int(els.size());
}
void InkCanvas::selectAll() {
  setTool("lasso");
  if (m_ed) m_ed->selectAll();
  afterCore();
}
void InkCanvas::clearSelection() {
  if (m_ed) m_ed->clearSelection();
  afterCore();
}
void InkCanvas::recolorSelection(const QString& color) {
  if (m_ed) m_ed->recolorSelection(color);
  afterCore();
}
void InkCanvas::styleSelection(const QVariantMap& change) {
  if (m_ed) m_ed->styleSelectedText(change);
  afterCore();
}
void InkCanvas::changeShape(const QString& change, qreal value) {
  if (m_ed) m_ed->updateSelectedShape(change, value);
  afterCore();
}

QVariantList InkCanvas::selectedInkStrokes() { return m_ed ? m_ed->selectedInkStrokes() : QVariantList(); }

QString InkCanvas::selectionImage(int maxSide) {
  if (!m_ed) return {};
  const auto box = m_ed->selectionBounds();
  const int index = activePage();
  if (!box || index < 0 || index >= int(m_pages.size())) return {};
  const Page& p = m_pages[index];
  const double pad = 16;
  const QRectF region = QRectF(box->x - pad, box->y - pad, box->w + 2 * pad, box->h + 2 * pad).intersected(QRectF(0, 0, p.w, p.h));
  if (region.isEmpty()) return {};
  const double scale = std::clamp(double(maxSide) / std::max(region.width(), region.height()), 0.5, 4.0);
  // The whole page at that scale (its paper and PDF too), then the selection's part.
  QImage bg;
  const QString asset = p.meta["backgroundAsset"].toString();
  if (!asset.isEmpty() && !p.meta["backgroundPage"].isNull()) {
    const QImage img = PdfDocs::instance().render(asset, p.meta["backgroundPage"].toInt(), scale * p.w / std::max(1.0, PdfDocs::instance().pageSize(asset, p.meta["backgroundPage"].toInt()).width()));
    if (!img.isNull()) bg = img.convertToFormat(QImage::Format_ARGB32_Premultiplied);
  }
  const auto c = draw::renderPage(p.tmpl, p.paper, p.w, p.h, sceneJson(index), scale, bg);
  const QImage part = c->image().copy(QRect(int(region.x() * scale), int(region.y() * scale), int(region.width() * scale), int(region.height() * scale)));
  QByteArray bytes;
  QBuffer buf(&bytes);
  buf.open(QIODevice::WriteOnly);
  part.save(&buf, "PNG");
  return "data:image/png;base64," + QString::fromLatin1(bytes.toBase64());
}

void InkCanvas::insertGraph(const QVariantMap& spec) {
  if (!m_ed) return;
  finishEdit();
  const auto box = m_ed->selectionBounds();
  const int pi = box ? activePage() : currentPage();
  if (pi < 0 || pi >= int(m_pages.size())) return;
  m_ed->activate(pi);
  const double pw = m_pages[pi].w;
  const double w = std::min(360.0, pw * 0.6), h = w * 0.8;
  double x, y;
  if (box && box->x + box->w + 16 + w <= pw) {
    x = box->x + box->w + 16;
    y = box->y;
  } else if (box) {
    x = box->x;
    y = box->y + box->h + 16;
  } else {
    const QPointF c = toPageOf(pi, QPointF(width() / 2, height() / 2));
    x = c.x() - w / 2;
    y = c.y() - h / 2;
  }
  setTool("lasso");
  m_ed->insertGraph(spec, x, y, w, h);
  afterCore();
}

bool InkCanvas::updateGraph(const QVariantMap& spec) {
  if (!m_ed || !m_ed->updateSelectedGraph(spec)) return false;
  afterCore();
  return true;
}

// --- the zoom box -----------------------------------------------------------------------

void InkCanvas::zoomBoxPress(int page, qreal x, qreal y, qreal pressure, bool stylus, qreal mag) {
  if (page < 0 || page >= int(m_pages.size())) return;
  m_inputMag = std::max(1.0, double(mag));
  press(pageRectToItem(page, QRectF(x, y, 0, 0)).topLeft(), float(pressure), stylus, QString(), false, {});
  m_g.external = true;
  emit liveInkChanged();
}

void InkCanvas::zoomBoxDrag(qreal x, qreal y, qreal pressure, bool stylus) {
  if (m_g.page < 0 || m_g.page >= int(m_pages.size())) return;
  drag(pageRectToItem(m_g.page, QRectF(x, y, 0, 0)).topLeft(), float(pressure), stylus, {});
  emit liveInkChanged();
}

double InkCanvas::inputMs() const { return m_inputTime >= 0 ? m_inputTime : nowMs(); }

void InkCanvas::remotePress(int page, qreal x, qreal y, double tMs, qreal mag) {
  if (page < 0 || page >= int(m_pages.size())) return;
  // A phone's finger or stylus: no pressure (the line's weight follows its
  // speed, as with the mouse), and the times it was written at, not the
  // times its moves arrive (they come a few at a time over Wi-Fi).
  m_noPressure = true;
  m_remoteT0 = nowMs() - tMs;
  m_inputTime = nowMs();
  m_inputMag = std::max(1.0, double(mag));
  press(pageRectToItem(page, QRectF(x, y, 0, 0)).topLeft(), 0.5f, true, QString(), false, {});
  m_g.external = true;
  m_inputTime = -1;
  emit liveInkChanged();
}

void InkCanvas::remoteDrag(qreal x, qreal y, double tMs) {
  if (m_g.page < 0 || m_g.page >= int(m_pages.size())) return;
  // Never behind the clock (a late batch), never ahead of it.
  m_inputTime = std::min(nowMs(), m_remoteT0 + tMs);
  drag(pageRectToItem(m_g.page, QRectF(x, y, 0, 0)).topLeft(), 0.5f, true, {});
  m_inputTime = -1;
  emit liveInkChanged();
}

void InkCanvas::remoteRelease() {
  release();
  m_noPressure = false;
  m_inputMag = 1;
  emit liveInkChanged();
}

void InkCanvas::zoomBoxRelease() {
  release();
  m_inputMag = 1;
  emit liveInkChanged();
}

void InkCanvas::ensureVisible(int page, const QRectF& rect) {
  if (page < 0 || page >= int(m_pages.size())) return;
  const QRectF r = pageRectToItem(page, rect);
  const QRectF view(0, 0, width(), height());
  if (view.adjusted(16, 16, -16, -16).contains(r)) return;
  m_scrollGlide.stop();
  // Its middle a third of the way down (the zoom box covers the bottom).
  if (r.top() < 16 || r.bottom() > height() - 16) m_scroll.ry() += r.center().y() - height() * 0.3;
  if (r.left() < 16 || r.right() > width() - 16) m_scroll.rx() += r.center().x() - width() / 2;
  clampScroll();
  emit viewChanged();
  refresh();
}

QSizeF InkCanvas::pageSize(int page) const {
  if (page < 0 || page >= int(m_pages.size())) return {};
  return {m_pages[page].w, m_pages[page].h};
}

QJsonArray InkCanvas::sceneWithGesture(int page) {
  QJsonArray out;
  if (!m_ed) return out;
  const bool here = page == m_ed->active;
  const auto lt = here ? m_ed->liveTransform() : std::nullopt;
  for (const ed::ElPtr& e : m_ed->load(page)) {
    if (here && m_ed->isHidden(page, e->id)) continue;
    if (lt && std::find(lt->ids.begin(), lt->ids.end(), e->id) != lt->ids.end()) {
      const ed::Affine& m = lt->m;
      out.append(ed::transformElement(*e, m, std::hypot(m.a, m.b), std::hypot(m.c, m.d), std::atan2(m.b, m.a) * 180 / M_PI).toJson());
      continue;
    }
    out.append(e->toJson());
  }
  if (here)
    for (const ed::ElPtr& e : m_ed->gestureShows()) out.append(e->toJson());
  return out;
}

QImage InkCanvas::regionImage(int page, const QRectF& region, double scale, bool withGesture) {
  if (page < 0 || page >= int(m_pages.size()) || region.isEmpty()) return {};
  const Page& p = m_pages[page];
  QImage img = paperWithBackground(p, scale, region).convertToFormat(QImage::Format_ARGB32_Premultiplied);
  // Only what's in (or near) the region: the zoom box shows a line or two of a
  // page, and making every stroke of the page ready to draw took far longer
  // than drawing those few.
  QJsonArray scene;
  if (withGesture) {
    scene = sceneWithGesture(page);
  } else if (m_ed) {
    const QRectF reach = region.adjusted(-40, -40, 40, 40);
    for (const ed::ElPtr& e : m_ed->load(page)) {
      const ed::Rect& b = ed::EditorCore::boxOf(*e);
      const double pad = e->kind == ed::Kind::Text ? std::max(12.0, e->fontSize.value_or(20)) : std::max(6.0, e->width);
      // (Turned things reach past their box: kept whenever they're turned.)
      if (e->rot() == 0 && !QRectF(b.x - pad, b.y - pad, b.w + 2 * pad, b.h + 2 * pad).intersects(reach)) continue;
      scene.append(e->toJson());
    }
  }
  const QImage ink = draw::elementsImage(scene, scale, region);
  if (!img.isNull() && !ink.isNull()) {
    QPainter painter(&img);
    painter.drawImage(QRectF(0, 0, img.width(), img.height()), ink);
  }
  return img;
}

bool InkCanvas::livePicture() const {
  if (m_g.kind != Gesture::Draw || m_g.pts.empty() || m_liveHidden) return false;
  const bool hl = m_g.pen == ink::Pen::Highlighter;
  return m_g.dashed || !ink::meshDrawn(ink::penName(m_g.pen), hl);
}

QJsonObject InkCanvas::liveStroke(int page) const {
  if (m_g.kind != Gesture::Draw || m_g.page != page || m_g.pts.size() < 1 || m_liveHidden) return {};
  QJsonArray pts;
  for (const ink::Point& q : m_g.pts) pts.append(QJsonArray{q.x, q.y, q.p});
  const bool hl = m_g.pen == ink::Pen::Highlighter;
  QJsonObject el{{"id", "live"}, {"z", 0}, {"kind", "stroke"}, {"tool", hl ? "highlighter" : "pen"}, {"color", m_g.color.name(QColor::HexRgb)},
                 {"width", m_g.width}, {"points", pts}};
  if (!hl) el["style"] = m_tool == "shape" ? QStringLiteral("ballpoint") : styleNow();
  if (!hl && m_tool != "shape") el["smooth"] = m_smoothing;
  if (m_g.dashed) {
    el["dash"] = m_g.dashed == 2 ? "dot" : "dash";
    el["gap"] = m_penGap;
  }
  if (m_g.color.alphaF() < 1) el["opacity"] = m_g.color.alphaF();
  return el;
}

quint64 InkCanvas::pageVersion(int page) const {
  return page >= 0 && page < int(m_pages.size()) ? m_pages[page].version + m_pages[page].changes : 0;
}

// --- spelling -------------------------------------------------------------------------

QVariantList InkCanvas::inkWords(int page, bool selectionOnly) {
  QVariantList out;
  if (!m_ed || page < 0 || page >= int(m_pages.size())) return out;
  int n = 1;
  for (const auto& w : m_ed->inkWords(page, selectionOnly))
    out.append(QVariantMap{{"n", n++}, {"x", w.box.x}, {"y", w.box.y}, {"w", w.box.w}, {"h", w.box.h}, {"ids", w.ids}});
  return out;
}

QString InkCanvas::numberedWordsImage(int page, const QVariantList& words) {
  if (page < 0 || page >= int(m_pages.size()) || words.isEmpty()) return {};
  QRectF all;
  for (const QVariant& v : words) {
    const QVariantMap w = v.toMap();
    all = all.united(QRectF(w["x"].toDouble(), w["y"].toDouble(), w["w"].toDouble(), w["h"].toDouble()));
  }
  const Page& p = m_pages[page];
  all = all.adjusted(-28, -28, 16, 16).intersected(QRectF(0, 0, p.w, p.h));
  const double scale = std::clamp(1800.0 / std::max(all.width(), all.height()), 0.6, 3.0);
  // The writing on white (no paper: its lines would only get in the way).
  QImage img(int(std::ceil(all.width() * scale)), int(std::ceil(all.height() * scale)), QImage::Format_ARGB32_Premultiplied);
  img.fill(Qt::white);
  QPainter painter(&img);
  painter.drawImage(QRectF(0, 0, img.width(), img.height()), draw::elementsImage(sceneJson(page), scale, all));
  painter.setRenderHint(QPainter::Antialiasing);
  QFont f;
  f.setPixelSize(int(std::clamp(14 * scale / 1.5, 12.0, 26.0)));
  f.setBold(true);
  painter.setFont(f);
  for (const QVariant& v : words) {
    const QVariantMap w = v.toMap();
    const QPointF at((w["x"].toDouble() - all.x()) * scale, (w["y"].toDouble() - all.y()) * scale);
    const QString label = QString::number(w["n"].toInt());
    const QRectF r(at.x() - f.pixelSize() * 0.9, at.y() - f.pixelSize() * 1.15, f.pixelSize() * (0.75 + 0.6 * label.size()), f.pixelSize() * 1.25);
    painter.setPen(Qt::NoPen);
    painter.setBrush(QColor(220, 38, 38));
    painter.drawRoundedRect(r, 4, 4);
    painter.setPen(Qt::white);
    painter.drawText(r, Qt::AlignCenter, label);
  }
  painter.end();
  QByteArray bytes;
  QBuffer buf(&bytes);
  buf.open(QIODevice::WriteOnly);
  img.save(&buf, "JPEG", 85);
  return "data:image/jpeg;base64," + QString::fromLatin1(bytes.toBase64());
}

QVariantMap InkCanvas::strokesBox(int page, const QStringList& ids) {
  if (!m_ed || page < 0 || page >= int(m_pages.size()) || ids.isEmpty()) return {};
  QSet<QString> want(ids.begin(), ids.end());
  std::optional<ed::Rect> box;
  int found = 0;
  for (const ed::ElPtr& el : m_ed->load(page))
    if (want.contains(el->id)) {
      const ed::Rect b = ed::bounds(*el);
      box = box ? *ed::unionRects({*box, b}) : b;
      ++found;
    }
  if (found != int(want.size()) || !box) return {};
  return {{"x", box->x}, {"y", box->y}, {"w", box->w}, {"h", box->h}};
}

void InkCanvas::selectElements(int page, const QStringList& ids) {
  if (!m_ed || page < 0 || page >= int(m_pages.size())) return;
  setTool("lasso");
  m_ed->selectIds(page, ids);
  afterCore();
}

void InkCanvas::linkSelection(const QVariantMap& link) {
  if (!m_ed) return;
  m_ed->linkSelection(QJsonObject::fromVariantMap(link));
  afterCore();
}

QVariantList InkCanvas::visibleLinks() {
  QVariantList out;
  if (!m_ed) return out;
  const QRectF view(0, 0, width(), height());
  for (int i = 0; i < int(m_pages.size()); ++i) {
    const Page& p = m_pages[i];
    if (!pageRectToItem(i, QRectF(0, 0, p.w, p.h)).intersects(view)) continue;
    for (const auto& [r, link] : m_ed->linksOn(i)) {
      const QRectF ir = pageRectToItem(i, QRectF(r.x, r.y, r.w, r.h));
      if (!ir.intersects(view.adjusted(-40, -40, 40, 40))) continue;
      out.append(QVariantMap{{"page", i}, {"x", ir.x()}, {"y", ir.y()}, {"w", ir.width()}, {"h", ir.height()}, {"link", link.toVariantMap()}});
    }
  }
  return out;
}

int InkCanvas::pageIndexOf(const QString& pageId) const {
  for (int i = 0; i < int(m_pages.size()); ++i)
    if (m_pages[i].id == pageId) return i;
  return -1;
}

QString InkCanvas::selectedPictureUrl() {
  const QString src = m_ed ? m_ed->selectedImageSrc() : QString();
  if (src.isEmpty()) return {};
  const QString key = QString::number(qHash(src), 16);
  pictureSources().insert(key, src);
  return "image://ink/picture/" + key;
}

bool InkCanvas::framePicture(const QString& style, const QString& color, qreal width) {
  if (!m_ed || !m_ed->frameSelectedImage(style, color, width)) return false;
  afterCore();
  return true;
}

QVariantMap InkCanvas::framePreviews(const QString& color, qreal width) {
  QVariantMap out;
  const QVariantMap im = selection().value("image").toMap();
  const QString src = m_ed ? m_ed->selectedImageSrc() : QString();
  if (im.isEmpty() || src.isEmpty()) return out;
  const QString key = QString::number(qHash(src), 16);
  pictureSources().insert(key, src);
  // The picture as it shows now (its crop and cut), without its frame.
  const draw::FrameInsets in = draw::frameInsets(im.value("frame").toString(), im.value("w").toDouble(), im.value("h").toDouble());
  const double pw = im.value("w").toDouble() - in.left - in.right, ph = im.value("h").toDouble() - in.top - in.bottom;
  QStringList crop;
  for (const QVariant& v : im.value("crop").toList()) crop << QString::number(v.toDouble(), 'g', 4);
  // Lines as thick, next to the picture, as they are on the page (the tile's picture is 100 across).
  const double tileWidth = width * 100 / std::max(1.0, std::max(pw, ph));
  const QString rest = QString("%1/%2/%3/%4/%5/%6").arg(QString(color).remove('#'), QString::number(tileWidth, 'g', 3), key, im.value("mask").toString(), crop.join(','), QString::number(pw / std::max(1.0, ph), 'g', 4));
  for (const QString& st : QStringList{""} + draw::frameStyles()) out[st.isEmpty() ? "none" : st] = "image://ink/frame/" + (st.isEmpty() ? "none" : st) + "/" + rest;
  return out;
}

bool InkCanvas::cropPicture(const QVariantMap& box, const QVariantList& crop, const QString& mask) {
  if (!m_ed || !m_ed->cropSelectedImage(box.value("x").toDouble(), box.value("y").toDouble(), box.value("w").toDouble(), box.value("h").toDouble(), crop, mask)) return false;
  afterCore();
  return true;
}

void InkCanvas::insertTable(int rows, int cols) {
  if (!m_ed) return;
  finishEdit();
  const int pi = currentPage();
  if (pi < 0 || pi >= int(m_pages.size())) return;
  m_ed->activate(pi);
  const double pw = m_pages[pi].w;
  const double w = std::min(pw * 0.8, std::max(240.0, cols * 120.0));
  const QPointF c = toPageOf(pi, QPointF(width() / 2, height() / 2));
  setTool("lasso");
  m_ed->insertTable(rows, cols, c.x() - w / 2, c.y() - rows * 20, w);
  afterCore();
}

bool InkCanvas::tableFromSelection() {
  if (!m_ed) return false;
  finishEdit();
  if (!m_ed->tableFromSelection()) return false;
  afterCore();
  return true;
}

QVariantMap InkCanvas::tableCell(const QString& id, int row, int col) {
  if (!m_ed) return {};
  QVariantMap cell = m_ed->tableCell(id, row, col);
  if (cell.isEmpty()) return cell;
  cell["rect"] = pageRectToItem(cell.value("page").toInt(), QRectF(cell.value("x").toDouble(), cell.value("y").toDouble(), cell.value("w").toDouble(), cell.value("h").toDouble()));
  cell["zoom"] = m_zoom;
  return cell;
}

bool InkCanvas::setTableCell(const QString& id, int row, int col, const QString& text) {
  if (!m_ed || !m_ed->setTableCell(id, row, col, text)) return false;
  afterCore();
  return true;
}

bool InkCanvas::changeTable(const QString& id, const QString& op, int index) {
  if (!m_ed || !m_ed->changeTableById(id, op, index)) return false;
  afterCore();
  return true;
}

QVariantMap InkCanvas::tableEdges(const QString& id) {
  if (!m_ed) return {};
  const QVariantMap first = m_ed->tableCell(id, 0, 0);
  if (first.isEmpty()) return {};
  const int rows = first.value("rows").toInt(), cols = first.value("cols").toInt(), pi = first.value("page").toInt();
  QVariantList xs, ys, colShares, rowShares;
  double x = 0, y = 0, w = 0, h = 0;
  for (int c = 0; c < cols; ++c) {
    const QVariantMap cell = m_ed->tableCell(id, 0, c);
    if (c == 0) x = cell.value("x").toDouble();
    w += cell.value("w").toDouble();
  }
  for (int r = 0; r < rows; ++r) {
    const QVariantMap cell = m_ed->tableCell(id, r, 0);
    if (r == 0) y = cell.value("y").toDouble();
    h += cell.value("h").toDouble();
  }
  double acc = x;
  xs << pageRectToItem(pi, QRectF(acc, y, 0, 0)).x();
  for (int c = 0; c < cols; ++c) {
    const double cw = m_ed->tableCell(id, 0, c).value("w").toDouble();
    acc += cw;
    colShares << cw / std::max(1e-6, w);
    xs << pageRectToItem(pi, QRectF(acc, y, 0, 0)).x();
  }
  acc = y;
  ys << pageRectToItem(pi, QRectF(x, acc, 0, 0)).y();
  for (int r = 0; r < rows; ++r) {
    const double rh = m_ed->tableCell(id, r, 0).value("h").toDouble();
    acc += rh;
    rowShares << rh / std::max(1e-6, h);
    ys << pageRectToItem(pi, QRectF(x, acc, 0, 0)).y();
  }
  return {{"xs", xs}, {"ys", ys}, {"cols", colShares}, {"rows", rowShares}};
}

bool InkCanvas::setTableSizes(const QString& id, const QVariantList& cols, const QVariantList& rows) {
  if (!m_ed || !m_ed->setTableSizes(id, cols, rows)) return false;
  afterCore();
  return true;
}

QVariantMap InkCanvas::selectionPiece(int maxSide) {
  if (!m_ed) return {};
  finishEdit();
  const QJsonObject piece = m_ed->selectionAsPiece();
  if (piece.isEmpty()) return {};
  const double w = piece["width"].toDouble(), h = piece["height"].toDouble();
  const QJsonArray els = piece["elements"].toArray();
  const double scale = std::min(2.0, double(maxSide) / std::max(1.0, std::max(w, h)));
  const QImage img = draw::elementsImage(els, scale, QRectF(-4, -4, w + 8, h + 8));
  QByteArray bytes;
  QBuffer buf(&bytes);
  buf.open(QIODevice::WriteOnly);
  img.save(&buf, "PNG");
  return {{"elements", QString::fromUtf8(QJsonDocument(els).toJson(QJsonDocument::Compact))}, {"width", w}, {"height", h},
          {"preview", "data:image/png;base64," + QString::fromLatin1(bytes.toBase64())}};
}

void InkCanvas::insertPiece(const QString& elements, double width, double height) {
  if (!m_ed) return;
  finishEdit();
  const QJsonArray els = QJsonDocument::fromJson(elements.toUtf8()).array();
  const int pi = currentPage();
  if (els.isEmpty() || pi < 0 || pi >= int(m_pages.size())) return;
  m_ed->activate(pi);
  const QPointF c = toPageOf(pi, QPointF(this->width() / 2, this->height() / 2));
  const double x = std::clamp(c.x() - width / 2, 0.0, std::max(0.0, double(m_pages[pi].w) - width));
  const double y = std::clamp(c.y() - height / 2, 0.0, std::max(0.0, double(m_pages[pi].h) - height));
  setTool("lasso");
  m_ed->insertPiece(els, x, y);
  afterCore();
}

bool InkCanvas::writeBeside(const QString& text, const QString& font) {
  if (!m_ed) return false;
  finishEdit();
  setTool("lasso");
  const bool done = m_ed->writeBeside(text, font);
  afterCore();
  return done;
}

void InkCanvas::insertText(const QString& text) {
  if (!m_ed || text.trimmed().isEmpty()) return;
  finishEdit();
  const auto box = m_ed->selectionBounds();
  const int pi = box ? activePage() : currentPage();
  if (pi < 0 || pi >= int(m_pages.size())) return;
  m_ed->activate(pi);
  const double pw = m_pages[pi].w, ph = m_pages[pi].h;
  double x, y, w;
  if (box) {
    x = box->x;
    y = std::min(box->y + box->h + 16, ph - 40);
    w = std::max(box->w, pw * 0.5);
  } else {
    const QPointF c = toPageOf(pi, QPointF(width() / 2, height() / 2));
    w = pw * 0.7;
    x = std::max(20.0, c.x() - w / 2);
    y = std::max(20.0, c.y() - 60);
  }
  setTool("lasso");
  m_ed->insertText(text.trimmed(), x, y, std::min(w, pw - x - 20));
  afterCore();
}

void InkCanvas::hapticTick() {
#ifdef Q_OS_ANDROID
  // The window's own view, with Android's "clock tick" (the lightest there is).
  QNativeInterface::QAndroidApplication::runOnAndroidMainThread([] {
    QJniObject activity = QNativeInterface::QAndroidApplication::context();
    if (!activity.isValid()) return;
    QJniObject window = activity.callObjectMethod("getWindow", "()Landroid/view/Window;");
    if (!window.isValid()) return;
    QJniObject view = window.callObjectMethod("getDecorView", "()Landroid/view/View;");
    if (view.isValid()) view.callMethod<jboolean>("performHapticFeedback", "(I)Z", jint(4));
  });
#endif
}

QString InkCanvas::colorAt(qreal x, qreal y) {
  const int pi = pageAt(QPointF(x, y));
  if (pi < 0 || pi >= int(m_pages.size())) return {};
  const QPointF p = toPageOf(pi, QPointF(x, y));
  // A small patch around the tap (a few screen pixels): the colour that stands out
  // most from the paper, so a near miss on a thin line still gets its ink.
  const double r = std::max(1.5, 4 / m_zoom);
  const QImage img = regionImage(pi, QRectF(p.x() - r, p.y() - r, 2 * r, 2 * r), 2);
  if (img.isNull()) return {};
  const QColor paper(m_pages[pi].paper);
  QColor best = paper;
  int bestD = 40;  // less than this from the paper: it's the paper
  for (int y = 0; y < img.height(); ++y)
    for (int x = 0; x < img.width(); ++x) {
      const QColor c = img.pixelColor(x, y);
      if (c.alpha() < 10) continue;
      const int d = std::abs(c.red() - paper.red()) + std::abs(c.green() - paper.green()) + std::abs(c.blue() - paper.blue());
      if (d > bestD) bestD = d, best = c;
    }
  return best.name(QColor::HexRgb);
}

QVariantMap InkCanvas::tidySelection() {
  if (!m_ed) return {};
  const QVariantMap r = m_ed->tidySelection();
  afterCore();
  return r;
}

void InkCanvas::nudge(qreal dx, qreal dy) {
  if (!m_ed) return;
  m_ed->nudge(dx, dy);
  afterCore();
}

QString InkCanvas::selectionText() { return m_ed ? m_ed->selectedText() : QString(); }

bool InkCanvas::applyFontToInk(const QString& text, const QString& font, bool keepInk) {
  const bool done = m_ed && m_ed->inkToText(text, font, keepInk);
  syncSelection();
  afterCore();
  if (done) emit message("Handwriting replaced with text. Use the font menu above it to try other fonts, or Ctrl+Z to undo", false);
  return done;
}

void InkCanvas::insertImage(const QString& fileUrl) {
  const QString path = QUrl(fileUrl).isLocalFile() ? QUrl(fileUrl).toLocalFile() : fileUrl;
  QFile f(path);
  if (!f.open(QIODevice::ReadOnly)) return emit message("Couldn't open that picture", true);
  const QByteArray bytes = f.readAll();
  if (bytes.size() > 15 * 1024 * 1024) return emit message("Images larger than 15 MB are not supported", true);
  QImage img;
  if (!img.loadFromData(bytes)) return emit message("That file isn't a picture Inkleaf can read", true);
  QString mime = "image/png";
  const QByteArray fmt = QImageReader::imageFormat(path);
  if (fmt == "jpeg" || fmt == "jpg") mime = "image/jpeg";
  else if (fmt == "gif") mime = "image/gif";
  else if (fmt == "webp") mime = "image/webp";
  const QByteArray stored = draw::storablePicture(bytes, img, mime);
  const QString src = "data:" + mime + ";base64," + QString::fromLatin1(stored.toBase64());
  const int pi = currentPage();
  if (!m_ed) return;
  m_ed->activate(pi);
  const QPointF c = toPageOf(pi, QPointF(width() / 2, height() / 2));
  setTool("lasso");
  m_ed->insertImage(src, img.width(), img.height(), c.x(), c.y());
  afterCore();
}

void InkCanvas::updateEdit(const QString& text) {
  if (m_ed) m_ed->updateEdit(text);
  m_editing["text"] = text;
}

QVariantMap InkCanvas::continueList(const QString& text, int caret) { return ed::continueListFor(text, caret); }

void InkCanvas::editFormat(const QVariantMap& change) {
  if (m_ed) m_ed->applyFormat(change);
  if (change.contains("font")) m_textFont = change["font"].toString();
  syncEditing();
  emit toolStateChanged();
}

void InkCanvas::finishEdit() {
  if (m_ed) m_ed->finishTextEdit();
  syncEditing();
  afterCore();
}

// --- layout and view ---------------------------------------------------------------------

void InkCanvas::layoutPages() {
  float top = 0;
  m_maxPageW = 1;
  for (Page& p : m_pages) {
    p.top = top;
    top += p.h + kPageGap;
    m_maxPageW = std::max(m_maxPageW, p.w);
  }
  m_contentH = m_pages.empty() ? 0 : top - kPageGap;
}

void InkCanvas::geometryChange(const QRectF& n, const QRectF& o) {
  QQuickItem::geometryChange(n, o);
  if (m_ed) m_ed->viewWidth = n.width();
  if (m_fitPending && n.width() > 0 && !m_pages.empty()) fitWidth();
  clampScroll();
  emit viewChanged();
  refresh();
}

void InkCanvas::clampScroll() {
  const qreal maxX = std::max<qreal>(0, m_maxPageW * m_zoom + 2 * kPad - width());
  const qreal maxY = std::max<qreal>(0, m_contentH * m_zoom + kPadTop + kPadBottom - height());
  m_scroll.setX(std::clamp<qreal>(m_scroll.x(), 0, maxX));
  m_scroll.setY(std::clamp<qreal>(m_scroll.y(), 0, maxY));
}

/// Where page-unit content x=0 of the widest page sits on screen.
QPointF InkCanvas::origin() const {
  const qreal contentW = m_maxPageW * m_zoom;
  const qreal x = contentW + 2 * kPad <= width() ? (width() - contentW) / 2 : kPad - m_scroll.x();
  return {x, kPadTop - m_scroll.y()};
}

QPointF InkCanvas::toPage(QPointF s, int* pageIndex) const {
  const QPointF o = origin();
  const QPointF c((s.x() - o.x()) / m_zoom, (s.y() - o.y()) / m_zoom);
  int best = -1;
  for (int i = 0; i < int(m_pages.size()); ++i) {
    const Page& p = m_pages[i];
    if (c.y() >= p.top - kPageGap / 2 && c.y() <= p.top + p.h + kPageGap / 2) {
      best = i;
      break;
    }
  }
  if (pageIndex) *pageIndex = best;
  if (best < 0) return c;
  const Page& p = m_pages[best];
  return {c.x() - (m_maxPageW - p.w) / 2, c.y() - p.top};
}

QPointF InkCanvas::toPageOf(int i, QPointF s) const {
  if (i < 0 || i >= int(m_pages.size())) return {};
  const QPointF o = origin();
  const Page& p = m_pages[i];
  return {(s.x() - o.x()) / m_zoom - (m_maxPageW - p.w) / 2, (s.y() - o.y()) / m_zoom - p.top};
}

QRectF InkCanvas::pageRectToItem(int i, const QRectF& r) const {
  if (i < 0 || i >= int(m_pages.size())) return {};
  const QPointF o = origin();
  const Page& p = m_pages[i];
  const double x = o.x() + ((m_maxPageW - p.w) / 2 + r.x()) * m_zoom;
  const double y = o.y() + (p.top + r.y()) * m_zoom;
  return QRectF(x, y, r.width() * m_zoom, r.height() * m_zoom);
}

int InkCanvas::pageAt(QPointF s) const {
  int i = -1;
  const QPointF p = toPage(s, &i);
  if (i < 0) return -1;
  const Page& pg = m_pages[i];
  return (p.x() >= 0 && p.y() >= 0 && p.x() <= pg.w && p.y() <= pg.h) ? i : -1;
}

int InkCanvas::pageNear(QPointF s, double within) const {
  int best = -1;
  double bestD = within;
  for (int i = 0; i < int(m_pages.size()); ++i) {
    const QRectF r = pageRectToItem(i, QRectF(0, 0, m_pages[i].w, m_pages[i].h));
    const double dx = std::max({r.left() - s.x(), 0.0, s.x() - r.right()});
    const double dy = std::max({r.top() - s.y(), 0.0, s.y() - r.bottom()});
    const double d = std::hypot(dx, dy);
    if (d <= bestD) {
      bestD = d;
      best = i;
    }
  }
  return best;
}

int InkCanvas::currentPage() const {
  int i = -1;
  toPage(QPointF(width() / 2, height() / 2), &i);
  return std::max(0, i);
}

int InkCanvas::activePage() const { return m_ed ? m_ed->active : 0; }

void InkCanvas::zoomAt(qreal z, QPointF anchor) {
  // Zoomed out well past the whole page and still going: all the pages, as a grid.
  const qreal floor = std::max(kMinZoom, m_maxPageW > 0 ? (width() - 2 * kPad) / m_maxPageW * 0.45 : kMinZoom);
  if (z < floor * 0.95 && m_zoom <= floor * 1.01) {
    if (!m_overviewAsked) {
      m_overviewAsked = true;
      emit overviewRequested();
    }
    return;
  }
  if (z > floor * 1.05) m_overviewAsked = false;
  z = std::clamp(z, floor, kMaxZoom);
  const QPointF o = origin();
  const QPointF content((anchor.x() - o.x()) / m_zoom, (anchor.y() - o.y()) / m_zoom);
  m_zoom = z;
  m_scroll.setX(kPad + content.x() * m_zoom - anchor.x());
  m_scroll.setY(kPadTop + content.y() * m_zoom - anchor.y());
  clampScroll();
  pushToolState();
  m_overlayDirty = true;
  m_settle.start();
  emit viewChanged();
  refresh();
}

void InkCanvas::zoomBy(qreal f) { zoomAt(m_zoom * f, QPointF(width() / 2, height() / 2)); }
void InkCanvas::setZoomLevel(qreal z) { zoomAt(z, QPointF(width() / 2, height() / 2)); }

void InkCanvas::fitWidth() {
  if (width() <= 0 || m_pages.empty()) return;
  m_fitPending = false;
  const qreal z = std::min<qreal>(1.6, (width() - 2 * kPad) / m_maxPageW);
  const qreal topContent = m_scroll.y() / m_zoom;
  m_zoom = std::clamp(z, kMinZoom, kMaxZoom);
  m_scroll = QPointF(0, topContent * m_zoom);
  clampScroll();
  pushToolState();
  m_overlayDirty = true;
  m_settle.start();
  emit viewChanged();
  refresh();
}

void InkCanvas::fitPage() {
  if (width() <= 0 || m_pages.empty()) return;
  m_fitPending = false;
  m_scrollGlide.stop();
  const int i = std::clamp(currentPage(), 0, int(m_pages.size()) - 1);
  const Page& p = m_pages[size_t(i)];
  const qreal z = std::min((width() - 2 * kPad) / p.w, (height() - kPadTop - 16) / p.h);
  m_zoom = std::clamp(z, kMinZoom, kMaxZoom);
  m_scroll = QPointF(0, p.top * m_zoom);
  clampScroll();
  pushToolState();
  m_overlayDirty = true;
  m_settle.start();
  emit viewChanged();
  refresh();
}

void InkCanvas::toggleFit() {
  const qreal widthZoom = std::clamp(std::min<qreal>(1.6, (width() - 2 * kPad) / m_maxPageW), kMinZoom, kMaxZoom);
  if (std::abs(m_zoom - widthZoom) < 0.01) {
    fitPage();
    emit fitToggled("page");
  } else {
    // Back to the width, keeping the page you're on at the top.
    const int i = std::clamp(currentPage(), 0, int(m_pages.size()) - 1);
    fitWidth();
    if (!m_pages.empty()) goToPage(i);
    emit fitToggled("width");
  }
}

void InkCanvas::goToPage(int i) {
  if (i < 0 || i >= int(m_pages.size())) return;
  m_scrollGlide.stop();
  m_scroll.setY(m_pages[i].top * m_zoom);
  clampScroll();
  emit viewChanged();
  refresh();
}

double InkCanvas::renderScale() const {
  const double dpr = window() ? window()->effectiveDevicePixelRatio() : 1.0;
  return bucket(m_zoom * dpr);
}

void InkCanvas::refresh() {
  polish();
  repaint();
  m_prefetch.start(180);
}

bool InkCanvas::prefetchStep() {
  if (!m_ed || m_pages.empty() || m_g.kind != Gesture::None || m_scrollGlide.isActive()) return false;
  const QPointF o = origin();
  const qreal screen = height() / m_zoom;
  const qreal viewTop = -o.y() / m_zoom, viewBottom = (height() - o.y()) / m_zoom;
  const qreal reach = std::max<qreal>(screen * 10, 8000);
  const qreal near = nearReach();
  // The nearest page not ready yet: near the view, loaded and drawn; further
  // off, only its paper.
  int best = -1;
  qreal bestDist = 0;
  for (int i = 0; i < int(m_pages.size()); ++i) {
    const Page& p = m_pages[i];
    const qreal d = p.top > viewBottom ? p.top - viewBottom : p.top + p.h < viewTop ? viewTop - (p.top + p.h) : 0;
    // Its elements only near the view (a long notebook kept all of them, and
    // drew them every frame); its paper a good way further.
    bool ready = p.synced || d > near || m_meshing.contains(p.id);
    if (ready && d <= reach) {
      ready = p.paperScale > 0 || p.paperPending > 0;
      for (const auto& it : p.items)
        if (ready && !it->mesh && it->scale <= 0) ready = false;
    }
    if (ready) continue;
    if (best < 0 || d < bestDist) {
      best = i;
      bestDist = d;
    }
  }
  if (best < 0) return false;
  static const bool trace = qEnvironmentVariableIsSet("INKLEAF_TRACE");
  Page& p = m_pages[best];
  if (!p.synced && bestDist <= near) {
    // A page of ink: its meshes are worked out in the background first (it's
    // not in view yet), and it's built when they're back.
    if (meshLater(best)) return true;
    syncPage(best);
  }
  if (bestDist > reach) return true;
  const double s = renderScale();
  if (p.paperScale <= 0) {
    const double full = std::min(s, kMaxTexture / double(std::max(p.w, p.h)));
    if (p.hasPdf()) {
      askBackground(best, full, {}, false);
    } else {
      p.paperImg = paperWithBackground(p, full, {});
      p.paperScale = full;
      p.paperDirty = true;
    }
  }
  for (auto& it : p.items) {
    if (it->mesh || it->scale > 0) continue;
    const double cap = kMaxTexture / std::max(1.0, std::max(it->rect.width(), it->rect.height()));
    const double want = std::min(s, cap);
    it->image = draw::elementsImage(QJsonArray{it->data}, want, it->rect);
    it->scale = want;
    it->imageDirty = true;
    p.version++;
  }
  repaint();
  return true;
}

void InkCanvas::updatePolish() {
  // GUI thread, before the frame: elements and pictures for pages coming into view.
  if (!m_ed) return;
  static const bool trace = qEnvironmentVariableIsSet("INKLEAF_TRACE");
  QElapsedTimer pt;
  pt.start();
  struct PolishDone {
    QElapsedTimer& t;
    ~PolishDone() {
      if (trace && t.nsecsElapsed() > 4e6) qInfo("polish %.1f ms", t.nsecsElapsed() / 1e6);
    }
  } polishDone{pt};
  const QPointF o = origin();
  const qreal screen = height() / m_zoom;
  const qreal top = -o.y() / m_zoom - screen, bottom = (height() - o.y()) / m_zoom + screen;
  bool any = false;
  for (int i = 0; i < int(m_pages.size()); ++i) {
    Page& p = m_pages[i];
    const bool near = p.top + p.h >= top && p.top <= bottom;
    if (near && !p.synced) {
      // Not read yet (scrolled or jumped to): read and worked out in the
      // background, its paper showing meanwhile, so the view never waits.
      // (The page being worked on, and one with something happening on it, at once.)
      if (i != m_ed->active && m_g.kind == Gesture::None && !m_ed->pages[size_t(i)].elements && meshLater(i)) continue;
      if (m_meshing.contains(p.id) && !m_ed->pages[size_t(i)].elements && m_g.kind == Gesture::None && i != m_ed->active) continue;
      syncPage(i);
      any = true;
    }
  }
  if (any) repaint();
  // Missing pictures at once; sharper ones once the zoom settles.
  const qint64 beforePictures = pt.nsecsElapsed();
  renderPictures(m_settle.isActive());
  if (trace && pt.nsecsElapsed() - beforePictures > 4e6) qInfo("pictures %.1f ms", (pt.nsecsElapsed() - beforePictures) / 1e6);
  if (m_overlayDirty) {
    QElapsedTimer ot;
    ot.start();
    struct Done {
      QElapsedTimer& t;
      ~Done() {
        if (qEnvironmentVariableIsSet("INKLEAF_TRACE") && t.nsecsElapsed() > 3e6) qInfo("overlay %.1f ms", t.nsecsElapsed() / 1e6);
      }
    } done{ot};
    m_overlayDirty = false;
    m_overlayImg = QImage();
    m_overlayPage = -1;
    const int pi = m_ed->active;
    auto b = m_ed->overlayBounds();
    // The stroke being written, when it's drawn as a picture (textured and
    // effect pens, dashes): drawn here by the same code as the finished ink.
    const bool livePic = livePicture() && m_g.page == pi;
    if (livePic) {
      float x0 = m_g.pts[0].x, x1 = x0, y0 = m_g.pts[0].y, y1 = y0;
      for (const ink::Point& q : m_g.pts) x0 = std::min(x0, q.x), x1 = std::max(x1, q.x), y0 = std::min(y0, q.y), y1 = std::max(y1, q.y);
      const double pad = m_g.width * 6 + 10;
      const ed::Rect lr{x0 - pad, y0 - pad, x1 - x0 + 2 * pad, y1 - y0 + 2 * pad};
      if (!b) b = lr;
      else {
        const double l = std::min(b->x, lr.x), t = std::min(b->y, lr.y);
        b = ed::Rect{l, t, std::max(b->x + b->w, lr.x + lr.w) - l, std::max(b->y + b->h, lr.y + lr.h) - t};
      }
    }
    // (Not while something covers the selection, as cropping a picture does.)
    if (b && !m_hideSelection && pi >= 0 && pi < int(m_pages.size())) {
      const Page& pg = m_pages[pi];
      // Only what's on screen.
      const QRectF view(toPageOf(pi, QPointF(0, 0)), toPageOf(pi, QPointF(width(), height())));
      const QRectF r = QRectF(b->x, b->y, b->w, b->h).intersected(view.adjusted(-20, -20, 20, 20));
      Q_UNUSED(pg);
      if (!r.isEmpty()) {
        const double dpr = window() ? window()->effectiveDevicePixelRatio() : 1.0;
        // A long soft stroke (airbrush, watercolour, neon) that took too long to
        // draw last frame is drawn at half the resolution while it's written:
        // soft anyway, so it looks the same, and the pen stays smooth.
        const bool soft = livePic && (m_g.pen == ink::Pen::Airbrush || m_g.pen == ink::Pen::Watercolor || m_g.pen == ink::Pen::Neon);
        const double s = m_zoom * dpr * (soft && m_overlaySlow ? 0.5 : 1.0);
        QElapsedTimer took;
        took.start();
        Canvas canvas(int(std::ceil(r.width() * s)), int(std::ceil(r.height() * s)));
        canvas.setTransform(s, 0, 0, s, -r.x() * s, -r.y() * s);
        m_ed->drawOverlay(canvas, pi);
        if (livePic) draw::drawStroke(canvas, liveStroke(pi), true);
        m_overlaySlow = livePic && took.nsecsElapsed() > 14e6 * (soft && m_overlaySlow ? 0.25 : 1.0);
        m_overlayImg = canvas.image();
        m_overlayRect = r;
        m_overlayPage = pi;
      }
    }
    repaint();
  }
}

QImage InkCanvas::paperWithBackground(const Page& p, double scale, QRectF region) {
  QImage img = draw::paperImage(p.tmpl, p.paper, p.w, p.h, scale, region);
  // An imported PDF page goes over the paper, as in the web app.
  const QString asset = p.meta["backgroundAsset"].toString();
  if (!asset.isEmpty() && !p.meta["backgroundPage"].isNull()) {
    const QRectF r = region.isEmpty() ? QRectF(0, 0, p.w, p.h) : region;
    // The PDF page fills the page (its size in units may differ slightly).
    const QSizeF ps = PdfDocs::instance().pageSize(asset, p.meta["backgroundPage"].toInt());
    if (!ps.isEmpty()) {
      const double fit = p.w / ps.width();
      const QImage bg = PdfDocs::instance().render(asset, p.meta["backgroundPage"].toInt(), scale * fit, QRectF(r.x() / fit, r.y() / fit, r.width() / fit, r.height() / fit));
      QPainter painter(&img);
      painter.setRenderHint(QPainter::SmoothPixmapTransform);
      painter.drawImage(QRectF(0, 0, img.width(), img.height()), bg);
    }
  }
  return img;
}

void InkCanvas::askBackground(int i, double scale, QRectF region, bool detail) {
  if (i < 0 || i >= int(m_pages.size())) return;
  Page& p = m_pages[size_t(i)];
  if (!detail && p.paperPending == scale) return;
  if (detail && p.detailPending == scale && p.detailPendingRect == region) return;
  // It couldn't be drawn in the background: again in a moment, and after a
  // few tries, here (as before), so it shows all the same.
  if (p.bgFailures >= 3) {
    QImage img = paperWithBackground(p, scale, region);
    if (detail) p.detailImg = std::move(img), p.detailRect = region, p.detailScale = scale, p.detailDirty = true;
    else p.paperImg = std::move(img), p.paperScale = scale, p.paperDirty = true;
    return;
  }
  if (nowMs() < p.bgRetryAt) return;
  const QString asset = p.meta["backgroundAsset"].toString();
  const int bp = p.meta["backgroundPage"].toInt();
  const QSizeF ps = PdfDocs::instance().pageSize(asset, bp);
  if (ps.isEmpty()) return;
  // Something to show until it's drawn: the paper alone (the first time).
  if (!detail && p.paperImg.isNull()) {
    p.paperImg = draw::paperImage(p.tmpl, p.paper, p.w, p.h, std::min(scale, 0.5), {});
    p.paperDirty = true;
  }
  (detail ? p.detailPending : p.paperPending) = scale;
  if (detail) p.detailPendingRect = region;
  const double fit = p.w / ps.width();
  const QRectF pdfRegion = region.isEmpty() ? QRectF() : QRectF(region.x() / fit, region.y() / fit, region.width() / fit, region.height() / fit);
  const QString id = p.id;
  const QString key = QString("%1/%2/%3").arg(quintptr(this)).arg(id, detail ? "d" : "p");
  PdfRenderQueue::instance().request(key, PdfRenderQueue::View, asset, bp, scale * fit, pdfRegion, this,
                                     [this, id, scale, region, detail](const QImage& bg, bool tried) { putBackground(id, scale, region, detail, bg, tried); });
}

void InkCanvas::putBackground(const QString& id, double scale, QRectF region, bool detail, const QImage& bg, bool tried) {
  // Mid-stroke: put in once the pen lifts (making it takes a moment).
  if (m_g.kind != Gesture::None) {
    QTimer::singleShot(120, this, [this, id, scale, region, detail, bg, tried] { putBackground(id, scale, region, detail, bg, tried); });
    return;
  }
  const int at = pageIndexOf(id);
  if (at < 0) return;
  Page& p = m_pages[size_t(at)];
  // Asked again since (a new zoom): that one's answer counts.
  if ((detail ? p.detailPending : p.paperPending) != scale || (detail && p.detailPendingRect != region)) return;
  (detail ? p.detailPending : p.paperPending) = 0;
  if (bg.isNull()) {
    // Let go unwanted: asked again if it's wanted after all. Couldn't be
    // drawn: not again at once (that would keep the app busy), in a while.
    if (tried) {
      ++p.bgFailures;
      p.bgRetryAt = nowMs() + 1000.0 * p.bgFailures;
      QTimer::singleShot(int(1000 * p.bgFailures) + 10, this, [this] { refresh(); });
      return;
    }
    return refresh();
  }
  p.bgFailures = 0;
  QImage img = draw::paperImage(p.tmpl, p.paper, p.w, p.h, scale, region);
  {
    QPainter painter(&img);
    painter.setRenderHint(QPainter::SmoothPixmapTransform);
    painter.drawImage(QRectF(0, 0, img.width(), img.height()), bg);
  }
  if (detail) {
    p.detailImg = std::move(img);
    p.detailRect = region;
    p.detailScale = scale;
    p.detailDirty = true;
  } else {
    p.paperImg = std::move(img);
    p.paperScale = scale;
    p.paperDirty = true;
  }
  repaint();
}

void InkCanvas::renderPictures(bool missingOnly) {
  if (m_pages.empty()) return;
  const double s = renderScale();
  const QPointF o = origin();
  const qreal viewTop = -o.y() / m_zoom, viewBottom = (height() - o.y()) / m_zoom;
  const qreal screen = height() / m_zoom;
  QElapsedTimer budget;
  budget.start();
  bool more = false;
  // Pages far from the view let their pictures go (made again as they come
  // near): a long PDF scrolled through would otherwise keep every page's.
  const qreal keep = std::max<qreal>(screen * 10, 8000) * 1.5;
  const qreal dropAt = nearReach() * 1.8;
  for (int i = 0; i < int(m_pages.size()); ++i) {
    Page& p = m_pages[i];
    const qreal d = p.top > viewBottom ? p.top - viewBottom : p.top + p.h < viewTop ? viewTop - (p.top + p.h) : 0;
    // (What's on it sooner than its paper: the ink is what weighs.)
    if (d > dropAt && m_g.kind == Gesture::None) {
      if (p.synced || !p.items.empty()) dropItems(i);
      else if (m_ed->pages[size_t(i)].elements) m_ed->unloadPage(i);  // (read, then scrolled past)
    }
    if (d > keep && (!p.paperImg.isNull() || !p.detailImg.isNull())) {
      p.paperImg = QImage();
      p.detailImg = QImage();
      p.paperScale = p.detailScale = 0;
      p.paperDropped = true;
      p.detailDirty = true;
    }
  }
  for (int i = 0; i < int(m_pages.size()); ++i) {
    Page& p = m_pages[i];
    const bool visible = p.top + p.h >= viewTop && p.top <= viewBottom;
    const bool near = p.top + p.h >= viewTop - screen && p.top <= viewBottom + screen;
    if (!near) continue;
    if (budget.elapsed() > 40 && !visible) {
      more = true;
      continue;
    }
    // The whole page, as sharp as fits one picture.
    const double full = std::min(s, kMaxTexture / double(std::max(p.w, p.h)));
    if (p.paperScale != full && !(missingOnly && p.paperScale > 0)) {
      if (p.hasPdf()) {
        askBackground(i, full, {}, false);
      } else {
        p.paperImg = paperWithBackground(p, full, {});
        p.paperScale = full;
        p.paperDirty = true;
      }
    }
    // Zoomed in further than that: the visible part, sharp.
    if (full < s * 0.99 && visible && !missingOnly) {
      const QRectF view(toPageOf(i, QPointF(0, 0)), toPageOf(i, QPointF(width(), height())));
      const QRectF want = view.intersected(QRectF(0, 0, p.w, p.h));
      if (p.detailScale != s || !p.detailRect.contains(want)) {
        const QRectF r = want.adjusted(-want.width() * 0.25, -want.height() * 0.25, want.width() * 0.25, want.height() * 0.25).intersected(QRectF(0, 0, p.w, p.h));
        if (p.hasPdf()) {
          // (Unless what's being drawn already covers it.)
          if (!(p.detailPending == s && p.detailPendingRect.contains(want))) askBackground(i, s, r, true);
        } else {
          p.detailImg = paperWithBackground(p, s, r);
          p.detailRect = r;
          p.detailScale = s;
          p.detailDirty = true;
        }
      }
    } else if (p.detailScale != 0 && full >= s * 0.99) {
      p.detailScale = 0;
      p.detailImg = QImage();
      p.detailDirty = true;
    }
    // Element pictures.
    for (auto& it : p.items) {
      if (it->mesh) continue;
      const double cap = kMaxTexture / std::max(1.0, std::max(it->rect.width(), it->rect.height()));
      const double want = std::min(s, cap);
      if (it->scale == want || (missingOnly && it->scale > 0)) continue;
      // Over budget: what has a picture already (just not sharp yet) waits for
      // the next frames, on screen too; only missing ones are drawn now. A page
      // full of brush strokes sharpens over a few frames instead of freezing.
      if (budget.elapsed() > 40 && it->scale > 0) {
        more = true;
        continue;
      }
      it->image = draw::elementsImage(QJsonArray{it->data}, want, it->rect);
      it->scale = want;
      it->imageDirty = true;
      p.version++;
    }
  }
  if (more) QTimer::singleShot(0, this, [this] { refresh(); });
  static const bool trace = qEnvironmentVariableIsSet("INKLEAF_TRACE");
  if (trace) {
    qint64 bytes = 0;
    int held = 0, items = 0, synced = 0;
    for (const Page& p : m_pages) {
      if (!p.paperImg.isNull()) ++held, bytes += p.paperImg.sizeInBytes();
      bytes += p.detailImg.sizeInBytes();
      for (const auto& it : p.items) items++, bytes += it->image.sizeInBytes();
      synced += p.synced;
    }
    qInfo("held pictures %d pages, %d items, %d synced, %.0f MB", held, items, synced, bytes / 1e6);
  }
  repaint();
}

// --- input -------------------------------------------------------------------------------

bool InkCanvas::navigatesOnly(bool stylus) const { return m_penOnly && !stylus && m_tool != "laser"; }

void InkCanvas::press(QPointF s, float pressure, bool stylus, const QString& toolOverride, bool touch, Qt::KeyboardModifiers mods) {
  if (!m_ed) return;
  static const bool tracePress = qEnvironmentVariableIsSet("INKLEAF_TRACE");
  QElapsedTimer pressTimer;
  pressTimer.start();
  struct PressDone {
    QElapsedTimer& t;
    ~PressDone() {
      if (tracePress && t.nsecsElapsed() > 3e6) qInfo("press %.1f ms", t.nsecsElapsed() / 1e6);
    }
  } pressDone{pressTimer};
  // A stroke still open (its lift never came through): finished as it is,
  // first. (Else the editor was left mid-stroke, and the next one carried on
  // from it, from wherever it had stopped.)
  if (m_g.kind == Gesture::Draw || m_g.kind == Gesture::Core) {
    flushPendingMove();
    release();
  }
  m_lastInputMs = nowMs();
  m_scrollGlide.stop();
  m_g = Gesture();
  // A press on the page while the options drawer is open closes it. A stroke
  // started that way still writes; only a plain tap is taken as "close".
  m_dismissing = m_dismissOnPress;
  m_dismissFrom = s;
  if (m_dismissOnPress) emit dismissed();
  // A view-only page (the same notebook beside itself) only scrolls.
  const QString tool = m_readOnly ? QStringLiteral("hand") : toolOverride.isEmpty() ? m_tool : toolOverride;
  // A mark's tap does its job too (the drawer still closes): marks are only ever taps.
  if (tool == "shape" && ed::isMarkKind(m_shapeKind)) m_dismissing = false;
  if (!hasActiveFocus()) forceActiveFocus();
  m_g.lastScreen = s;
  m_g.touch = touch;
  m_g.stylus = stylus;
  m_g.tapStart = s;
  m_g.hadSelection = m_ed->selectionBounds().has_value();
  if (tool == "hand" || navigatesOnly(stylus)) {
    m_g.kind = Gesture::Pan;
    setCursor(Qt::ClosedHandCursor);
    return;
  }
  if (tool == "laser") {
    m_g.kind = Gesture::Laser;
    if (m_laserMode == "trail") {
      if (m_laserUp >= 0 && nowMs() - m_laserUp > kLaserHold) m_laser.clear();
      m_laser.push_back({s});
    }
    m_laserDot = s;
    m_laserUp = -1;
    m_laserTick.stop();
    emit laserChanged();
    repaint();
    return;
  }
  int pi = pageAt(s);
  // The eraser and the lasso may start just off the paper (to reach ink at its edge).
  if (pi < 0 && (tool == "eraser" || tool == "lasso")) pi = pageNear(s, 160);
  if (pi < 0) {
    if (m_tool == "lasso") if (m_ed) m_ed->clearSelection();
    if (m_ed) m_ed->finishTextEdit();
    syncEditing();
    afterCore();
    return;
  }
  if (!m_pages[pi].synced) syncPage(pi);
  const QPointF p = toPageOf(pi, s);
  m_g.page = pi;
  // Only the selection tool selects: the pen writes wherever it goes (on
  // text, pictures and ink too). It can place a point, held still on blank paper.
  m_holdSelect.stop();
  m_holdPoint.stop();
  m_holdIds.clear();
  m_ed->scratchOut = m_scratchOut;
  const QString r = m_ed->down(pi, p.x(), p.y(), pressure, inputMs(), tool == "brush" ? QStringLiteral("pen") : tool, bool(mods & Qt::ShiftModifier));
#ifdef Q_OS_ANDROID
  m_snapSeen = m_ed->snapTicks;
  m_snapPoll.start();
#endif
  m_g.kind = Gesture::Core;
  // On blank paper (no ink, picture, text or note there), with the pen: a point if it stays.
  if (r == "draw" && toolOverride.isEmpty() && tool == "pen" && m_ed->inkAt(pi, p.x(), p.y()).isEmpty() && m_ed->objectAt(pi, p.x(), p.y()).isEmpty()) {
    m_holdPage = pi;
    m_holdFrom = s;
    m_holdStartMs = nowMs();
    m_holdRechecked = false;
    m_holdPoint.start(kHoldPointMs);
  }
  if (r == "draw") {
    m_g.kind = Gesture::Draw;
    const bool hl = tool == "highlighter";
    const bool shape = tool == "shape";
    const QString style = tool == "brush" ? m_brushStyleName : m_penStyleName;
    m_g.pen = hl ? ink::Pen::Highlighter : shape ? ink::Pen::Ballpoint : ink::penFromName(style, false);
    m_g.color = Canvas::parseColor(m_colors.value(tool).toString());
    m_g.width = float(m_widths.value(tool, 3).toDouble());
    if (m_g.pen == ink::Pen::Tape) m_g.width = ink::tapeWidth(m_g.width);
    // Dashes or dots: the line style of a pen with an even line, or of the shape tool (construction lines always).
    const bool dashed = m_g.pen == ink::Pen::Construction || ((m_penDash == "dash" || m_penDash == "dot") && (shape || (!hl && ink::dashable(style))));
    m_g.dashed = dashed ? (m_penDash == "dot" ? 2 : 1) : 0;
    const float pr = ink::speedSensitive(m_g.pen) ? m_g.speed.next(float(p.x()), float(p.y()), inputMs(), stylus && !m_noPressure ? pressure : -1.f) : (stylus && !m_noPressure ? pressure : 0.5f);
    m_g.pts.push_back({float(p.x()), float(p.y()), pr});
    m_g.mesh = std::make_shared<ink::Mesh>();
    ink::strokeMesh(m_g.pts, m_g.pen, m_g.width, shape ? 0.f : float(m_smoothing), *m_g.mesh, m_g.dashed, float(m_penGap));
    m_liveChanged = true;
  } else if (r == "edit") {
    m_g = Gesture();
    syncEditing();
  } else if (r == "cell") {
    m_g = Gesture();
    emit cellEditRequested(m_ed->takeCellRequest());
  }
  m_rubbing = tool == "eraser";
  setWriting(m_g.kind == Gesture::Draw || m_g.kind == Gesture::Core);
  setHover(s);
  afterCore();
}

void InkCanvas::drag(QPointF s, float pressure, bool stylus, Qt::KeyboardModifiers mods) {
  // (INKLEAF_TRACE: the app falling behind the pen, mid-stroke.)
  static const bool traceGaps = qEnvironmentVariableIsSet("INKLEAF_TRACE");
  if (traceGaps) {
    const double now = nowMs();
    if (m_g.kind != Gesture::None && m_lastDragMs >= m_lastInputMs && now - m_lastDragMs > 50) qInfo("pen gap %.0f ms", now - m_lastDragMs);
    m_lastDragMs = now;
  }
  if (!m_g.moved && QLineF(m_g.tapStart, s).length() >= 6) m_g.moved = true;
  // Moved: not the tap that closes the drawer, a stroke.
  if (m_dismissing && QLineF(m_dismissFrom, s).length() >= 6) m_dismissing = false;
  // Moved: not a hold on ink.
  if (m_holdSelect.isActive() && QLineF(m_holdFrom, s).length() > 4) m_holdSelect.stop();
  if (m_holdPoint.isActive() && QLineF(m_holdFrom, s).length() > 4) m_holdPoint.stop();
  // A press on a placed thing that moves: a stroke after all, from where it began.
  if (m_g.kind == Gesture::TapSelect) {
    if (QLineF(m_g.tapStart, s).length() < 6) return;
    const Gesture g = m_g;
    m_g = Gesture();
    m_skipTapSelect = true;
    press(g.tapStart, g.tapPressure, g.stylus, QString(), g.touch, g.tapMods);
    m_skipTapSelect = false;
    drag(s, pressure, stylus, mods);
    return;
  }
  switch (m_g.kind) {
    case Gesture::None:
      return;
    case Gesture::Pan:
      m_scroll -= s - m_g.lastScreen;
      m_g.lastScreen = s;
      clampScroll();
      emit viewChanged();
      refresh();
      return;
    case Gesture::Laser:
      m_laserDot = s;
      if (m_laserMode == "trail" && !m_laser.empty()) {
        // Points closer than a pixel add nothing but work.
        auto& run = m_laser.back();
        if (run.empty() || QLineF(run.back(), s).length() >= 1.0) run.push_back(s);
      }
      emit laserChanged();
      return;
    case Gesture::Core: {
      const QPointF p = toPageOf(m_g.page, s);
      m_ed->move(p.x(), p.y(), pressure, inputMs(), bool(mods & Qt::ShiftModifier), bool(mods & Qt::AltModifier));
      setHover(s);
      afterCore();
      return;
    }
    case Gesture::Draw: {
      QPointF p = toPageOf(m_g.page, s);
      if (m_liveHidden) {
        // A refined shape follows the pen (rotate, resize, move).
        m_ed->move(p.x(), p.y(), pressure, inputMs(), bool(mods & Qt::ShiftModifier), false);
        afterCore();
        return;
      }
      const ink::Point& last = m_g.pts.back();
      // Lazy pen: the ink trails the tip by at most about a screen pixel.
      const float lazy = float(kLazyPen / (m_zoom * m_inputMag));
      const float d = float(std::hypot(p.x() - last.x, p.y() - last.y));
      if (d <= lazy) return;
      p = QPointF(last.x + (p.x() - last.x) * (d - lazy) / d, last.y + (p.y() - last.y) * (d - lazy) / d);
      if (std::hypot(p.x() - last.x, p.y() - last.y) < 0.4 / (m_zoom * m_inputMag)) return;
      const float pr = ink::speedSensitive(m_g.pen) ? m_g.speed.next(float(p.x()), float(p.y()), inputMs(), stylus && !m_noPressure ? pressure : -1.f) : (stylus && !m_noPressure ? pressure : 0.5f);
      m_g.pts.push_back({float(p.x()), float(p.y()), pr});
      ink::strokeMesh(m_g.pts, m_g.pen, m_g.width, m_g.pen == ink::Pen::Ballpoint && m_tool == "shape" ? 0.f : float(m_smoothing), *m_g.mesh, m_g.dashed, float(m_penGap));
      m_liveChanged = true;
      m_ed->move(p.x(), p.y(), pr, inputMs(), bool(mods & Qt::ShiftModifier), false);
      afterCore();
      emit liveInkChanged();
      return;
    }
  }
}

void InkCanvas::setHover(QPointF p) {
  if (p == m_hover) return;
  m_hover = p;
  // A pen moves a few hundred times a second: told at most once every few
  // milliseconds, straight away, and the last place by a timer.
  const double now = nowMs();
  if (now - m_hoverAt >= kMoveEveryMs || p.x() < 0) {
    m_hoverTimer.stop();
    m_hoverAt = now;
    emit pointerChanged();
  } else if (!m_hoverTimer.isActive()) {
    m_hoverTimer.start();
  }
}

bool InkCanvas::holdLate(QTimer& timer, int interval) {
  // The app was busy (it went off late): the pen may have lifted meanwhile,
  // with its release still waiting to be read. Looked at again in a moment,
  // once that's in, so a quick dot is never taken for a held pen.
  if (!m_holdRechecked && nowMs() - m_holdStartMs > interval + 100) {
    m_holdRechecked = true;
    timer.start(150);
    return true;
  }
  return false;
}

void InkCanvas::selectAt(QPointF s) {
  if (!m_ed) return;
  const int pi = pageAt(s);
  if (pi < 0) return;
  if (!m_pages[pi].synced) syncPage(pi);
  const QPointF p = toPageOf(pi, s);
  const QString obj = m_ed->objectAt(pi, p.x(), p.y());
  const QStringList ids = obj.isEmpty() ? m_ed->inkAt(pi, p.x(), p.y()) : QStringList{obj};
  if (ids.isEmpty()) return;
  m_ed->finishTextEdit();
  m_ed->selectIds(pi, ids);
  afterCore();
  emit selectedByTap();
}

void InkCanvas::release() {
  static const bool traceRelease = qEnvironmentVariableIsSet("INKLEAF_TRACE");
  QElapsedTimer releaseTimer;
  releaseTimer.start();
  struct ReleaseDone {
    QElapsedTimer& t;
    ~ReleaseDone() {
      if (traceRelease && t.nsecsElapsed() > 3e6) qInfo("release %.1f ms", t.nsecsElapsed() / 1e6);
    }
  } releaseDone{releaseTimer};
  m_lastInputMs = nowMs();
  setWriting(false);
  m_holdSelect.stop();
  m_holdPoint.stop();
  const Gesture::Kind k = m_g.kind;
  // A tap on a placed thing: it's selected.
  if (k == Gesture::TapSelect) {
    const int page = m_g.page;
    const QString id = m_g.tapId;
    m_g = Gesture();
    if (m_ed) {
      m_ed->finishTextEdit();
      m_ed->selectIds(page, {id});
      afterCore();
      emit selectedByTap();
    }
    return;
  }
  if (m_rubbing) {
    m_rubbing = false;
    emit pointerChanged();
  }
  if (k == Gesture::Pan) {
    // (A right-click selects nothing: only the selection tool does.)
    m_g = Gesture();
    updateCursor();
    return;
  }
  if (k == Gesture::Laser) {
    m_g = Gesture();
    m_laserUp = nowMs();
    if (m_laserMode == "dot") m_laser.clear();
    m_laserTick.start();  // the fade
    emit laserChanged();
    return;
  }
  // A tap with the selection tool on blank paper, nothing selected: paste there?
  const bool pasteTap = k == Gesture::Core && m_tool == "lasso" && !m_g.moved && !m_g.hadSelection && !m_dismissing && !m_readOnly;
  const QPointF tapAt = m_g.tapStart;
  if ((k == Gesture::Core || k == Gesture::Draw) && m_ed) {
    // The tap that closed the drawer: not a dot, not a new text box.
    if (m_dismissing) m_ed->cancel();
    else m_ed->up();
  }
  m_dismissing = false;
  m_g = Gesture();
  m_liveChanged = true;
  afterCore();
  if (pasteTap && m_ed && !m_ed->selectionBounds() && !pasteInfo().isEmpty()) emit pasteOffered(tapAt.x(), tapAt.y());
  if (k == Gesture::Draw) emit liveInkChanged();
  if (m_growable) QTimer::singleShot(0, this, &InkCanvas::growIfNeeded);
}

void InkCanvas::growIfNeeded() {
  if (!m_growable || !m_ed || m_g.kind != Gesture::None) return;
  const int pi = activePage();
  if (pi < 0 || pi >= int(m_pages.size())) return;
  double right = 0, bottom = 0;
  for (const ed::ElPtr& el : m_ed->load(pi)) {
    const ed::Rect b = ed::bounds(*el);
    right = std::max(right, b.x + b.w);
    bottom = std::max(bottom, b.y + b.h);
  }
  // Writing near the right or bottom edge: room for more, in steps.
  const double w = m_pages[pi].w, h = m_pages[pi].h, near = 360, step = 400;
  if (right < w - near && bottom < h - near) return;
  const double nw = right >= w - near ? std::ceil((right + 1200) / step) * step : w;
  const double nh = bottom >= h - near ? std::ceil((bottom + 900) / step) * step : h;
  flush();
  QString err;
  InkleafCore::instance()->callJson("setPageSize", {{"pageId", m_pages[pi].id}, {"width", nw}, {"height", nh}}, &err);
  if (!err.isEmpty()) return emit message(err, true);
  const QPointF scroll = m_scroll;
  reloadPages(false);
  m_scroll = scroll;
  clampScroll();
  emit viewChanged();
  refresh();
}

bool InkCanvas::eventFilter(QObject* watched, QEvent* event) {
  const auto type = event->type();
  if (watched != m_window || !(type == QEvent::TabletPress || type == QEvent::TabletMove || type == QEvent::TabletRelease)) return false;
  auto* te = static_cast<QTabletEvent*>(event);
  const QPointF local = mapFromScene(te->position());
  const bool inside = contains(local);
  m_lastPenMs = nowMs();
  const bool eraserEnd = m_eraserEndOn && te->pointerType() == QPointingDevice::PointerType::Eraser;
  const bool side = te->buttons() & (Qt::RightButton | Qt::MiddleButton);
  QString override;
  if (eraserEnd) override = "eraser";
  else if (side && m_sideButton != "none") override = m_sideButton;
  if (type == QEvent::TabletPress) {
    if (!inside || !isVisible()) return false;
    emit penUsed();
    // Not taken here: Qt Quick delivers it to whatever is on top at that
    // point (an open menu, the tool drawer, a button, the update card) as
    // a mouse press. Only when that press reaches this item does the
    // stroke start (mousePressEvent), with this pen's pressure.
    m_pendingPen = {local, curved(te->pressure()), override, te->modifiers(), nowMs()};
    return false;
  }
  // A stroke written in the zoom box (or from a phone) follows its own points:
  // the pen over the zoom box is the zoom box's (it gets these events as the
  // pen's), not this page's. Taken here, the stroke ran on to where the pen
  // was on the screen, a long line across the page.
  if (m_g.external && m_g.kind != Gesture::None) return false;
  if (type == QEvent::TabletMove) {
    if (m_g.kind == Gesture::None || !m_g.stylus) {
      setHover(inside ? local : QPointF(-1, -1));
      if (m_tool == "laser") {
        m_laserDot = inside ? local : QPointF(-1, -1);
        emit laserChanged();
      }
      return false;
    }
    setHover(local);
    if (m_g.kind == Gesture::Core) {
      m_pendingMove = {local, curved(te->pressure()), te->modifiers(), true};
      if (nowMs() - m_pendingMoveAt >= kMoveEveryMs) flushPendingMove();
      else if (!m_pendingMoveTimer.isActive()) m_pendingMoveTimer.start();
    } else {
      drag(local, curved(te->pressure()), true, te->modifiers());
    }
    te->accept();
    return true;
  }
  m_pendingPen.at = -1e9;
  if (m_g.kind == Gesture::None || !m_g.stylus) return false;
  flushPendingMove();
  release();
  // Not accepted: Qt Quick still gets the matching mouse release, so the
  // press it gave this item ends (mouseReleaseEvent ignores it).
  return false;
}

void InkCanvas::flushPendingMove() {
  m_pendingMoveTimer.stop();
  if (!m_pendingMove.waiting) return;
  m_pendingMove.waiting = false;
  m_pendingMoveAt = nowMs();
  if (m_g.kind == Gesture::Core) drag(m_pendingMove.local, m_pendingMove.pressure, true, m_pendingMove.mods);
}

void InkCanvas::mousePressEvent(QMouseEvent* e) {
  // The pen press the window just saw, which nothing on top took: a stroke.
  // (Matched by time and place: some systems mark the mouse press made from
  // a pen as the pen, others as the mouse.)
  const bool fromPen = nowMs() - m_pendingPen.at < 500 && QLineF(m_pendingPen.local, e->position()).length() < 32;
  if (!fromPen && e->device() && e->device()->type() == QInputDevice::DeviceType::Stylus) return e->ignore();
  if (fromPen) {
    const PendingPen pen = m_pendingPen;
    m_pendingPen.at = -1e9;
    if (m_g.touch && m_palmRejection) {
      if (m_ed) m_ed->cancel();
      m_g = Gesture();
    }
    press(pen.local, pen.pressure, true, pen.override, false, pen.mods);
    return;
  }
  // Not the pen, while the pen writes (a touch Qt made a mouse press of, a
  // mouse bumped): the pen's stroke goes on.
  if (m_g.stylus && m_g.kind != Gesture::None) return;
  forceActiveFocus();
  if (e->button() == Qt::MiddleButton || e->button() == Qt::RightButton) {
    m_g = Gesture();
    m_g.kind = Gesture::Pan;
    m_g.lastScreen = e->position();
    m_g.tapStart = e->position();
    m_g.rightClick = e->button() == Qt::RightButton;
    setCursor(Qt::ClosedHandCursor);
    return;
  }
  press(e->position(), 0.5f, false, QString(), false, e->modifiers());
}

void InkCanvas::mouseMoveEvent(QMouseEvent* e) {
  // A pen's strokes follow its own (tablet) moves, with pressure.
  if (m_g.stylus || (e->device() && e->device()->type() == QInputDevice::DeviceType::Stylus)) return e->ignore();
  setHover(e->position());
  drag(e->position(), 0.5f, false, e->modifiers());
}

void InkCanvas::mouseReleaseEvent(QMouseEvent* e) {
  // A pen's stroke ended with its tablet release (just before this one).
  if (m_g.stylus || m_g.kind == Gesture::None || (e->device() && e->device()->type() == QInputDevice::DeviceType::Stylus)) return;
  release();
}

void InkCanvas::hoverMoveEvent(QHoverEvent* e) {
  // While a pen is on or near the screen its own (tablet) moves place the
  // pointer. The mouse pointer then stays where the pen first touched, and Qt
  // Quick keeps sending hover moves from there: they made a second, stuck
  // eraser ring and pulled the real one back and forth.
  // After the pen, the mouse's hover counts again once the mouse really moves.
  if (m_g.stylus || nowMs() - m_lastPenMs < 600) {
    m_staleHover = e->position();
    return;
  }
  if (e->position() == m_staleHover) return;
  m_staleHover = QPointF(-1e9, -1e9);
  setHover(e->position());
  if (m_tool == "laser") {
    m_laserDot = e->position();
    emit laserChanged();
  }
  if (m_tool == "lasso" && m_ed) {
    int pi = -1;
    const QPointF p = toPage(e->position(), &pi);
    if (pi == activePage()) {
      const QString c = m_ed->cursorAt(p.x(), p.y());
      setCursor(c == "move" ? Qt::SizeAllCursor : c == "ns" ? Qt::SizeVerCursor : c == "ew" ? Qt::SizeHorCursor : c == "nwse" ? Qt::SizeFDiagCursor : c == "nesw" ? Qt::SizeBDiagCursor
                : c == "rotate" || c == "crosshair" ? Qt::CrossCursor : Qt::ArrowCursor);
    }
  }
}

void InkCanvas::hoverLeaveEvent(QHoverEvent*) {
  if (m_g.stylus || nowMs() - m_lastPenMs < 600) return;
  setHover(QPointF(-1, -1));
  m_laserDot = QPointF(-1, -1);
  emit laserChanged();
  repaint();
}

void InkCanvas::wheelEvent(QWheelEvent* e) {
  if (e->modifiers() & Qt::ControlModifier) {
    zoomAt(m_zoom * std::exp(e->angleDelta().y() * 0.0025), e->position());
    return;
  }
  // Touchpads (and other smooth scrolling) move by their pixels; a mouse
  // wheel by a step per notch. Which it is: the platform marks finger and
  // smooth scrolls as synthesized (Wayland) or the device is a touchpad
  // (X11). Newer Qt also gives a wheel pixel deltas; they're ignored.
  const QPoint px = e->pixelDelta();
  const bool touchpad = !px.isNull() && (e->source() == Qt::MouseEventSynthesizedBySystem || (e->pointingDevice() && e->pointingDevice()->type() == QInputDevice::DeviceType::TouchPad));
  // A notch moves a step; notches that follow quickly (a flick of the wheel)
  // move a little further each: a flick of four notches passes about a page.
  // Counted in notches (120 units), so high-resolution wheels, which send
  // many small events per notch, scroll the same.
  const double now = nowMs();
  if (!touchpad) {
    if (now - m_lastWheel > 220) m_wheelNotches = 0;
    m_wheelNotches += std::abs(e->angleDelta().y() ? e->angleDelta().y() : e->angleDelta().x()) / 120.0;
    m_wheelBoost = std::min(3.5, std::pow(1.25, std::max(0.0, m_wheelNotches - 1)));
    m_lastWheel = now;
  }
  // (A touchpad's pixels, as Wayland and X11 give them, are few: one for one
  // scrolled far too slowly, so three for one, times the chosen speed.)
  const QPointF d = touchpad ? QPointF(px) * kTouchpadScale * std::clamp(m_touchpadSpeed, 0.1, 4.0) : QPointF(e->angleDelta()) / 120.0 * 200.0 * m_wheelBoost * std::clamp(m_wheelSpeed, 0.1, 4.0);
  const QPointF step = (e->modifiers() & Qt::ShiftModifier) ? QPointF(d.y(), 0) : d;
  static const bool trace = qEnvironmentVariableIsSet("INKLEAF_TRACE");
  if (trace) qInfo("wheel angle %d px %d phase %d touchpad %d boost %.2f step %.0f", e->angleDelta().y(), px.y(), int(e->phase()), int(touchpad), m_wheelBoost, step.y());
  if (touchpad) {
    m_scrollGlide.stop();
    m_scroll -= step;
    clampScroll();
    m_overlayDirty = true;
    emit viewChanged();
    refresh();
    return;
  }
  // A notch glides there over a few frames (several notches add up).
  if (!m_scrollGlide.isActive()) {
    m_glideTarget = m_scroll;
    m_glideLast = now - 8;
  }
  m_glideTarget -= step;
  // Not past the ends (else the glide would wait there).
  const QPointF keep = m_scroll;
  m_scroll = m_glideTarget;
  clampScroll();
  m_glideTarget = m_scroll;
  m_scroll = keep;
  if (!m_scrollGlide.isActive()) m_scrollGlide.start();
}

void InkCanvas::touchEvent(QTouchEvent* e) {
  const auto& pts = e->points();
  trackFingerTap(e);
  // The hand resting on the screen while the pen writes. A touch that
  // starts while the pen is on the paper, or just after it (with palm
  // rejection on), is let be until all of it lifts: it never ends, cancels,
  // adds to or zooms away from the pen's stroke. (Its landing reset the
  // stroke and its lifting ended it, mid-letter: what was left of the
  // letter was a dot, and the pen wrote nothing more until it lifted.)
  const bool penWriting = m_g.stylus && m_g.kind != Gesture::None;
  if (e->type() == QEvent::TouchBegin) m_palmTouch = penWriting || (m_palmRejection && nowMs() - m_lastPenMs < 1500);
  if (m_palmTouch || penWriting) {
    if (e->type() == QEvent::TouchEnd || e->type() == QEvent::TouchCancel) m_palmTouch = false;
    e->accept();
    return;
  }
  if (pts.size() >= 2) {
    // Two fingers: pinch to zoom and move (a second finger cancels a touch stroke).
    if (m_g.kind == Gesture::Draw || m_g.kind == Gesture::Core) {
      if (m_ed) m_ed->cancel();
      m_g = Gesture();
      afterCore();
    }
    const QPointF a = pts[0].position(), b = pts[1].position();
    const QPointF mid = (a + b) / 2;
    const qreal dist = std::max<qreal>(1, QLineF(a, b).length());
    if (m_pinchStartDist == 0 || e->type() == QEvent::TouchBegin || pts[1].state() == QEventPoint::Pressed) {
      m_pinchStartDist = dist;
      m_pinchStartZoom = m_zoom;
      m_pinchMid = mid;
    } else {
      zoomAt(m_pinchStartZoom * dist / m_pinchStartDist, mid);
      m_scroll -= mid - m_pinchMid;
      m_pinchMid = mid;
      clampScroll();
      emit viewChanged();
      refresh();
    }
    e->accept();
    return;
  }
  m_pinchStartDist = 0;
  if (pts.isEmpty()) return;
  const QEventPoint& p = pts[0];
  if (p.state() == QEventPoint::Pressed) {
    // (A finger landing just after the pen is a palm: let be, above.)
    if (m_palmRejection && nowMs() - m_lastPenMs < 1500) {
      e->accept();
      return;
    }
    press(p.position(), 0.5f, false, QString(), true, e->modifiers());
  } else if (p.state() == QEventPoint::Updated) {
    drag(p.position(), 0.5f, false, e->modifiers());
  } else if (p.state() == QEventPoint::Released) {
    release();
  }
  e->accept();
}

void InkCanvas::trackFingerTap(QTouchEvent* e) {
  const auto& pts = e->points();
  const double now = nowMs();
  if (e->type() == QEvent::TouchBegin) m_tap = FingerTap{now, 0, false, {}};
  m_tap.fingers = std::max<int>(m_tap.fingers, int(pts.size()));
  for (const QEventPoint& p : pts) {
    if (p.state() == QEventPoint::Pressed || !m_tap.at.contains(p.id())) m_tap.at.insert(p.id(), p.position());
    else if (QLineF(m_tap.at.value(p.id()), p.position()).length() > 14) m_tap.moved = true;
  }
  if (e->type() != QEvent::TouchEnd && e->type() != QEvent::TouchCancel) return;
  // A quick tap of two or three fingers that didn't move: undo or redo. Not
  // with the pen just used (a palm resting) and not for a longer touch.
  const bool tap = e->type() == QEvent::TouchEnd && m_fingerTaps && !m_readOnly && !m_tap.moved && now - m_tap.start < 320 &&
                   (m_tap.fingers == 2 || m_tap.fingers == 3) && now - m_lastPenMs > 1500;
  const int fingers = m_tap.fingers;
  m_tap = FingerTap{};
  if (!tap) return;
  if (fingers == 2) {
    // A second two-finger tap right after the first: switch the fit (and put back what the first undid).
    if (now - m_twoTapAt < 380) {
      if (m_twoTapUndid && canRedo()) redo();
      m_twoTapAt = -1e9;
      m_twoTapUndid = false;
      toggleFit();
      return;
    }
    m_twoTapAt = now;
    m_twoTapUndid = false;
    if (!canUndo()) return;
    undo();
    m_twoTapUndid = true;
    emit fingerTapped(false);
  } else {
    if (!canRedo()) return;
    redo();
    emit fingerTapped(true);
  }
}

// --- scene graph --------------------------------------------------------------------------

// What the canvas shows is two items, each its own (multisampled) layer:
// the pages as they are, drawn again only when something on them changes,
// and over them the stroke being written and the overlay, drawn every frame
// while the pen moves. (As one item, every frame of writing drew all the ink
// of every page in sight again: the fuller the page, the further the ink
// fell behind the pen.)
QSGNode* InkCanvas::updatePagesNode(QSGNode* old) {
  static const bool profile = qEnvironmentVariableIsSet("INKLEAF_PROFILE");
  QElapsedTimer timer;
  if (profile) timer.start();
  QQuickWindow* win = window();
  // root → content transform → pages.
  auto* root = old;
  QSGTransformNode* content;
  if (!root) {
    root = new QSGNode;
    content = new QSGTransformNode;
    root->appendChildNode(content);
    m_nodes.clear();
    m_rebuildAll = true;
    // (A new scene: the old one's nodes went with it.)
    for (auto& it : m_graveyard) it->node = nullptr, it->texture = nullptr;
  } else {
    content = static_cast<QSGTransformNode*>(root->firstChild());
  }

  // Nodes of items that went away.
  for (auto& it : m_graveyard) {
    if (it->node) {
      if (QSGNode* parent = it->node->parent()) parent->removeChildNode(it->node);
      delete it->node;
      it->node = nullptr;
      it->texture = nullptr;
    }
  }
  m_graveyard.clear();

  const QPointF o = origin();
  QMatrix4x4 m;
  m.translate(float(o.x()), float(o.y()));
  m.scale(float(m_zoom));
  // (Only when it has changed: a node marked changed has the layer drawn again.)
  if (content->matrix() != m) {
    content->setMatrix(m);
    content->markDirty(QSGNode::DirtyMatrix);
  }

  if (m_rebuildAll || m_nodes.size() != m_pages.size()) {
    clearChildren(content);
    // Items' nodes were children of pages: forget them.
    for (Page& p : m_pages)
      for (auto& it : p.items) {
        // (A recent stroke's node is in the other layer's tree: it stays.)
        if (it->recent) continue;
        it->node = nullptr;
        it->texture = nullptr;
        if (!it->mesh) it->imageDirty = !it->image.isNull();
      }
    m_nodes.assign(m_pages.size(), {});
    for (size_t i = 0; i < m_pages.size(); ++i) {
      Page& pg = m_pages[i];
      auto* t = new QSGTransformNode;
      QMatrix4x4 pm;
      pm.translate((m_maxPageW - pg.w) / 2, pg.top);
      t->setMatrix(pm);
      content->appendChildNode(t);
      t->appendChildNode(new QSGSimpleRectNode(QRectF(1, 2, pg.w, pg.h), QColor(0, 0, 0, 22)));
      auto* paper = win->createImageNode();
      paper->setOwnsTexture(true);
      paper->setRect(QRectF(0, 0, pg.w, pg.h));
      paper->setFiltering(QSGTexture::Linear);
      // Its picture before it joins the scene (Qt's software renderer reads
      // an image node's picture the moment it's added); until the page's
      // own picture is ready, the paper colour.
      if (pg.paperImg.isNull()) {
        QImage fill(1, 1, QImage::Format_ARGB32_Premultiplied);
        fill.fill(Canvas::parseColor(pg.paper));
        paper->setTexture(win->createTextureFromImage(fill));
      } else {
        paper->setTexture(win->createTextureFromImage(pg.paperImg));
      }
      t->appendChildNode(paper);
      auto* detail = new QSGNode;  // holds the sharper part's image node, when there is one
      t->appendChildNode(detail);
      auto* items = new QSGNode;
      t->appendChildNode(items);
      // What's on the page shows only on the paper: anything past its edge
      // (a shape, text, ink from older versions) is covered by the desk.
      auto* mask = new QSGNode;
      t->appendChildNode(mask);
      m_nodes[i] = {0, t, paper, detail, nullptr, nullptr, items, mask};
      pg.paperDirty = false;
      pg.detailDirty = true;
    }
    m_rebuildAll = false;
  }

  for (size_t i = 0; i < m_pages.size(); ++i) {
    Page& pg = m_pages[i];
    PageNodes& n = m_nodes[i];
    auto* paper = static_cast<QSGImageNode*>(n.paper);
    {
      // The desk around the page (the shadow's edge left showing); the first
      // and last pages' strips reach far above and below.
      const double far = 100000, gap = kPageGap / 2 + 1;
      const double top = i == 0 ? far : gap, bottom = i + 1 == m_pages.size() ? far : gap;
      const QRectF rects[] = {{-far, -top, pg.w + 2 * far, top}, {-far, pg.h + 2.5, pg.w + 2 * far, bottom}, {-far, -top, far, pg.h + top + bottom}, {pg.w + 1.5, -top, far, pg.h + top + bottom}};
      QSGNode* mask = n.mask;
      if (!mask->firstChild())
        for (const QRectF& r : rects) mask->appendChildNode(new QSGSimpleRectNode(r, m_deskColor));
      int k = 0;
      for (QSGNode* c = mask->firstChild(); c; c = c->nextSibling(), ++k) {
        auto* rn = static_cast<QSGSimpleRectNode*>(c);
        if (rn->rect() != rects[k]) rn->setRect(rects[k]);
        if (rn->color() != m_deskColor) rn->setColor(m_deskColor);
      }
    }
    QSGNode* detail = n.detail;
    if (pg.paperDropped) {
      QImage fill(1, 1, QImage::Format_ARGB32_Premultiplied);
      fill.fill(Canvas::parseColor(pg.paper));
      paper->setTexture(win->createTextureFromImage(fill));
      paper->setRect(QRectF(0, 0, pg.w, pg.h));
      paper->markDirty(QSGNode::DirtyMaterial);
      pg.paperDropped = false;
    }
    if (pg.paperDirty && !pg.paperImg.isNull()) {
      paper->setTexture(win->createTextureFromImage(pg.paperImg));
      paper->setRect(QRectF(0, 0, pg.w, pg.h));
      paper->markDirty(QSGNode::DirtyMaterial);
      pg.paperDirty = false;
    }
    if (pg.detailDirty) {
      clearChildren(detail);
      if (!pg.detailImg.isNull()) {
        auto* img = win->createImageNode();
        img->setOwnsTexture(true);
        img->setFiltering(QSGTexture::Linear);
        img->setTexture(win->createTextureFromImage(pg.detailImg));
        img->setRect(pg.detailRect);
        detail->appendChildNode(img);
      }
      pg.detailDirty = false;
    }
    if (n.version == pg.version) continue;
    // Items in z order; unchanged ones keep their GPU data.
    QSGNode* container = n.items;
    while (QSGNode* c = container->firstChild()) container->removeChildNode(c);
    for (auto& it : pg.items) {
      if (it->recent) continue;  // drawn with the stroke under the pen, for now
      if (!it->mesh && it->image.isNull()) continue;  // its picture comes once drawn
      // (One that was recent: out of the other layer's tree.)
      if (it->node && it->node->parent()) it->node->parent()->removeChildNode(it->node);
      if (!it->node) {
        auto* t = new QSGTransformNode;
        if (it->mesh) {
          if (it->verts && !it->verts->empty()) t->appendChildNode(meshNode(*it->verts, it->color));
        } else {
          auto* img = win->createImageNode();
          img->setOwnsTexture(true);
          img->setFiltering(QSGTexture::Linear);
          img->setRect(it->rect);
          t->appendChildNode(img);
          // (Its picture set below, before it joins the scene.)
          it->imageDirty = true;
        }
        it->node = t;
      }
      if (!it->mesh && it->imageDirty && !it->image.isNull()) {
        auto* img = static_cast<QSGImageNode*>(it->node->firstChild());
        img->setTexture(win->createTextureFromImage(it->image));
        img->setRect(it->rect);
        img->markDirty(QSGNode::DirtyMaterial | QSGNode::DirtyGeometry);
        it->imageDirty = false;
      }
      container->appendChildNode(it->node);
    }
    n.version = pg.version;
    m_liveTransformDirty = true;
    // Each page its own batch root (Qt makes a transform node one when its
    // matrix is marked changed with enough under it): a change on one page
    // then sends that page's ink to the GPU again, not every loaded page's.
    n.page->markDirty(QSGNode::DirtyMatrix);
  }

  // Selected items following the pointer.
  if (m_liveTransformDirty) {
    m_liveTransformDirty = false;
    const int pi = activePage();
    if (pi >= 0 && pi < int(m_pages.size()))
      for (auto& it : m_pages[pi].items) {
        if (!it->node) continue;
        auto* t = static_cast<QSGTransformNode*>(it->node);
        const auto found = m_liveTransform.constFind(it->id);
        const QMatrix4x4 mm = found == m_liveTransform.constEnd() ? QMatrix4x4() : QMatrix4x4(*found);
        if (t->matrix() != mm) {
          t->setMatrix(mm);
          t->markDirty(QSGNode::DirtyMatrix);
        }
      }
  }

  if (profile) qInfo("scene update %.2f ms", timer.nsecsElapsed() / 1e6);
  return root;
}

QSGNode* InkCanvas::updateLiveNode(QSGNode* old) {
  QQuickWindow* win = window();
  // root → the strokes just written (clipped to their page); live ink (clipped to its page); overlay.
  auto* root = old;
  QSGTransformNode *recentT, *liveT, *overlayT;
  QSGGeometryNode *live, *liveGlow;
  QSGClipNode *recentClip, *liveClip;
  const auto pageClip = [] {
    auto* c = new QSGClipNode;
    c->setIsRectangular(true);
    c->setGeometry(new QSGGeometry(QSGGeometry::defaultAttributes_Point2D(), 4));
    c->setFlag(QSGNode::OwnsGeometry);
    return c;
  };
  if (!root) {
    root = new QSGNode;
    recentT = new QSGTransformNode;
    recentClip = pageClip();
    recentT->appendChildNode(recentClip);
    root->appendChildNode(recentT);
    // (A new scene: the recent strokes' old nodes went with the last one.)
    for (Page& p : m_pages)
      for (auto& it : p.items)
        if (it->recent) it->node = nullptr;
    m_recentShown = ~quint64(0);
    liveT = new QSGTransformNode;
    overlayT = new QSGTransformNode;
    live = meshNode(std::vector<QPointF>{}, Qt::black);
    liveGlow = meshNode(std::vector<QPointF>{}, Qt::transparent);
    // The stroke being written is clipped to its page (ink stays on the paper).
    liveClip = new QSGClipNode;
    liveClip->setIsRectangular(true);
    auto* clipGeom = new QSGGeometry(QSGGeometry::defaultAttributes_Point2D(), 4);
    liveClip->setGeometry(clipGeom);
    liveClip->setFlag(QSGNode::OwnsGeometry);
    liveT->appendChildNode(liveClip);
    liveClip->appendChildNode(liveGlow);
    liveClip->appendChildNode(live);
    root->appendChildNode(liveT);
    root->appendChildNode(overlayT);
    m_liveChanged = true;
    m_overlayShownKey = -1;
  } else {
    recentT = static_cast<QSGTransformNode*>(root->firstChild());
    recentClip = static_cast<QSGClipNode*>(recentT->firstChild());
    liveT = static_cast<QSGTransformNode*>(recentT->nextSibling());
    overlayT = static_cast<QSGTransformNode*>(liveT->nextSibling());
    liveClip = static_cast<QSGClipNode*>(liveT->firstChild());
    liveGlow = static_cast<QSGGeometryNode*>(liveClip->firstChild());
    live = static_cast<QSGGeometryNode*>(liveGlow->nextSibling());
  }
  const QPointF o = origin();
  QMatrix4x4 m;
  m.translate(float(o.x()), float(o.y()));
  m.scale(float(m_zoom));

  // The strokes just written (see settleRecent), in their page's place.
  {
    int pi = -1;
    if (m_ed && m_ed->active >= 0 && m_ed->active < int(m_pages.size())) pi = m_ed->active;
    if (m_recentShown != m_recentRev) {
      m_recentShown = m_recentRev;
      while (QSGNode* c = recentClip->firstChild()) recentClip->removeChildNode(c);
      if (pi >= 0)
        for (auto& it : m_pages[size_t(pi)].items) {
          if (!it->recent || !it->verts || it->verts->empty()) continue;
          if (!it->node) {
            auto* t = new QSGTransformNode;
            t->appendChildNode(meshNode(*it->verts, it->color));
            it->node = t;
          }
          if (it->node->parent()) it->node->parent()->removeChildNode(it->node);
          recentClip->appendChildNode(it->node);
        }
    }
    if (pi >= 0 && recentClip->firstChild()) {
      const Page& pg = m_pages[size_t(pi)];
      QMatrix4x4 rm = m;
      rm.translate((m_maxPageW - pg.w) / 2, pg.top);
      if (recentT->matrix() != rm) {
        recentT->setMatrix(rm);
        recentT->markDirty(QSGNode::DirtyMatrix);
      }
      const QRectF clip(0, 0, pg.w, pg.h);
      if (recentClip->clipRect() != clip) {
        recentClip->setClipRect(clip);
        QSGGeometry::updateRectGeometry(recentClip->geometry(), clip);
        recentClip->markDirty(QSGNode::DirtyGeometry);
      }
    }
  }

  // The stroke being written.
  if (m_liveChanged) {
    m_liveChanged = false;
    if (m_g.kind == Gesture::Draw && m_g.mesh && !m_liveHidden && !livePicture()) {
      setMesh(live, m_g.mesh->tris, inkColor(m_g.color, m_g.pen));
      QColor glow = m_g.color;
      glow.setAlphaF(0.16f);
      setMesh(liveGlow, m_g.mesh->glow, glow);
    } else {
      setMesh(live, {}, Qt::black);
      setMesh(liveGlow, {}, Qt::transparent);
    }
  }
  if (m_g.kind == Gesture::Draw && m_g.page >= 0 && m_g.page < int(m_pages.size())) {
    const Page& pg = m_pages[m_g.page];
    QMatrix4x4 lm = m;
    lm.translate((m_maxPageW - pg.w) / 2, pg.top);
    if (liveT->matrix() != lm) {
      liveT->setMatrix(lm);
      liveT->markDirty(QSGNode::DirtyMatrix);
    }
    const QRectF clip(0, 0, pg.w, pg.h);
    if (liveClip->clipRect() != clip) {
      liveClip->setClipRect(clip);
      QSGGeometry::updateRectGeometry(liveClip->geometry(), clip);
      liveClip->markDirty(QSGNode::DirtyGeometry);
    }
  }

  // The overlay (selection, lasso, previews), in its page's place: made again
  // only when it has changed.
  const bool overlay = !m_overlayImg.isNull() && m_overlayPage >= 0 && m_overlayPage < int(m_pages.size());
  QMatrix4x4 om = m;
  if (overlay) om.translate((m_maxPageW - m_pages[m_overlayPage].w) / 2, m_pages[m_overlayPage].top);
  const qint64 key = overlay ? m_overlayImg.cacheKey() : 0;
  if (key != m_overlayShownKey || (overlay && m_overlayRect != m_overlayShownRect)) {
    m_overlayShownKey = key;
    m_overlayShownRect = m_overlayRect;
    clearChildren(overlayT);
    if (overlay) {
      auto* img = win->createImageNode();
      img->setOwnsTexture(true);
      img->setTexture(win->createTextureFromImage(m_overlayImg));
      img->setRect(m_overlayRect);
      img->setFiltering(QSGTexture::Linear);
      overlayT->appendChildNode(img);
    }
  }
  if (overlay && overlayT->matrix() != om) {
    overlayT->setMatrix(om);
    overlayT->markDirty(QSGNode::DirtyMatrix);
  }
  return root;
}
