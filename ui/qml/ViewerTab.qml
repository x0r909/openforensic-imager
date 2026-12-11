import QtQuick
import QtQuick.Controls

TabButton {
    id: root

    property var theme

    implicitHeight: theme.panelHeaderHeight
    padding: theme.space3

    background: Item {
        Rectangle {
            anchors.fill: parent
            color: root.checked ? root.theme.surface : "transparent"
        }
        Rectangle {
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            height: 2
            color: root.checked ? root.theme.accent : "transparent"
        }
    }

    contentItem: Text {
        text: root.text
        color: root.checked ? root.theme.text : root.theme.textMuted
        font.family: root.theme.uiFont
        font.pixelSize: root.theme.fontBody
        font.weight: root.checked ? Font.DemiBold : Font.Normal
        horizontalAlignment: Text.AlignHCenter
        verticalAlignment: Text.AlignVCenter
    }
}
