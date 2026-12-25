import QtQuick

// Names come from other PCs, so text is never read as formatting.
Text {
    color: Theme.text
    font.family: Theme.body
    font.pixelSize: 24
    textFormat: Text.PlainText
    elide: Text.ElideRight
}
