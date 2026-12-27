pragma Singleton
import QtQuick

// The System UI's colours and sizes. `px` is the one scale from Nina Live's page (nina-kiosk ha-ui/www/nina/side.html) to the car's
// screen: every size is written as it is there.
//
// The colours are Solarized's, its sixteen values as they are, in two palettes behind named roles (ivx-docs IVX-HMI-DAY v0.1 §3):
// `night` is Solarized dark, `day` Solarized light. `mode` ("day" or "night") chooses; the System UI's Appearance sets it
// (Appearance.h). A change fades in 0.6 s, at once with `reducedMotion`. No colour is written anywhere else in the System UI's QML
// (tests/theme/theme_test.py), and IVI Core's catalog (Look.qml) and the pages (ivx.js) have the same values.
//   background, surface, line   the ground; a tab, a button's fill, a card's line (Solarized base03/base02, base3/base2)
//   text, muted                 primary and secondary text (base1, base0; base02, base01): muted only on the background
//   accent, accentText          orange, and what is written on it (base3, at 17 px semibold or larger: 4.27:1)
//   link                        blue: a route, a link
//   yellow … green              Solarized's eight accents, as the colours of things: never the only sign of anything
//   Nina's orb keeps her own colours in both (her pictures do too).
//
// Solarized (https://ethanschoonover.com/solarized, github.com/altercation/solarized):
// Copyright (c) 2011 Ethan Schoonover
//
// Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files
// (the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy, modify,
// merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is
// furnished to do so, subject to the following conditions:
//
// The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.
//
// THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES
// OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE
// LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN
// CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.
QtObject {
    id: theme
    property string mode: "night"
    property bool reducedMotion: false

    // Solarized dark.
    readonly property QtObject night: QtObject {
        readonly property color background: "#002b36"      // base03
        readonly property color surface: "#073642"         // base02
        readonly property color line: "#073642"            // base02
        readonly property color text: "#93a1a1"            // base1, 5.6:1 on the background
        readonly property color muted: "#839496"           // base0, 4.75:1
        readonly property color accent: "#cb4b16"          // orange
        readonly property color accentText: "#fdf6e3"      // base3
        readonly property color link: "#268bd2"            // blue
        readonly property color yellow: "#b58900"
        readonly property color orange: "#cb4b16"
        readonly property color red: "#dc322f"
        readonly property color magenta: "#d33682"
        readonly property color violet: "#6c71c4"
        readonly property color blue: "#268bd2"
        readonly property color cyan: "#2aa198"
        readonly property color green: "#859900"
        readonly property color clear: "#00002b36"         // the background, not seen: where a fade ends, or nothing is drawn
        readonly property color accentFaint: "#24cb4b16"   // a launcher open into its views
        readonly property color accentLine: "#99cb4b16"    // the line after the title of those views
        readonly property color mark: "#f2cb4b16"          // the outline where the dial stands
        readonly property color scrim: "#d9073642"         // under the arrows, over whatever is there
        readonly property color bar: "#80586e75"           // a scrollbar (base01)
        readonly property color orbGlow: "#ffd9a8"         // Nina's orb, hers in both
        readonly property color orbDeep: "#c96f2e"
        readonly property color orbAsleepGlow: "#7d7974"
        readonly property color orbAsleepDeep: "#4d433c"
        readonly property color orbRing: "#59c96f2e"
        readonly property color orbSpeaking: "#40c96f2e"
    }
    // Solarized light, its primary text one step stronger than Solarized's body tone (base00 is 4.1:1 in sunlight: too faint).
    readonly property QtObject day: QtObject {
        readonly property color background: "#fdf6e3"      // base3
        readonly property color surface: "#eee8d5"         // base2
        readonly property color line: "#eee8d5"            // base2
        readonly property color text: "#073642"            // base02, 12:1
        readonly property color muted: "#586e75"           // base01, 5.0:1
        readonly property color accent: "#cb4b16"
        readonly property color accentText: "#fdf6e3"
        readonly property color link: "#268bd2"
        readonly property color yellow: "#b58900"
        readonly property color orange: "#cb4b16"
        readonly property color red: "#dc322f"
        readonly property color magenta: "#d33682"
        readonly property color violet: "#6c71c4"
        readonly property color blue: "#268bd2"
        readonly property color cyan: "#2aa198"
        readonly property color green: "#859900"
        readonly property color clear: "#00fdf6e3"
        readonly property color accentFaint: "#24cb4b16"
        readonly property color accentLine: "#99cb4b16"
        readonly property color mark: "#f2cb4b16"
        readonly property color scrim: "#d9eee8d5"
        readonly property color bar: "#8093a1a1"           // base1
        readonly property color orbGlow: "#ffd9a8"
        readonly property color orbDeep: "#c96f2e"
        readonly property color orbAsleepGlow: "#7d7974"
        readonly property color orbAsleepDeep: "#4d433c"
        readonly property color orbRing: "#59c96f2e"
        readonly property color orbSpeaking: "#40c96f2e"
    }

    // 0 is day, 1 night; between the two only while a change fades.
    property real dark: 1
    readonly property NumberAnimation fade: NumberAnimation { target: theme; property: "dark"; duration: 600; easing.type: Easing.InOutQuad }
    onModeChanged: {
        fade.stop()
        fade.to = mode === "day" ? 0 : 1
        if (reducedMotion) dark = fade.to
        else fade.start()
    }
    function pick(day: color, night: color): color {
        if (dark <= 0) return day
        if (dark >= 1) return night
        return Qt.rgba(day.r + (night.r - day.r) * dark, day.g + (night.g - day.g) * dark, day.b + (night.b - day.b) * dark, day.a + (night.a - day.a) * dark)
    }
    readonly property color background: pick(day.background, night.background)
    readonly property color surface: pick(day.surface, night.surface)
    readonly property color line: pick(day.line, night.line)
    readonly property color text: pick(day.text, night.text)
    readonly property color muted: pick(day.muted, night.muted)
    readonly property color accent: pick(day.accent, night.accent)
    readonly property color accentText: pick(day.accentText, night.accentText)
    readonly property color link: pick(day.link, night.link)
    readonly property color yellow: pick(day.yellow, night.yellow)
    readonly property color orange: pick(day.orange, night.orange)
    readonly property color red: pick(day.red, night.red)
    readonly property color magenta: pick(day.magenta, night.magenta)
    readonly property color violet: pick(day.violet, night.violet)
    readonly property color blue: pick(day.blue, night.blue)
    readonly property color cyan: pick(day.cyan, night.cyan)
    readonly property color green: pick(day.green, night.green)
    readonly property color clear: pick(day.clear, night.clear)
    readonly property color accentFaint: pick(day.accentFaint, night.accentFaint)
    readonly property color accentLine: pick(day.accentLine, night.accentLine)
    readonly property color mark: pick(day.mark, night.mark)
    readonly property color scrim: pick(day.scrim, night.scrim)
    readonly property color bar: pick(day.bar, night.bar)
    readonly property color orbGlow: pick(day.orbGlow, night.orbGlow)
    readonly property color orbDeep: pick(day.orbDeep, night.orbDeep)
    readonly property color orbAsleepGlow: pick(day.orbAsleepGlow, night.orbAsleepGlow)
    readonly property color orbAsleepDeep: pick(day.orbAsleepDeep, night.orbAsleepDeep)
    readonly property color orbRing: pick(day.orbRing, night.orbRing)
    readonly property color orbSpeaking: pick(day.orbSpeaking, night.orbSpeaking)

    readonly property real scale: 1.25
    readonly property int gap: px(8)
    function px(size: real): int { return Math.round(size * scale) }
}
