import QtQuick as Q

// Any text of the catalog: white with Live's shadow, so that it can be read on a picture; never markup.
Q.Text {
    textFormat: Q.Text.PlainText
    color: Look.text
    style: Q.Text.Raised
    styleColor: Look.shadow
}
