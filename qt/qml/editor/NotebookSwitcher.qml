// The notebook's title, tapped (Editor.qml): rename it, or go straight to
// another notebook in the same folder (without going back to the library).
// In the library's order (its Sort), this one marked.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Inkleaf

Popup {
    id: root
    required property string notebookId
    signal renameRequested()
    /// Another notebook picked (unlocked already, if it has a password).
    signal openRequested(string id, string title)
    signal notify(string message, bool error)

    /// The folder's name ("Documents" for the top level).
    property string place: ""
    property var notebooks: []
    property int menuWidth: 300

    parent: Overlay.overlay
    padding: 6
    focus: true
    modal: true
    dim: false
    Overlay.modal: Item {}
    closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside

    Prefs {
        id: prefs
        category: "library"
        property string sort: "recent"
    }
    FormDialog { id: ask }

    function show(anchor) {
        let lib = { folders: [], notebooks: [] }
        try { lib = InkleafCore.call("library") } catch (e) { root.notify(String(e.message || e), true) }
        const me = lib.notebooks.find(n => n.id === root.notebookId)
        const folder = me && me.folderId ? lib.folders.find(f => f.id === me.folderId) : null
        // (As the library shows it: in a folder that isn't listed, at the top level.)
        const shown = new Set(lib.folders.map(f => f.id))
        const here = n => folder ? n.folderId === folder.id : !n.folderId || !shown.has(n.folderId)
        const list = lib.notebooks.filter(here)
        if (prefs.sort === "name") list.sort((a, b) => a.title.localeCompare(b.title))
        else if (prefs.sort === "created") list.sort((a, b) => b.createdAt - a.createdAt)
        else list.sort((a, b) => b.updatedAt - a.updatedAt)
        place = folder ? folder.name : "Documents"
        notebooks = list
        const rows = 38 + 9 + 28 + list.length * 48 + 12
        const room = parent.height - 16
        height = Math.min(rows, Math.max(240, room * 0.7))
        if (Theme.phone) {
            // A sheet across the bottom of the screen, by your thumb (as menus are).
            menuWidth = parent.width - 16
            x = 8
            y = Math.max(8, parent.height - height - 12)
        } else {
            menuWidth = 300
            const p = anchor.mapToItem(parent, 0, 0)
            x = Math.max(8, Math.min(parent.width - menuWidth - 8, p.x))
            y = Math.min(p.y + anchor.height + 6, parent.height - height - 8)
        }
        open()
        Qt.callLater(() => { const i = list.findIndex(n => n.id === root.notebookId); if (i >= 0) picks.positionViewAtIndex(i, ListView.Contain) })
    }
    function pick(n) {
        close()
        if (n.id === root.notebookId) return
        if (!n.locked || n.unlocked) return root.openRequested(n.id, n.title)
        ask.ask("Unlock “" + n.title + "”", [{ name: "password", label: "Password", type: "password", value: "" }], "Unlock", () => root.openRequested(n.id, n.title), {
            message: "This notebook is password protected.",
            validate: v => {
                if (!v.password) return "Enter the password."
                try { InkleafCore.call("unlock", { kind: "notebook", id: n.id, password: v.password }) }
                catch (e) { return String(e.message || e) }
                return ""
            }
        })
    }

    enter: Transition {
        NumberAnimation { property: "opacity"; from: 0; to: 1; duration: 110 }
        NumberAnimation { property: "scale"; from: 0.96; to: 1; duration: 140; easing.type: Easing.OutCubic }
    }
    exit: Transition { NumberAnimation { property: "opacity"; to: 0; duration: 80 } }

    background: Item {
        implicitWidth: root.menuWidth
        Shadow { anchors.fill: parent; radius: Theme.radiusLg; level: 3 }
        Rectangle { antialiasing: true; anchors.fill: parent; radius: Theme.radiusLg; color: Theme.surface; border.color: Theme.border }
    }

    contentItem: ColumnLayout {
        spacing: 0
        AbstractButton {
            id: rename
            Layout.fillWidth: true
            implicitHeight: 38
            hoverEnabled: true
            onClicked: { root.close(); Qt.callLater(root.renameRequested) }
            background: Rectangle { antialiasing: true; radius: Theme.radius; color: rename.hovered || rename.visualFocus ? Theme.surface2 : "transparent" }
            contentItem: RowLayout {
                spacing: 10
                Item { implicitWidth: 2 }
                Icon { name: "pen"; size: 18; color: Theme.muted }
                Label { text: "Rename…"; color: Theme.text; font.pixelSize: 14; Layout.fillWidth: true }
            }
        }
        Rectangle { Layout.fillWidth: true; Layout.topMargin: 4; Layout.bottomMargin: 4; implicitHeight: 1; color: Theme.border }
        Label {
            Layout.fillWidth: true
            Layout.preferredHeight: 28
            leftPadding: 12
            verticalAlignment: Text.AlignBottom
            bottomPadding: 4
            text: ("In " + root.place).toUpperCase()
            elide: Text.ElideRight
            font.pixelSize: 11; font.weight: Font.Bold; font.letterSpacing: 0.6
            color: Theme.muted
        }
        ListView {
            id: picks
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            model: root.notebooks
            boundsBehavior: Flickable.StopAtBounds
            ScrollBar.vertical: ScrollBar {}
            delegate: AbstractButton {
                id: row
                required property var modelData
                readonly property bool mine: modelData.id === root.notebookId
                readonly property bool shut: !!modelData.locked && !modelData.unlocked
                width: ListView.view.width
                implicitHeight: 48
                hoverEnabled: true
                onClicked: root.pick(modelData)
                background: Rectangle { antialiasing: true; radius: Theme.radius; color: row.mine ? Theme.accentSoft : row.hovered ? Theme.surface2 : "transparent" }
                contentItem: RowLayout {
                    spacing: 10
                    Item { implicitWidth: 2 }
                    // The cover's colour.
                    Rectangle { antialiasing: true; implicitWidth: 18; implicitHeight: 24; radius: 3; color: row.modelData.coverColor || Theme.accent }
                    ColumnLayout {
                        spacing: 1
                        Layout.fillWidth: true
                        Label { text: "\u200E" + row.modelData.title; color: row.mine ? Theme.accent : Theme.text; font.pixelSize: 14; font.weight: row.mine ? Font.DemiBold : Font.Normal; elide: Text.ElideRight; Layout.fillWidth: true }
                        Label {
                            text: row.mine ? "Open now" : (row.modelData.pageCount + (row.modelData.pageCount === 1 ? " page" : " pages"))
                            color: Theme.muted; font.pixelSize: 12; elide: Text.ElideRight; Layout.fillWidth: true
                        }
                    }
                    Icon { visible: row.shut; name: "lock"; size: 16; color: Theme.muted }
                    Icon { visible: row.mine; name: "check"; size: 16; color: Theme.accent }
                    Item { implicitWidth: 4 }
                }
            }
        }
    }
}
