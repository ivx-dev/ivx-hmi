import QtQuick          // the colour type; its items are Q's, as in every element
import QtQuick as Q

// Any text of the catalog, never markup. On a picture it is light with a dark edge, by day and night alike (the owner, 28 and 29
// December 2026), as on Live's cards (live-look.js); on a ground of the car's own it has its `_ink`, a role of the mode's palette.
// What begins with _ is the catalog's own, not a plugin's to set (scripts/plugin-interface).
Q.Text {
    // Whether a picture is under it: the nearest item around it that has `_pictured` says so. Frame.qml does, and what has a fill of its own says no.
    property bool _pictured: {
        for (let around = parent; around; around = around.parent)
            if (around._pictured !== undefined) return around._pictured
        return false
    }
    property color _ink: Look.text
    property color _light: Look.accentText       // its ink on a picture
    textFormat: Q.Text.PlainText
    color: _pictured ? _light : _ink
    style: _pictured ? Q.Text.Outline : Q.Text.Raised
    styleColor: _pictured ? Look.night.shadow : Look.shadow
}
