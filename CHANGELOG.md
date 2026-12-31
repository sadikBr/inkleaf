# What's new in Inkleaf

Each version's notes are shown in the app (the update card, and Settings →
Updates → What's new) and on its GitHub release. Keep them short, one line
per change, written for the people using Inkleaf. A release needs its
section here before it can be published (`scripts/check-version.py`).

## 0.22.19

- Classes by grade: in a daftar's setup, choose a grade (primary, collège or lycée), then add its classes. The timetable page starts with «الأقسام المسندة», a row for each grade with its classes.
- The classes are no longer on the covers and title pages; the title pages show the subject instead of the printed books' leftovers.
- Prettier daftar pages: gold ornaments, a zellige border, headings on gold-edged bands, an arch around the title.
- The covers' header lines say what they are («الجهة : …», «المؤسسة : …»).
- Fixed the student list's and the lesson pages' table headers.

## 0.22.18

- A new look for the daftar pages: the text in IBM Plex Sans Arabic and the titles in Amiri, the headings on soft bands with rosettes, bands of small stars along the pages, softer tables, and ornamental title pages.
- Fixed brackets showing the wrong way round in Arabic headings (الأستاذ(ة)), and in the Classic cursive font.

## 0.22.17

- A daftar's cover can only be changed to the daftar covers, and other notebooks only to the notebook covers. The previews show the daftar's details and colours, and its details move to where the new cover puts them.
- The cover step of a new daftar's setup fits its window: a bigger preview, the covers in two groups, and the colours always in view.

## 0.22.16

- New covers for the daftars: Hassan Tower, Koutoubia and Arch & lanterns, in the style of the printed Moroccan daftars (the school's header, the title, the subject on a ribbon, «وَقُل رَّبِّ زِدْنِي عِلْمًا» in calligraphy, the teacher's name and the school year), and Golden night. The setup's previews now show your details as they will be on the cover.
- A font of your own for each daftar: what the daftar writes (the school, names, lessons…) and your text boxes use it.
- The daftar tankiit's pages (its mark sheets and title page) are in the Teacher tab of the paper picker.

## 0.22.15

- Fixed writing in the zoom box with a pen: the strokes no longer run out of the box into a long line across the page.

## 0.22.14

- Scrolling with a touchpad is three times faster (in notebooks and the library). The speed sliders in Settings → Pen & touch → Scrolling now go up to 300%.

## 0.22.13

- Fixed the cover pictures not showing when setting up a new daftar (annossous or tankiit).

## 0.22.12

- New: the daftar tankiit (دفتر التنقيط), a mark book. Each class gets a mark sheet for each term with its students' names (paste the list from Massar), and the columns you choose: how many tests, and the integrated activities and average columns. Marks are written by hand. It starts with the details of your daftar annossous, so nothing is typed twice.

## 0.22.11

- New covers for the daftar annossous, five to choose from: Zellige and Amazigh rug, redrawn, and three new ones, Leather & gold, Andalusian and Modern.

## 0.22.10

- A new look for Inkleaf: a new logo, the leaf i. The app icon is the same everywhere; inside the app the logo takes the colours of your theme.
- Two new colour themes, Azur (sky blue) and Rosé Pine, each in a light and a dark version: Settings → Appearance → Colours.
- The New menu is tidier: the kinds of notebook first, then Import PDFs and Folder.

## 0.22.9

- Back from a notebook takes you to where you were in the library: the same folder, search and place on the shelf, instead of Documents.
- Tap the notebook's title to go straight to another notebook in the same folder (Rename is there too).
- Fixed the pages sidebar sometimes not showing a page you'd just added.

## 0.22.8

