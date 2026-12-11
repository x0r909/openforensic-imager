pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts

Rectangle {
    id: root

    property var theme
    property var controller
    property var taskModel
    color: root.theme.background

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        PanelHeader {
            Layout.fillWidth: true
            theme: root.theme
            title: "Tasks"
        }

        EmptyState {
            visible: root.taskModel.rowCount() === 0
            Layout.fillWidth: true
            Layout.fillHeight: true
            theme: root.theme
            title: "No background tasks"
            body: "Acquisition, verification, and analysis jobs appear here."
        }

        ListView {
            id: list
            visible: root.taskModel.rowCount() > 0
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.margins: root.theme.space3
            clip: true
            model: root.taskModel
            focus: true
            activeFocusOnTab: true
            spacing: root.theme.space2
            Accessible.name: "Background tasks"

            delegate: Rectangle {
                id: taskRow
                required property string jobId
                required property string title
                required property string status
                required property string detail
                required property real progress
                required property bool cancellable
                width: ListView.view.width
                height: 58
                color: root.theme.surface
                border.color: root.theme.borderSubtle
                border.width: 1
                radius: root.theme.radius

                RowLayout {
                    anchors.fill: parent
                    anchors.margins: root.theme.space2
                    spacing: root.theme.space2

                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 2
                        Text {
                            text: taskRow.title
                            textFormat: Text.PlainText
                            color: root.theme.text
                            font.family: root.theme.uiFont
                            font.pixelSize: root.theme.fontBody
                            font.weight: Font.Medium
                            elide: Text.ElideRight
                            Layout.fillWidth: true
                        }
                        Text {
                            text: taskRow.status + (taskRow.detail.length > 0 ? ": " + taskRow.detail : "")
                            textFormat: Text.PlainText
                            color: taskRow.status === "failed" ? root.theme.error
                                   : taskRow.status === "partial" ? root.theme.accent
                                   : root.theme.textMuted
                            font.family: root.theme.uiFont
                            font.pixelSize: root.theme.fontCaption
                            elide: Text.ElideRight
                            Layout.fillWidth: true
                        }
                    }

                    Rectangle {
                        Layout.preferredWidth: 90
                        Layout.preferredHeight: 4
                        radius: 2
                        color: root.theme.borderSubtle
                        Rectangle {
                            width: parent.width * taskRow.progress
                            height: parent.height
                            radius: 2
                            color: root.theme.accent
                        }
                    }

                    AppButton {
                        visible: taskRow.cancellable
                        text: "Cancel"
                        variant: "secondary"
                        theme: root.theme
                        onClicked: root.controller.cancelJob(taskRow.jobId)
                        Accessible.name: "Cancel task " + taskRow.title
                    }
                }
            }
        }
    }
}
