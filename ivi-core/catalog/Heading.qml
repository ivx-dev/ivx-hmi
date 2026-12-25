import QtQuick as Q

// What it is about, in one line; a view that says maximumLineCount has it in as many.
Text {
    font.pixelSize: Look.px(17.6)
    font.weight: Q.Font.DemiBold
    maximumLineCount: 1
    wrapMode: maximumLineCount > 1 ? Q.Text.WordWrap : Q.Text.NoWrap
}
