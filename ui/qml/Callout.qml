import QtQuick
import QtQuick.Layouts

Rectangle {
    id: root

    property var theme
    // warning (accent), success, error
    property string tone: "warning"
    property string title: ""
    property string body: ""

    readonly property color toneColor: tone === "success"
        ? theme.success
        : tone === "error" ? theme.error : theme.accent

    implicitHeight: layout.implicitHeight + theme.space4
    radius: theme.radius
    color: theme.surface
    border.color: theme.borderSubtle
    border.width: 1
    clip: true
    Accessible.name: title + ". " + body

    Rectangle {
        id: marker
        anchors.left: parent.left
        anchors.top: parent.top
        anchors.bottom: parent.bottom
        width: 4
        color: root.toneColor
    }

    ColumnLayout {
        id: layout
        anchors.left: marker.right
        anchors.leftMargin: root.theme.space4
        anchors.right: parent.right
        anchors.rightMargin: root.theme.space2
        anchors.verticalCenter: parent.verticalCenter
        spacing: 2

        Text {
            visible: root.title.length > 0
            Layout.fillWidth: true
            text: root.title
            textFormat: Text.PlainText
            color: root.toneColor
            font.family: root.theme.uiFont
            font.pixelSize: root.theme.fontBody
            font.weight: Font.DemiBold
            elide: Text.ElideRight
        }

        Text {
            Layout.fillWidth: true
            text: root.body
            textFormat: Text.PlainText
            color: root.theme.text
            font.family: root.theme.uiFont
            font.pixelSize: root.theme.fontCaption
            wrapMode: Text.WordWrap
        }
    }
}
