// A frame for the selected picture: a border (one line or two, in any colour
// and thickness) or a decorative frame (a Polaroid, tape, photo corners, a
// gallery mat, a gilded frame, a postage stamp). Each tile shows your own
// picture in that frame; picking one frames it at once (undo takes it back).
// The picture keeps its size: the frame goes around it.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Inkleaf

Popup {
    id: root
    required property InkCanvas canvas
    readonly property var im: canvas.selection.image || ({})
    readonly property string current: im.frame || ""
    readonly property string currentColor: im.frameColor || ""
    readonly property real currentWidth: im.frameWidth || 3
    /// The tiles' pictures (redone when the picture, its colour or its lines change).
    property var previews: ({})
    function refresh() { previews = canvas.framePreviews("", currentWidth) }

    readonly property var styles: [
        { id: "", key: "none", label: "None" },
        { id: "line", key: "line", label: "Border" },
        { id: "double", key: "double", label: "Double line" },
        { id: "polaroid", key: "polaroid", label: "Polaroid" },
        { id: "tape", key: "tape", label: "Taped" },
        { id: "corners", key: "corners", label: "Photo corners" },
        { id: "mat", key: "mat", label: "Gallery mat" },
        { id: "ornate", key: "ornate", label: "Gilded" },
        { id: "stamp", key: "stamp", label: "Stamp" }
    ]
    /// The frames that come in colours, and the ones with lines you can thicken.
    readonly property bool colored: ["line", "double", "corners", "tape", "mat", "ornate"].indexOf(current) >= 0
    readonly property bool lined: current === "line" || current === "double"
    readonly property var swatches: current === "tape" ? ["#f2b880", "#f9d77e", "#a7d3c6", "#b9c8f0", "#f4a6b7", "#d9d4cc"]
                                  : current === "ornate" ? ["#b8924a", "#d4b26a", "#9a9a9a", "#7c4a2d", "#1c1917", "#f5f1e8"]
                                  : current === "mat" ? ["#3b2f27", "#1c1917", "#8a6b4a", "#f5f1e8", "#2f4858", "#6b1f2a"]
                                  : ["#1c1917", "#ffffff", "#b8924a", "#2563eb", "#dc2626", "#16a34a", "#db2777"]

    /// Beside the picture (`box`, in the canvas's coordinates) so it shows as it
    /// changes; under the button when there's no room beside it.
    function show(anchor, box) {
        refresh()
        const h = implicitHeight
        const b = box ? canvas.mapToItem(parent, box.x, box.y) : null
        if (b && b.x + box.width + 14 + width <= parent.width - 8) {
            x = b.x + box.width + 14
            y = Math.max(8, Math.min(parent.height - h - 8, b.y))
        } else if (b && b.x - 14 - width >= 8) {
            x = b.x - 14 - width
            y = Math.max(8, Math.min(parent.height - h - 8, b.y))
        } else {
            const p = anchor.mapToItem(parent, 0, 0)
            x = Math.max(8, Math.min(parent.width - width - 8, p.x + anchor.width / 2 - width / 2))
            y = p.y + anchor.height + 10 + h <= parent.height - 8 ? p.y + anchor.height + 10 : Math.max(8, p.y - h - 10)
        }
        open()
    }
    // Its colour and line rows come and go: it stays on screen.
    onImplicitHeightChanged: if (opened && parent) y = Math.max(8, Math.min(parent.height - implicitHeight - 8, y))
    function apply(style, color, width) {
        canvas.framePicture(style, color, width)
        Qt.callLater(refresh)
    }

    parent: Overlay.overlay
    padding: 12
    width: Math.min(3 * 96 + 2 * 6 + 2 * padding, (parent ? parent.width : 400) - 16)
    modal: true
    dim: false
    Overlay.modal: Item {}
    closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside
    enter: Transition {
        NumberAnimation { property: "opacity"; from: 0; to: 1; duration: 120 }
        NumberAnimation { property: "scale"; from: 0.96; to: 1; duration: 140; easing.type: Easing.OutCubic }
    }
    exit: Transition { NumberAnimation { property: "opacity"; from: 1; to: 0; duration: 90 } }
    background: Item {
        Shadow { anchors.fill: parent; radius: Theme.radiusLg; level: 3 }
        Rectangle { antialiasing: true; anchors.fill: parent; radius: Theme.radiusLg; color: Theme.surface; border.color: Theme.border }
    }
    ColorPopover { id: colorPop }

    contentItem: ColumnLayout {
        spacing: 10
        Label { text: "Frame"; font.pixelSize: 13; font.weight: Font.DemiBold; color: Theme.text }
        GridLayout {
            columns: 3
            columnSpacing: 6
            rowSpacing: 6
            Repeater {
                model: root.styles
                delegate: AbstractButton {
                    id: t
                    required property var modelData
                    readonly property bool on: root.current === modelData.id
                    Layout.fillWidth: true
                    implicitWidth: 96
                    implicitHeight: 100
                    hoverEnabled: true
                    onClicked: root.apply(modelData.id, "", root.currentWidth)
                    scale: pressed ? 0.95 : 1
                    Behavior on scale { NumberAnimation { duration: 90 } }
                    background: Rectangle {
                        antialiasing: true
                        radius: Theme.radius
                        color: t.on ? Theme.accentSoft : t.hovered ? Theme.surface2 : "transparent"
                        border.width: t.on ? 1.5 : 0
                        border.color: Theme.accent
                    }
                    contentItem: ColumnLayout {
                        spacing: 2
                        Image {
                            Layout.alignment: Qt.AlignHCenter
                            Layout.preferredWidth: 72; Layout.preferredHeight: 72
                            sourceSize: Qt.size(144, 144)
                            asynchronous: true
                            cache: false
                            source: root.previews[t.modelData.key] || ""
                        }
                        Label {
                            Layout.alignment: Qt.AlignHCenter
                            text: t.modelData.label
                            font.pixelSize: 12
                            font.weight: t.on ? Font.DemiBold : Font.Normal
                            color: t.on ? Theme.accent : Theme.text
                        }
                    }
                }
            }
        }
        // Its colour.
        RowLayout {
            visible: root.colored
            spacing: 6
            Label { text: "Colour"; font.pixelSize: 12; color: Theme.muted; Layout.preferredWidth: 58 }
            Repeater {
                model: root.swatches
                delegate: AbstractButton {
                    id: sw
                    required property string modelData
                    readonly property bool on: root.currentColor.toLowerCase() === modelData.toLowerCase()
                    implicitWidth: 24; implicitHeight: 24
                    hoverEnabled: true
                    onClicked: root.apply(root.current, modelData, root.currentWidth)
                    contentItem: Item {
                        Rectangle { antialiasing: true; anchors.centerIn: parent; width: 24; height: 24; radius: Theme.swatchRadius(24); color: "transparent"; border.width: 2; border.color: Theme.accent; visible: sw.on }
                        Rectangle { antialiasing: true; anchors.centerIn: parent; width: sw.on ? 16 : 18; height: width; radius: Theme.swatchRadius(width); color: sw.modelData; border.width: 1; border.color: Theme.dark ? Qt.rgba(1, 1, 1, 0.2) : Qt.rgba(0, 0, 0, 0.16); scale: sw.hovered ? 1.1 : 1 }
                    }
                }
            }
            AbstractButton {
                id: more
                implicitWidth: 24; implicitHeight: 24
                hoverEnabled: true
                ToolTip.visible: hovered
                ToolTip.delay: 500
                ToolTip.text: "Any colour"
                onClicked: colorPop.show(more, root.swatches, root.currentColor, c => root.apply(root.current, c, root.currentWidth))
                contentItem: Image { anchors.centerIn: parent; width: 18; height: 18; sourceSize: Qt.size(36, 36); source: Theme.rainbow(true) }
            }
        }
        // How thick its lines are.
        RowLayout {
            visible: root.lined
            spacing: 6
            Label { text: "Lines"; font.pixelSize: 12; color: Theme.muted; Layout.preferredWidth: 58 }
            Segmented {
                Layout.fillWidth: true
                options: [{ value: 1.5, label: "Thin" }, { value: 3, label: "Medium" }, { value: 6, label: "Thick" }, { value: 10, label: "Bold" }]
                value: root.currentWidth
                onPicked: v => root.apply(root.current, root.currentColor, v)
            }
        }
    }
}
