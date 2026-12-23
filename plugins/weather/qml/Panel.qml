import QtQuick

// Plain, until IVX's common frame and controls are there: the words and one question.
Item {
    id: panel
    required property QtObject model
    readonly property var weather: model.state ?? ({})
    readonly property bool off: weather.phase === "off"

    Column {
        anchors.fill: parent
        anchors.margins: 16
        spacing: 8
        Text {
            objectName: "weather.title"
            color: "white"
            font.pixelSize: 24
            text: !panel.model.available ? panel.model.link
                : panel.weather.celsius === undefined ? "Weather"
                : Math.round(panel.weather.celsius) + " °C" + (panel.weather.words ? ", " + panel.weather.words : "")
        }
        Text {
            objectName: "weather.status"
            width: parent.width
            wrapMode: Text.WordWrap
            color: "white"
            text: ({off: "For the forecast, the car's area (about 11 km wide, not the exact place) goes to the Norwegian Meteorological Institute. May it? The answer is kept, for everyone in this car.",
                    noPlace: "The car does not know where it is.",
                    loading: "Asking for the forecast.",
                    ready: "Today " + Math.round(panel.weather.low) + " to " + Math.round(panel.weather.high) + " °C",
                    unreachable: "The weather service does not answer."})[panel.weather.phase] ?? ""
        }
        Rectangle {
            objectName: "weather.play"
            width: 200
            height: 56
            radius: 28
            color: "#33ffffff"
            Text {
                objectName: "weather.answer"
                anchors.centerIn: parent
                color: "white"
                text: panel.off ? "Yes, send the area" : "No longer send it"
            }
            MouseArea {
                anchors.fill: parent
                enabled: panel.model.available
                onClicked: panel.model.call("settings_set", {send_area: panel.off})
            }
        }
        Text {
            objectName: "weather.place"
            visible: panel.weather.standIn === true
            color: "#ffcc66"
            text: visible ? "Not the car's place: a stand-in for tests" : ""
        }
        Text {
            color: "#a6ffffff"
            font.pixelSize: 12
            text: "Data: MET Norway, CC BY 4.0"
        }
    }
}
