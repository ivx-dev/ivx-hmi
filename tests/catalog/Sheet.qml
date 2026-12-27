import QtQml
import IVX.Catalog

// Every element once, and what it said last.
Content {
    id: sheet
    property string last
    property string frames      // a stand-in bridge's frame socket (FrameSource.h)
    line: "Everything"

    Controls {
        Button { icon: "previous"; ghost: true; enabled: false }
        Button { icon: "pause" }
        Button { icon: "next"; ghost: true }
    }
    Controls {  // the phone's signs
        Button { icon: "handset" }
        Button { icon: "hang_up" }
        Button { icon: "microphone" }
        Button { icon: "microphone_off"; ghost: true }
        Button { icon: "keypad"; ghost: true }
    }
    Trouble { objectName: "trouble"; text: "No sound from a station with a long name · choose another, and more than fits in the line" }
    Heading { objectName: "heading"; text: "A <b>heading</b>" }
    Row {
        label: "Buttons"
        Button { objectName: "button"; text: "Save"; onPressed: sheet.last = "button" }
        Button { objectName: "ghost"; text: "Read now"; ghost: true; onPressed: sheet.last = "ghost" }
        Button { objectName: "icon"; icon: "play"; onPressed: sheet.last = "icon" }
        Button { objectName: "busy"; text: "Saving"; busy: true; onPressed: sheet.last = "busy" }
        Button { objectName: "off"; text: "Off"; enabled: false; onPressed: sheet.last = "off" }
    }
    Row {
        label: "On or off"
        Switch { objectName: "switch"; onToggled: on => sheet.last = "switch " + on }
        Toggle { objectName: "toggle"; on: true; onToggled: on => sheet.last = "toggle " + on }
        Text { text: "words beside a control, which are long enough to need the rest of the line" }
    }
    Row {
        label: "Volume"
        Slider { objectName: "slider"; from: 0; to: 10; step: 2; value: 4; unit: "km"; onMoved: value => sheet.last = "slider " + value }
    }
    Row {
        label: "One of a few"
        Choice { objectName: "choice"; options: ["low", {key: "high", text: "High"}]; value: "low"; onChosen: key => sheet.last = "choice " + key }
    }
    Row {
        label: "Address"
        Field { objectName: "field"; value: "https://a.example"; kind: "url"; onChanged: value => sheet.last = "field " + value }
        Pill { text: "ok"; tone: "good" }
        Pill { text: "slow"; tone: "warn" }
    }
    Note { text: "A note says what something does." }
    Warn { text: "A warning says what is wrong, and what to do." }
    Empty { text: "Nothing yet." }
    List {
        objectName: "list"
        items: [{key: "a", name: "Breakfast", time: "08:00", words: "at home", mark: "now", on: true}, {key: "b", name: "Work", time: "09:30", words: "late", warn: true}]
        onChosen: key => sheet.last = "list " + key
    }
    List {
        objectName: "tiles"
        tiles: true
        items: ["One", "Two", "Three", "Four"].map(n => ({key: n, name: n, words: "a tile"}))
        onChosen: key => sheet.last = "tiles " + key
    }
    Image { objectName: "image"; from: "data:image/svg+xml;utf8,<svg xmlns='http://www.w3.org/2000/svg' width='60' height='30'><rect width='60' height='30' fill='teal'/></svg>" }
    Image { objectName: "outside"; from: "https://a.example/picture.png" }
    Beside {
        objectName: "beside"
        share: 0.25
        first: [Heading { objectName: "left"; text: "Left" }, Note { text: "under it" }]
        Heading { objectName: "long"; maximumLineCount: 3; text: "A heading that is longer than its column is wide, and is not cut because it may have three lines" }
        Text { objectName: "right"; text: "What is open of it, in words that are long enough to need the rest of the line and to go on in the next one" }
        Button { objectName: "besideButton"; text: "Open"; onPressed: sheet.last = "beside" }
    }
    Code { objectName: "code"; rows: ["1010", "0101", "1100", "0011"] }
    Projection { objectName: "projection"; width: parent.width; socket: sheet.frames; generation: 1 }
}
