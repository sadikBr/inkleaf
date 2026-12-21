// The app's mark inside the app: the leaf i (branding/make_icons.py, the same
// paths), on the theme's accent, so it goes with the chosen colours. (The app
// icon itself stays dark ink with a cream i, whatever the theme.)
import QtQuick
import QtQuick.Layouts
import QtQuick.Window
import Inkleaf

Image {
    id: root
    property int size: 30
    width: size
    height: size
    Layout.preferredWidth: size
    Layout.preferredHeight: size
    readonly property real dpr: Screen.devicePixelRatio > 0 ? Screen.devicePixelRatio : 1
    sourceSize: Qt.size(Math.ceil(size * dpr), Math.ceil(size * dpr))
    smooth: true
    function hex(c) { return Qt.color(c).toString().slice(0, 7) }
    source: {
        const top = hex(Theme.mix(Theme.accent, "#ffffff", 0.12)), bottom = hex(Theme.mix(Theme.accent, "#000000", 0.18))
        const fg = hex(Theme.accentContrast), vein = hex(Theme.accent)
        const svg = '<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 1024 1024" width="128" height="128">'
            + '<defs><linearGradient id="t" x1="0.2" y1="0" x2="0.8" y2="1"><stop offset="0" stop-color="' + top + '"/><stop offset="1" stop-color="' + bottom + '"/></linearGradient></defs>'
            + '<rect x="48" y="48" width="928" height="928" rx="224" fill="url(#t)"/>'
            + '<g transform="translate(512 516) scale(1.08) translate(-515 -501)">'
            + '<path d="M394 560 C440 512 482 470 512 462 C524 560 506 660 500 716 C494 782 562 790 628 734" fill="none" stroke="' + fg + '" stroke-width="74" stroke-linecap="round" stroke-linejoin="round"/>'
            + '<g transform="translate(548,304) rotate(38)"><path d="M0,-112 C76,-66 86,38 0,98 C-86,38 -76,-66 0,-112 Z" fill="' + fg + '"/>'
            + '<path d="M0,-76 C5,-24 4,28 0,72" fill="none" stroke="' + vein + '" stroke-width="15" stroke-linecap="round"/></g></g></svg>'
        return "data:image/svg+xml;utf8," + encodeURIComponent(svg)
    }
}