- Inkleaf now keeps a log of what it does (never what's in your notes). If something odd happens, open Settings → Updates → Save logs… and send the zip to whoever helps you with Inkleaf.

## 0.22.7

- Copy and paste work as you'd expect. What you paste goes on the page you're looking at (next to what you copied when that's in view, else in the middle of the screen); it used to go on the last page you wrote on, often out of sight. Pasting again puts each copy a step further on instead of exactly on top of the last.
- Paste without a keyboard: with the selection tool, tap blank paper and a Paste button appears there. Paste is also at the top of the Insert menu, and Cut sits beside Copy in the selection's menu.
- Pictures and text copied in other apps (a screenshot, a photo, a web page's text, a picture file) paste onto the page, and what you copy in Inkleaf pastes into other apps as a picture.
- Fixed a crash that could happen when adding a page on computers that draw without a graphics card.

## 0.22.6

- A hand resting on the screen no longer breaks the letter you're writing. When your palm touched down, shifted or lifted mid-stroke, the stroke was cut short (an "e" could come out as two dots) and the pen wrote nothing more until you lifted it; two points of a palm could even zoom the page. While the pen writes, touch is now left alone.

## 0.22.5

- Writing keeps up with the pen on full pages, in long notebooks and through long sessions. The stroke you're writing, and the ones just written, are drawn on their own, so finishing a stroke no longer waits on all the ink already there; a change to one page no longer sends every page's ink to the graphics card again; and a save writes only what changed (it wrote the whole page again, pictures and all, at every pause).
- Long notebooks stay light: only the pages near the one you're on are kept ready (the others come back as you scroll to them), and a page's ink is prepared in the background instead of holding up the view. A 60-page notebook full of writing used several gigabytes of memory after scrolling through it; it now uses a fraction of that.
- Page thumbnails are made in the background, a moment after a change, instead of between two words.
- The zoom box no longer redraws the page after every stroke while it's closed, and open it redraws only its own lines.
- Pictures are lighter: a camera-sized photo is stored at a size that still prints sharply when you insert it, and each picture is kept in memory once, the least recently used let go.
- The sync that runs every couple of minutes waits for a pause in your writing, and no longer closes a text box you're typing in. Reading handwriting for search (when that's on) no longer holds up the pen.

## 0.22.4

- Only the selection tool selects: the pens write wherever they go. Tapping a text box, picture or sticky note, holding the pen still on writing, or right-clicking no longer selects it.
- A dot made with the pen no longer turns into a point (the grey dot labelled A) by itself: a point now needs the pen held still a little longer, and a moment when the app was busy is no longer taken for a held pen.
- Writing on a PDF no longer stutters: the page thumbnails made in the background (a long PDF has hundreds) now wait for a pause in your writing, and saving a PDF page no longer draws the whole PDF page again for its thumbnail.

## 0.22.3

- Long PDFs (hundreds of pages) open in a moment and scroll smoothly: their pages are drawn in the background, so writing and scrolling never wait for them; pages far from where you are let go of their pictures, so memory stays low; and the page thumbnails are made in the background too, then read only as they're shown.
- Undo and redo are one history, in the order things happened: page changes (added, deleted, moved, paper) and what you wrote come back exactly in turn, however long you've been working. Undo could take back adding a page before what you'd written on it since, losing the page; it can't any more, and a new page taken back with anything on it (or written on it before) goes to Recently deleted, where redo finds it again.
- Undo and redo show what they changed: the page scrolls to it when it's out of sight.
- Renaming a notebook or changing its cover keeps what you can undo; tapping into a text box and leaving it as it was no longer clears what you can redo; and nothing undone comes back after something new is done.

## 0.22.2

- Frames for pictures: select a picture and tap **Frame** for a border (one line or two, any colour, thin to bold, following a round or rounded cut) or a decorative frame: Polaroid, taped, photo corners, gallery mat, gilded or postage stamp. Each choice is previewed with your own picture, and the picture keeps its size: the frame goes around it.
- Narrow windows (half a screen, say): the top bar no longer piles up. Find, Assistant, Paper, Insert, Export and Side by side move into the ⋯ menu, the tools show only the colours that fit, then get a row of their own under the bar (scrolling sideways if needed), and the notebook's title shortens instead of being covered. A tool's options stack when the row doesn't fit.
- Windows: Inkleaf now starts on PCs that don't have Microsoft's Visual C++ runtime installed (it failed with "VCRUNTIME140_1.dll was not found"); the runtime now comes with the app.

## 0.22.1

- Inkleaf now lives at github.com/sadikBr/inkleaf: updates, the website and the links in the app point there.
- Fixed the Windows build with the newest Rust toolchain (it needs Windows' Synchronization library).

## 0.22.0

- **Arcs:** draw part of a circle and hold still: it becomes a clean arc, with its centre, and a label giving its radius and angle ("r 3.4 cm  105°").
- **Marks for figures:** the shape picker has a Marks group: one, two or three ticks for equal sides (tap a side) and the right-angle square or an angle's arc (tap a corner).
- **Measure what you drew:** select a line, shape or arc and the selection bar says its angle and length, its size, or its radius and angle.
- **Eyedropper:** hold the + under your colours, then tap the page: that colour is picked up (from the ink, even on a thin line) and kept in your colours; a loupe shows it under the pointer. Esc or Back cancels.
- **Move pages in All pages:** press and hold a page in the grid and drag it where it goes.
- **Whole page ↔ page width:** a two-finger double tap switches between them (Ctrl+9 and Ctrl+0 on a keyboard; the zoom bar's fit button switches too).
- **The eraser grows when you rub fast** and shrinks back when you slow down for details; its ring shows its size.
- **Pressure in the size preview:** your own size's sample stroke goes from a light touch to a full press, following your Pressure setting (light, normal, firm), so you see how your pen will write.
- **A little tick on the phone** (a light vibration) when a line snaps to an angle, joins, goes square or parallel, a box squares up, or something lines up while moving.
- **Make it neat:** select a rough drawing and tap the wand in the selection bar: hand-drawn boxes, triangles, circles, lines and arcs become clean shapes (your handwriting stays as you wrote it), lines settle on round angles or square and parallel to each other, ends that nearly meet join exactly where the lines cross, and a line of writing that drifts up or down is levelled. One undo puts it all back.
- **Export just the selection:** ⋯ → Export the selection… makes a picture (PNG) or a PDF of only what's selected, either on the page's paper or with a transparent background, ready to drop onto slides, worksheets or another page.
- **Fixed:** the pages sidebar jumped back to the first page whenever the pages were refreshed (thumbnails, a page added, moved or bookmarked); it now stays where it was and keeps the page you're on in view. The All-pages grid stays put after moving a page too.
- **Page thumbnails come sooner:** the pages near the one you're on are drawn first, several at a time, and the pages list no longer redraws itself each time a thumbnail or a save arrives, so long notebooks fill in quickly and the sidebar stays smooth.

## 0.21.0

- **See the angle of a straight line:** draw a line and hold still until it straightens, then keep the pen down and turn it: a label by its end shows its angle (0° is level, 90° upright, up to the right is positive) and its length in centimetres, with a dashed level line and an arc from where it starts. It settles exactly on 0°, 15°, 30°, 45°… when you come close (the label turns green), so a level or a 45° line is easy. Works with the highlighter's straight lines too, and a held shape (a box, a triangle…) shows how far it's turned and settles back straight.
- **Lines that connect:** a straight line (held, or drawn with the shape tool) joins the end or corner of another line or shape when it comes close, so triangles and figures close properly; a green ring shows where it joined.
- **Square and parallel:** a line that starts on another line settles at a right angle to it (with the little square mark), and a line nearly parallel to another settles parallel (that line lights up and the label shows ∥). The label also gives the angle between it and the line it starts on (∠).
- **Sizes:** while you hold a shape, or draw one with the shape tool, its size shows under it in centimetres (width × height, ⌀ for a circle); a box that's nearly square, or an ellipse that's nearly round, becomes exactly so.
- **Points:** press and hold the pen still on blank paper to place a clean dot, named A, B, C… in order on the page (the letter is a text box you can change). Lines join points too.
- **Page number while scrolling:** moving from page to page shows the page you're on, big, at the top for a moment ("12 / 40").
- **All pages at a glance:** keep zooming out (pinch, or Ctrl + scroll) past the smallest view, or choose ⋯ → All pages: every page as a grid; tap one to go there (Back or Esc closes it).
- **Equal spacing:** moving something between two others settles it midway, or at the same gap the others already keep, with marks showing the equal gaps.
- **Arrow keys move a selection** by 1 (10 with Shift); a run of them undoes in one step. Without a selection, ← and → still turn pages.

## 0.20.1

- **Fixed (Android):** checking for updates always said "Couldn't reach GitHub (offline)": the check used a part of Qt that can't make secure connections on Android. It now goes through Inkleaf's own connection (the one sync uses), so the phone and tablet find new versions and offer to install them.

## 0.20.0

- **Pens and brushes, apart:** the pen (P) has the fountain pen, ballpoint, a new fineliner, pencil and calligraphy; the new brush tool (B) has the brush pen, marker, watercolour, neon and tape, and five new brushes: **ink brush** (long tapers, deep ink), **flat brush** (a wide slanted tip with bristle streaks), **airbrush** (a soft spray), **chalk** and **crayon**. Each tool keeps its own kind, colour and size. They look the same on screen and in exports.
- **Dashed and dotted lines are an option now**, not a pen of their own: the ballpoint, fineliner, marker and neon can be solid, dashed or dotted, with close to very wide gaps, and so can shapes. Each pen remembers its own. Your dashed lines stay as they were (the dashed pen became a ballpoint with dashes).
- **The options strip is short again:** the line, its gaps and smoothing are at the bottom of the pen and brush cases; the strip keeps the pen (drawn as it writes), colours and sizes.
- **Select without the lasso:** with the pen, brush, highlighter or shape tool, tap a text box, picture, sticky note, graph or a shape's outline to select it; press and hold still on handwriting to select that word; or right-click anything with the mouse. The lasso takes over to move it or resize it, and your tool comes back when you deselect. (Dragging over things still writes on them, and the eraser always erases.)
- **What you draw is what stays:** the textured and effect pens (pencil, calligraphy, marker, watercolour, neon, chalk, crayon, the brushes) and dashed lines look the same while you draw as when you lift the pen; they used to show a plain line until then.
- After holding on handwriting to select it, keep the pen down and drag: it moves with you.
- **Tips:** the first time you pick a tool, a small card says what it can do that you wouldn't guess (hold still for clean shapes, hold on writing to select it, tap to select a picture…). Shortcuts and gestures lists every gesture, and can show the tips again.
- **Safer saving:** what you write is saved when Inkleaf quits and whenever you switch to another app, not only a moment after each change; and if a save fails (a full disk, say), it tells you once, keeps your changes and tries again until it works.
- **Smoother with heavy pages:** the soft brushes draw faster, and a page full of brush strokes sharpens over a few frames after zooming instead of pausing.
- **Small windows:** in a narrow window the library's heading goes on a line of its own and its buttons become icons; the options strip drops the pen's name and the sizes' numbers; and in a short window the tool rail gets smaller and shows only the colours that fit, so nothing runs off the edge.
- Blanking the screen while presenting is now **.** (B is the brush).
- **Inkleaf on a phone:** on a phone-sized screen (or a window that narrow) the library shows two notebooks a row, its folders slide in from ☰ and New is a round button in the corner. In a notebook the tools are a strip along the bottom with their options just above, the pages slide in from the side, and Find, the assistant, Insert, Paper and Export are in the ⋯ menu, which opens as a sheet from the bottom. The pen and brush cases, colours, papers, covers, the selection bar, Settings (full screen) and the new-notebook dialog all fit the screen.
- **Fixed:** opening the Trash in a narrow window could close Inkleaf.
- **The back button and back gesture (Android)** close the menu, drawer or popup on top first, then step back: out of a selection, a search, a folder, a notebook. On the library's first screen Inkleaf goes to the background instead of closing (closing a popup with Back could close the whole app before).
- **Nothing under the phone's bars:** on Android 15 the top bar and the tool strip stay clear of the status bar, the camera cutout and the gesture bar.
- **Sync keeps up with you:** Inkleaf syncs when you leave it (switch apps, lock the phone, or click another window on a computer) and again when you come back after a while, and every two minutes instead of five, so what you wrote on one device is on the other when you pick it up. The side bar says how sync is doing: when it last synced, how many changes are waiting, offline, or that it didn't work (tap it to sync now); before you sign in, it takes you to the sync settings.
- When the notebook you have open was changed on another device, Inkleaf says so: those changes come in when you close it here (and if you changed it too, both versions are kept).
- **More shapes:** a double arrow, rounded rectangle, right triangle, parallelogram, trapezoid, pentagon, hexagon, octagon, cross, heart, moon, cloud, speech bubble, block arrow and lightning bolt, with the line, arrow, rectangle, ellipse, triangle, diamond and star you had. They fill, dash, resize, rotate, erase and export like the others.
- **A shape picker that fits them all:** the shapes are tiles in groups (lines, basic, polygons, symbols), each drawn exactly as it comes out, with Auto shape on top; it fits a phone too. Changing a selected shape uses the same picker and offers only the shapes it can become.
- Sync errors are written plainly, and a phone names itself "Phone" (not "Tablet") in copies kept after a conflict.

## 0.19.2

- **Fixed, properly this time:** exports and page pictures still showed blobs where a stroke started, stopped or turned sharply (0.19.1 only smoothed them). The fountain pen, ballpoint and brush are now exported with exactly the shape the screen draws, so a PDF or image looks like your page.

## 0.19.1

- **Fixed:** handwriting came out blotchy in exports (PDF, image, PowerPoint) and page pictures: a pen's pressure jumps from point to point, and the export followed every jump, so the lines swelled into blobs and their edges went lumpy. Exports now even the pressure out and smooth the line as the screen does, so they look like what you wrote.

## 0.19.0

- **Write from your phone:** no touch screen or drawing tablet? In a notebook, ⋯ → *Write from your phone* shows a code: scan it with your phone (on the same Wi-Fi) and the phone becomes a writing pad. Write with a finger or a stylus and it lands on the page you're on as you write, with the pen, colour and size you picked; two fingers move and zoom the part of the page the phone shows (a green frame shows it on the computer). The phone has the pen, highlighter and eraser, undo and redo, and the pages. Nothing to install on the phone: it's a page in its browser, served by Inkleaf only while this is on, and only to a phone with the code.
- If something keeps the phone out, the window says what: it finds this computer's firewall and gives the one command that lets the phone in (ufw, as on Omarchy and Ubuntu, or firewalld, as on Fedora), or on Windows, how to allow Inkleaf on private networks. When no phone has come after a while, it also says what to check on the network.
- The phone shows what you do as you do it: erasing as you rub, a stroke held still turning into a shape (and following your finger), a shape being drawn, selected things being moved. Before, these showed only once you lifted.
- Putting the pen down and holding it still starts the line straight away (it waited for you to move).
- Writing from the phone feels like the mouse now: a line's weight follows how fast you write (it was taken as a pen pressing at half strength, flat and a little thin), its moves keep the times they were written at (they arrive a few at a time over Wi-Fi, and the pens that follow speed read that as jerks), each move is sent at once, and the phone draws the line as smoothly as the computer does.

## 0.18.1

- **Fixed:** with a pen, a second eraser circle stayed where the pen first touched, and the real one was pulled back to it now and then. One circle now, under the pen.
- **Fixed:** renaming a notebook now changes the title on its cover too (from the library, the notebook and the assistant).
- **Fixed:** *Restore* in Recently deleted closed the window without bringing the page back.
- **Recently deleted**, redone: a list with each page's picture, when it was deleted and how long it stays, and *Restore* and delete right there (no need to hover). Pages deleted before they were ever saved now show what was on them.

## 0.18.0

- **Find in a notebook:** Ctrl+F, or the search button above the page. It finds words in typed text, tables, a PDF's own text (marked right on the word) and handwriting the AI has read; Enter goes to the next one. Arabic matches with or without short vowels and hamza.
- **Present:** F5, or ⋯ → Present. The page you're on goes full screen on a second screen or projector (or into its own window you can drag there), with your ink as you write and the laser pointer; your tools stay on your screen. B blanks the screen for a moment.
- **Undo for pages:** adding, deleting, duplicating and moving pages and changing their paper can be undone (and redone) with the rest, in the order you did them.
- **Recently deleted:** a deleted page goes to its notebook's *Recently deleted* (in the pages panel) for 30 days, with everything on it; restore it from there, or tap *Undo* in the message.
- **The assistant:** tap *Ask* in the library, or the sparkle in a notebook, and say what you want in your own words, in any language. It answers from your notes (handwriting the AI has read and PDF text included), and it can make things for you: folders and notebooks, typed pages (worksheets with questions and answer lines, summaries, tables), headings and a contents page, lessons in your daftar for a class on given days (following the timetable, skipping holidays), copying pages between notebooks, renaming, moving and covers.
- **You stay in charge:** before it changes anything, it shows the plan step by step: *Do it* or *Cancel*. One *Undo all of it* takes the whole job back. It never deletes anything, and password-protected notebooks are never read or changed.
- It needs an AI that can use tools (Settings → AI): Claude, GPT or Gemini, or a local model with tool support.
- **Fixed:** with a pen on Windows, the eraser (its circle and what it rubs out) fell well behind the pen and caught up in jumps. It keeps up now.
- **Scrolling speed:** *Settings → Pen & touch → Scrolling* sets how far the mouse wheel and a touchpad scroll, from a quarter to double, in notebooks and the library. Each computer keeps its own.
- **Fixed:** the drop-down for the shelf's first card cut its choices off.

## 0.17.0

- **Crop pictures:** select a picture and tap *Crop*. Drag the corners and sides, or drag inside to move what's kept; cut it as a rectangle, with rounded corners or as a circle, and keep it square, 4 : 3, 16 : 9 or as it was. *Reset* brings the whole picture back, any time.
- **Your own templates:** make a page once (a form, a planner, a worksheet, a PDF page) and keep it: *Paper → Yours → This page*. Use it on any page, on every page, for a new page, or for a new notebook; pages added after it carry on with it. It's part of the paper, so the eraser leaves it alone.
- **Contents:** the pages panel switches between pages, bookmarks and contents (the icons at its top). Contents lists a PDF's own chapters, a daftar's classes and headings you add for any page (*Add heading*, or *Add to contents…* in a page's ⋯ menu), one clean line each ("Slide 3: Objectives" shows *Objectives* under a small *Slide 3*), with the one you're on marked.
- **Contents page:** *Insert → Contents page* puts a page at the front listing your headings and a PDF's chapters with their page numbers; tap an entry's arrow to go there. It keeps itself up to date as you add headings or pages.
- **Chapters in exported PDFs:** a PDF you export opens with its contents (your headings, a PDF's own chapters, a daftar's classes) in the reader's sidebar.
- **Links:** select anything (ink, text, a picture) and tap the link button to link it to a page of this notebook, another notebook or a website. A small chip shows where it goes; tap it to follow, and *Back to page …* takes you back.
- **Zoom box:** for small spaces (forms, a daftar's cells). Tap the zoom box button by the zoom controls (or press Z): write large in the panel at the bottom and it lands small in the frame on the page. End a stroke in the panel's shaded right side and the frame moves along; at the end of the line it goes to the next. Drag the frame to move it, its side to change how much it magnifies.
- **Spelling for handwriting:** *⋯ → Check spelling on this page* (or *Ask AI → Check spelling* for a selection). The AI reads your words in whatever language you write, and the misspelled ones get a red wavy line; tap it for suggestions. One puts the word there as text in a handwriting font, or choose *Ignore*. Needs the AI (Settings → AI).
- **Lesson log in any of its colours:** in *Paper → Teacher*, the dots under *Lesson log* pick plum, blue, green, pink, navy or orange.
- **Sizes you can see, and one of your own:** every tool's sizes now show how they look (the pen's stroke, a highlighter swipe, the eraser's circle, letters for text), and after its three sizes there's a fourth that's yours. Tap it to use it, and tap it again to set it: a live preview, a slider, − and +, or type a size like 12.
- **The shelf's first card is yours to choose:** it makes one thing with a tap (a notebook at first). Its ⇄ button, or *Settings → Appearance → Library*, switches it to a daftar, PDFs, a folder, a sketchbook or a whiteboard. *New* in the sidebar still has them all.
- **Fixed:** the eraser's circle stays under the pen instead of trailing behind it.
- **Fixed:** with the pen in the library, tapping a document's or folder's ⋯ opens its menu, and tapping a menu or a dialog over the shelf no longer opens what's behind it too.
- **Fixed:** hovering a tool in the side rail or top bar now keeps it highlighted (it flashed grey and then vanished).
- **Fixed:** a tool's options could open away from it right after a notebook opened.

## 0.16.1

- **Fixed:** the tools no longer shift. Your colours stay in the side rail and top bar for every tool (dimmed for tools without colours), and a tool's options always open right beside it.
- **Each pen type has its own colours and sizes:** the marker, tape, neon and the rest remember theirs (bright markers, pastel tape…), and the options show each size as a line drawn with that pen.
- **Class colours:** in the daftar setup, tap a class's colour to choose another from 15 distinct colours; the timetable uses it.
- **Timetable step** redesigned: the week in a card with today marked, lesson blocks in their class colour, hours per class and per week, and a preview of where a tap will place the class.
- **Shapes stay on the paper too:** anything past a page's edge is hidden.
- **Fixed:** a stroke that closes the tool's options now writes; only a plain tap just closes them.
- **Fixed:** an empty folder no longer shows a sheet of paper inside it.
- **Fixed:** ink stays on the paper: a stroke that runs off the edge is cut there, while you write and once it's saved. The eraser and the lasso work when you start them just off the paper, so ink already outside can be cleaned up.
- **One look for corners:** buttons, fields, menus, panels, dialogs, badges, switches (in menus too), sliders, colour swatches and the handles on a selection, the ruler and the protractor share one set of squarer corners across the app. *More colours* is a rainbow square.
- **Colour picker:** the swatches fill the width, the knobs have a dark edge so they show on white and yellow, the hue bar is easier to grab, dark swatches have a visible edge in dark mode, and hex codes work with or without #.
- **Tools in the top bar** look and work like the side rail: one strip, Select first, the same groups, and your colours with **+** at the end.
- **Your colours are shared:** a colour you add shows for every tool, in the top bar and the side rail. Colours added per tool in 0.16.0 are kept.
- **Fixed:** holding the pen still at the end of a stroke no longer turns tape into a thin line. Dashed, dotted, marker, watercolour and neon strokes keep their look when they're straightened into a line or shape.

## 0.16.0

- **Daftar setup, step by step:** school, classes, timetable, holidays and cover, one at a time, in Arabic first. Classes are added as chips; the timetable is painted on a weekly grid (pick a class, tap or drag over its hours). The same steps open from Daftar settings.
- **Six new covers:** Arabesque (an interlaced star lattice under a pointed arch), Berber rug, Botanical, Terrazzo, Sunrise and Blueprint. A daftar can now have the Zellige, Arabesque or Berber cover.
- **Rename a class** in Daftar settings and its pages, student list and lessons follow the new name.
- **Tools on the side:** the tools now sit in a rail down the left side, leaving the top bar to the notebook. Prefer them in the top bar? Settings → Appearance → Tools, or ⋯ → Tools on the side. Select comes first, and the rail and its options have squarer corners.
- **New tool icons:** clearer select, pen, highlighter, eraser, shapes, text, sticky note, ruler, laser and hand icons, with a soft tint.
- **Your colours in the rail:** add the colours you use with **+**, for each tool; tap one to write with it, hold or right-click it to remove it.

## 0.15.0

- **Sketchbook:** blank landscape pages for drawing.
- **Whiteboard:** one big dotted page that grows as you write near its edges.
- **Pen case:** every pen shown as a stroke, in trays, with a line on what each does.
- **New pens:** marker (see-through, darker where strokes cross), watercolour (soft washes that deepen as you layer them), neon (a glowing line), dashed construction lines (dashes or dots, close or wide) and masking tape (tap it to peek under it).
- **Guides** show for anything you move, not just text: its edges and centre against the page and other items.
- **Fixed:** both protractor arms can be dragged smoothly.
- **Fixed:** Escape in a table cell finishes typing instead of leaving the page.

## 0.14.0

- **Settings** shows one section at a time (Pen & touch, AI, Sync & backups, Appearance, Updates), in tidy groups.
- **Menus** have icons, switches for settings and groups; Export lists formats under *Whole notebook* and *This page*.
- **New** on the shelf offers a notebook, a daftar, PDFs or a folder in one tap.
- **New notebook** comes in two steps, cover then paper, with every design and paper shown as pictures and the result beside them.
- **Undo** right in the message when you move something to the trash; messages show what happened with an icon.
- **Empty pages** of the library (favourites, a folder, no search results) say what to do next.
- **Selection bar** is half as wide: one colour button, and duplicate, copy and *Save to my pieces* under ⋯.
- **Daftar** controls (class, new lesson, outline, menu) sit together in one group.
- **Pages** list: show only bookmarked pages.
- **Ask** opens with clear suggestions and shows which AI answers.
- **Zoom bar** fades while you write, so it doesn't cover the page.

## 0.13.0

- **Scratch out to erase:** scribble back and forth over ink with the pen and it's gone (Undo brings it back). Writing, circling and shading are never mistaken for it.
- **Finger taps:** tap with two fingers to undo, three to redo.
- **Fixed:** the eraser keeps up with the pen.
- **Fixed:** a tap next to typed text (an Arabic word, say) no longer selects it; only a tap on its letters does.
- **Fixed:** clicks on the update card no longer reach the buttons behind it.

## 0.12.0

- **Tables:** draw a rough grid and choose *Make table* to get a clean one, or *Insert → Table*. Type in the cells, write in them, drag the lines to resize, add rows and columns.
- **What's new** shows in the update card, and once more after updating (Settings → Updates → What's new).
- **My pieces** has a new look, with *Save selection* right in it.
- **Fixed:** with a pen, taps on menus, the tool drawer and buttons now reach them, instead of drawing a dot or closing the menu.

## 0.11.0

- **Maths:** select written maths and Inkleaf works it out: it writes the answer beside it, typesets it, solves equations or shows the steps.
- **Graphs:** plot functions as you'd write them (y = x² − 2x, sin x…) and edit them later.
- **My pieces:** save a selection (a diagram, a signature, a stamp) and put it on any page from Insert → My pieces.
- **Side by side:** open another page or notebook next to the one you're writing in.
- **Tidier toolbar:** one Insert menu, and the ruler sits with the drawing tools.
- **Fixed:** the Windows setup no longer leaves an update half done when a file is in use.

## 0.10.0

- **Update now:** Inkleaf downloads, checks and installs new versions itself on Windows, Linux (AppImage) and Android.
- **AI answers** appear as they're written, and can be stopped.
- **Arabic text** gets a matching Arabic face for each handwriting font.
- **Text selection** fits the letters, and handles no longer make text jump or vanish.
- **Page previews** match their paper, and the eraser shows where it rubs.
