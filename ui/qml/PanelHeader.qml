import QtQuick

Rectangle {
    id: root

    property var theme
    property string title: ""
    property string actionText: ""
    property bool actionEnabled: true

    signal actionTriggered()

    implicitHeight: theme.panelHeaderHeight
    color: theme.surfaceMuted

    Rectangle {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        height: 1
        color: root.theme.borderSubtle
    }

    Text {
        anchors.left: parent.left
        anchors.leftMargin: root.theme.space3
        anchors.right: action.visible ? action.left : parent.right
        anchors.rightMargin: root.theme.space2
        anchors.verticalCenter: parent.verticalCenter
        text: root.title
        textFormat: Text.PlainText
        color: root.theme.text
        font.family: root.theme.uiFont
        font.pixelSize: root.theme.fontSection
        font.weight: Font.DemiBold
        elide: Text.ElideRight
    }

    AppButton {
        id: action
        objectName: "panelHeaderAction"
        anchors.right: parent.right
        anchors.rightMargin: root.theme.space3
        anchors.verticalCenter: parent.verticalCenter
        visible: root.actionText.length > 0
        enabled: root.actionEnabled
        text: root.actionText
        variant: "primary"
        theme: root.theme
        onClicked: root.actionTriggered()
    }
}
