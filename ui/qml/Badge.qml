import QtQuick

Rectangle {
    id: root

    property var theme
    property string text: ""
    // verified, partial, failed, cancelled, allocated, deleted, unverified
    property string tone: "muted"

    readonly property color toneColor: tone === "verified"
        ? theme.success
        : tone === "failed" || tone === "deleted" || tone === "error"
            ? theme.error
            : tone === "partial" ? theme.accent
            : tone === "allocated" ? theme.text
            : theme.textMuted

    implicitWidth: content.implicitWidth + theme.space3
    implicitHeight: 18
    radius: 2
    color: theme.surface
    border.color: toneColor
    border.width: 1
    Accessible.name: text

    Row {
        id: content
        anchors.centerIn: parent
        spacing: root.theme.space1

        Rectangle {
            objectName: "badgeMarker"
            width: 8
            height: 8
            radius: 1
            color: root.toneColor
            anchors.verticalCenter: parent.verticalCenter
        }

        Text {
            objectName: "badgeLabel"
            text: root.text
            textFormat: Text.PlainText
            color: root.toneColor
            font.family: root.theme.uiFont
            font.pixelSize: root.theme.fontCaption
            font.weight: Font.Medium
            anchors.verticalCenter: parent.verticalCenter
        }
    }
}
