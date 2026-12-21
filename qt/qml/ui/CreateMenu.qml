// The "New" menu: what can be created, each with a line saying what it is.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Inkleaf

Popup {
    id: root
    /// [{ id, icon, title, sub, key?, tint?, group?, action }]: a line between
    /// one group and the next.
    property var options: []
    parent: Overlay.overlay
    width: 340
    padding: 6
    focus: true
    // Modal without dimming: a press outside only closes it (it doesn't draw on the
    // page or reopen it from its button), as in the web app.
    modal: true
    dim: false
    Overlay.modal: Item {}
    closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside

    function breaksAt(i, list) { return i > 0 && (list[i].group || "") !== (list[i - 1].group || "") }
    function show(anchor, list) {
        options = list
        const p = anchor.mapToItem(parent, 0, 0)
        const h = list.length * 60 + list.filter((o, i) => i > 0 && breaksAt(i, list)).length * 9 + 12
        const below = p.y + anchor.height + 8 + h < parent.height
        x = Math.max(8, Math.min(parent.width - width - 8, p.x))
        y = below ? p.y + anchor.height + 8 : Math.max(8, p.y - 8 - h)
        open()
    }

    enter: Transition {
        NumberAnimation { property: "opacity"; from: 0; to: 1; duration: 120 }
        NumberAnimation { property: "scale"; from: 0.96; to: 1; duration: 150; easing.type: Easing.OutCubic }
    }
    exit: Transition { NumberAnimation { property: "opacity"; to: 0; duration: 80 } }
    background: Item {
        Shadow { anchors.fill: parent; radius: Theme.radiusLg; level: 3 }
        Rectangle { antialiasing: true; anchors.fill: parent; radius: Theme.radiusLg; color: Theme.surface; border.color: Theme.border }
    }
    contentItem: ColumnLayout {
        spacing: 0
        Repeater {
            model: root.options
            delegate: ColumnLayout {
                id: entry
                required property var modelData
                required property int index
                Layout.fillWidth: true
                spacing: 0
                Rectangle {
                    visible: root.breaksAt(entry.index, root.options)
                    Layout.fillWidth: true
                    Layout.leftMargin: 10
                    Layout.rightMargin: 10
                    Layout.topMargin: 4
                    Layout.bottomMargin: 4
                    implicitHeight: 1
                    color: Theme.border
                }
                CreateItem {
                    Layout.fillWidth: true
                    option: entry.modelData
                    focus: entry.index === 0
                    Keys.onDownPressed: nextItemInFocusChain().forceActiveFocus()
                    Keys.onUpPressed: nextItemInFocusChain(false).forceActiveFocus()
                    onClicked: {
                        root.close()
                        Qt.callLater(entry.modelData.action)
                    }
                }
            }
        }
    }
}
