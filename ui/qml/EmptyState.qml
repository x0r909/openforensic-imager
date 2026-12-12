import QtQuick
import QtQuick.Layouts

Item {
    id: root

    property var theme
    property string title: ""
    property string body: ""
    property string actionText: ""
    /// Draws the static loading rule the spec pairs with a loading panel.
    property bool busy: false
    signal actionTriggered()

    ColumnLayout {
        anchors.centerIn: parent
        width: Math.min(parent.width - root.theme.space5 * 2, 420)
        spacing: root.theme.space3

        Text {
            objectName: "emptyTitle"
            Layout.fillWidth: true
            text: root.title
            textFormat: Text.PlainText
            color: root.theme.text
            font.family: root.theme.uiFont
            font.pixelSize: root.theme.fontSection
            font.weight: Font.DemiBold
            wrapMode: Text.WordWrap
        }

        Text {
            objectName: "emptyBody"
            Layout.fillWidth: true
            text: root.body
            textFormat: Text.PlainText
            color: root.theme.textMuted
            font.family: root.theme.uiFont
            font.pixelSize: root.theme.fontBody
            wrapMode: Text.WordWrap
            lineHeight: 1.35
        }

        Rectangle {
            objectName: "emptyBusy"
            Layout.fillWidth: true
            Layout.preferredHeight: 4
            visible: root.busy
            color: root.theme.borderSubtle

            Rectangle {
                width: parent.width * 0.25
                height: parent.height
                color: root.theme.accent
            }
        }

        AppButton {
            objectName: "emptyAction"
            visible: root.actionText.length > 0
            text: root.actionText
            variant: "primary"
            theme: root.theme
            onClicked: root.actionTriggered()
            Accessible.description: root.body
        }
    }
}
