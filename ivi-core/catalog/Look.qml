pragma Singleton
import QtQuick

// Nina Live's look, with her own numbers: nina-kiosk ha-ui/www/nina, nina-ui.js (CSS), nina-domain-card.js (css)
// and side.html. A size here or in an element is Live's, in her pixels, through px(). Only the catalog reads it.
//
// Its colours are roles, in two palettes of Solarized's values (ivx-docs IVX-HMI-DAY v0.1 §3, as the System UI's Theme.qml): `mode`
// "night" is Solarized dark, "day" Solarized light. IVI Core sets `mode` in each plugin's engine (Registry::setMode), as the shell
// says; nothing here decides it. Live's words for where each role is used stay beside it. Solarized: Copyright (c) 2011 Ethan
// Schoonover, MIT License (the notice in system-ui/qml/Theme.qml and in NOTICE).
QtObject {
    property real scale: 1.25                   // all of Live's sizes in the car, a finger's; the one place for it
    function px(live) { return Math.round(live * scale) }
    property string mode: "night"
    readonly property QtObject palette: mode === "day" ? day : night

    readonly property QtObject night: QtObject {
        readonly property color ground: "#002b36"           // ha-card: base03
        readonly property color accent: "#cb4b16"           // orange
        readonly property color accentText: "#fdf6e3"       // words on it: base3, 4.27:1 (Button's are 16 of Live's px, 20 here)
        readonly property color play: "#cb4b16"             // .mbtns .play
        readonly property color pressed: "#dc322f"          // red
        readonly property color text: "#93a1a1"             // base1, 5.6:1 on the ground
        readonly property color shadow: "#a6002b36"         // ha-card *, text-shadow: the ground at .65, so that words read on a picture
        readonly property color second: "#839496"           // .sub, .row label, .what div: base0, 4.75:1
        readonly property color note: "#839496"             // .note, .item .when
        readonly property color warn: "#b58900"             // .warn: yellow, 4.7:1
        readonly property color trouble: "#dc322f"          // .rwarn: red, under words of accentText (4.29:1, semibold)
        readonly property color good: "#859900"             // .pill.ok: green
        readonly property color goodText: "#002b36"         // words on it: base03, 4.7:1
        readonly property color disc: "#cc073642"           // .icon, .fold: base02
        readonly property color quiet: "#073642"            // .mbtns button, button.ghost: base02
        readonly property color field: "#073642"            // input
        readonly property color line: "#586e75"             // input's border, a switch that is off: base01
        readonly property color faint: "#073642"            // .item's border
        readonly property color pill: "#073642"             // .pill, the scrollbar
        readonly property color tile: "#9e002b36"           // .stations .st: the ground at .62
        readonly property color tileLine: "#586e75"
        readonly property color tileOn: "#d9cb4b16"
        readonly property color cardLine: "#073642"         // a card's line: base02
        readonly property color clear: "#00002b36"          // the ground, not seen: where a fade begins (Fade.qml), or nothing is drawn
        readonly property color codeLight: "#ffffff"        // a code to scan: dark on light in either, for any camera
        readonly property color codeDark: "#000000"
        // The veils over a picture (Frame.qml): the ground at .72 at the top, .18 below it, .12 in the middle, as Live's; a form .86, .55, .35
        readonly property color veilTop: "#b8002b36"
        readonly property color veilUpper: "#2e002b36"
        readonly property color veilMiddle: "#1f002b36"
        readonly property color formTop: "#db002b36"
        readonly property color formMiddle: "#8c002b36"
        readonly property color formBottom: "#59002b36"
    }
    readonly property QtObject day: QtObject {
        readonly property color ground: "#fdf6e3"           // base3
        readonly property color accent: "#cb4b16"
        readonly property color accentText: "#fdf6e3"
        readonly property color play: "#cb4b16"
        readonly property color pressed: "#dc322f"
        readonly property color text: "#073642"             // base02, 12:1
        readonly property color shadow: "#a6fdf6e3"
        readonly property color second: "#586e75"           // base01, 5.0:1
        readonly property color note: "#586e75"
        readonly property color warn: "#cb4b16"             // orange, 4.27:1
        readonly property color trouble: "#dc322f"
        readonly property color good: "#859900"
        readonly property color goodText: "#002b36"
        readonly property color disc: "#cceee8d5"           // base2
        readonly property color quiet: "#eee8d5"
        readonly property color field: "#eee8d5"
        readonly property color line: "#93a1a1"             // base1
        readonly property color faint: "#eee8d5"
        readonly property color pill: "#eee8d5"
        readonly property color tile: "#9efdf6e3"
        readonly property color tileLine: "#93a1a1"
        readonly property color tileOn: "#d9cb4b16"
        readonly property color cardLine: "#eee8d5"
        readonly property color clear: "#00fdf6e3"
        readonly property color codeLight: "#ffffff"
        readonly property color codeDark: "#000000"
        // dark words on a light veil: the picture is seen less, so that they read on its dark parts too (4.5:1 over black)
        readonly property color veilTop: "#e0fdf6e3"
        readonly property color veilUpper: "#b3fdf6e3"
        readonly property color veilMiddle: "#a3fdf6e3"
        readonly property color formTop: "#ebfdf6e3"
        readonly property color formMiddle: "#ccfdf6e3"
        readonly property color formBottom: "#b8fdf6e3"
    }

    readonly property color ground: palette.ground
    readonly property color accent: palette.accent
    readonly property color accentText: palette.accentText
    readonly property color play: palette.play
    readonly property color pressed: palette.pressed
    readonly property color text: palette.text
    readonly property color shadow: palette.shadow
    readonly property color second: palette.second
    readonly property color note: palette.note
    readonly property color warn: palette.warn
    readonly property color trouble: palette.trouble
    readonly property color good: palette.good
    readonly property color goodText: palette.goodText
    readonly property color disc: palette.disc
    readonly property color quiet: palette.quiet
    readonly property color field: palette.field
    readonly property color line: palette.line
    readonly property color faint: palette.faint
    readonly property color pill: palette.pill
    readonly property color tile: palette.tile
    readonly property color tileLine: palette.tileLine
    readonly property color tileOn: palette.tileOn
    readonly property color cardLine: palette.cardLine
    readonly property color clear: palette.clear
    readonly property color codeLight: palette.codeLight
    readonly property color codeDark: palette.codeDark
    readonly property color veilTop: palette.veilTop
    readonly property color veilUpper: palette.veilUpper
    readonly property color veilMiddle: palette.veilMiddle
    readonly property color formTop: palette.formTop
    readonly property color formMiddle: palette.formMiddle
    readonly property color formBottom: palette.formBottom
    // The frame of a small card on Home, as Climate's own has it: not through px(), so that all of them are the same.
    readonly property real cardRadius: 14
    readonly property real off: 0.5         // what cannot be pressed
}
