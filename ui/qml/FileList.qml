pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Rectangle {
    id: root

    property var theme
    property var controller
    property var fileModel
    color: root.theme.background

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: root.theme.panelHeaderHeight
            color: root.theme.surfaceMuted

            Rectangle {
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.bottom: parent.bottom
                height: 1
                color: root.theme.borderSubtle
            }

            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: root.theme.space3
                anchors.rightMargin: root.theme.space3
                spacing: root.theme.space2

                AppButton {
                    text: "Up"
                    variant: "secondary"
                    theme: root.theme
                    enabled: root.controller.canNavigateUp
                    onClicked: root.controller.navigateUp()
                    Accessible.name: "Go to parent directory"
                }

                Text {
                    Layout.fillWidth: true
                    text: root.fileModel.locationLabel
                    textFormat: Text.PlainText
                    color: root.theme.textMuted
                    font.family: root.theme.uiFont
                    font.pixelSize: root.theme.fontCaption
                    elide: Text.ElideMiddle
                }
            }
        }

        Row {
            id: header
            Layout.fillWidth: true
            Layout.preferredHeight: root.theme.tableHeaderHeight
            Layout.leftMargin: root.theme.space3
            Layout.rightMargin: root.theme.space3
            visible: root.fileModel.rowCount() > 0
            Text { width: header.width * 0.40; text: "Name"; color: root.theme.textMuted; font.family: root.theme.uiFont; font.pixelSize: root.theme.fontCaption; font.weight: Font.Medium; elide: Text.ElideRight }
            Text { width: header.width * 0.10; text: "Size"; color: root.theme.textMuted; font.family: root.theme.uiFont; font.pixelSize: root.theme.fontCaption; font.weight: Font.Medium; elide: Text.ElideRight }
            Text { width: header.width * 0.14; text: "Type"; color: root.theme.textMuted; font.family: root.theme.uiFont; font.pixelSize: root.theme.fontCaption; font.weight: Font.Medium; elide: Text.ElideRight }
            Text { width: header.width * 0.22; text: "Metadata"; color: root.theme.textMuted; font.family: root.theme.uiFont; font.pixelSize: root.theme.fontCaption; font.weight: Font.Medium; elide: Text.ElideRight }
            Text { width: header.width * 0.14; text: "Status"; color: root.theme.textMuted; font.family: root.theme.uiFont; font.pixelSize: root.theme.fontCaption; font.weight: Font.Medium; elide: Text.ElideRight }
        }

        Rectangle {
            Layout.fillWidth: true
            Layout.leftMargin: root.theme.space3
            Layout.rightMargin: root.theme.space3
            Layout.preferredHeight: 1
            color: root.theme.borderSubtle
            visible: root.fileModel.rowCount() > 0
        }

        ListView {
            id: list
            objectName: "fileList"
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.margins: root.theme.space3
            clip: true
            model: root.fileModel
            focus: true
            activeFocusOnTab: true
            Accessible.name: "File list"
            Accessible.description: "Files in the selected filesystem directory"

            delegate: ItemDelegate {
                id: row
                required property int index
                required property string name
                required property string sizeText
                required property string typeText
                required property string metadataText
                required property string statusText
                required property bool deleted
                required property bool isDirectory
                width: ListView.view.width
                height: root.theme.rowHeight
                padding: 0
                hoverEnabled: true
                Accessible.name: name
                Accessible.description: typeText + ", " + statusText
                // Attached properties belong to the object that reads them, so this
                // flag must be read on the delegate rather than in a child.
                readonly property bool current: ListView.isCurrentItem

                background: Rectangle {
                    objectName: "rowBackground"
                    color: row.current ? root.theme.selection
                         : row.hovered ? root.theme.raised
                         : "transparent"

                    Rectangle {
                        objectName: "selectionRule"
                        visible: row.current
                        anchors.left: parent.left
                        anchors.top: parent.top
                        anchors.bottom: parent.bottom
                        width: 2
                        color: root.theme.accent
                    }
                }

                contentItem: Row {
                    width: parent.width
                    Text {
                        width: parent.width * 0.40
                        text: row.name
                        textFormat: Text.PlainText
                        color: root.theme.text
                        font.family: root.theme.uiFont
                        font.pixelSize: root.theme.fontBody
                        leftPadding: root.theme.space2
                        elide: Text.ElideRight
                        anchors.verticalCenter: parent.verticalCenter
                    }
                    Text {
                        width: parent.width * 0.10
                        text: row.sizeText
                        textFormat: Text.PlainText
                        color: root.theme.textMuted
                        font.family: root.theme.monoFont
                        font.pixelSize: root.theme.fontCaption
                        elide: Text.ElideRight
                        anchors.verticalCenter: parent.verticalCenter
                    }
                    Text {
                        width: parent.width * 0.14
                        text: row.typeText
                        textFormat: Text.PlainText
                        color: root.theme.textMuted
                        font.family: root.theme.uiFont
                        font.pixelSize: root.theme.fontCaption
                        elide: Text.ElideRight
                        anchors.verticalCenter: parent.verticalCenter
                    }
                    Text {
                        width: parent.width * 0.22
                        text: row.metadataText
                        textFormat: Text.PlainText
                        color: root.theme.textMuted
                        font.family: root.theme.monoFont
                        font.pixelSize: root.theme.fontCaption
                        elide: Text.ElideRight
                        anchors.verticalCenter: parent.verticalCenter
                    }
                    Item {
                        width: parent.width * 0.14
                        height: parent.height
                        anchors.verticalCenter: parent.verticalCenter

                        Badge {
                            visible: row.deleted
                            anchors.left: parent.left
                            anchors.verticalCenter: parent.verticalCenter
                            theme: root.theme
                            text: "Deleted"
                            tone: "deleted"
                        }
                        Text {
                            visible: !row.deleted
                            text: row.statusText
                            textFormat: Text.PlainText
                            color: root.theme.textMuted
                            font.family: root.theme.uiFont
                            font.pixelSize: root.theme.fontCaption
                            elide: Text.ElideRight
                            anchors.verticalCenter: parent.verticalCenter
                        }
                    }
                }

                onClicked: {
                    list.currentIndex = index;
                    root.controller.selectFile(root.fileModel.entryAt(index));
                }

                onDoubleClicked: root.controller.openFile(root.fileModel.entryAt(index))
            }
        }

        EmptyState {
            visible: root.fileModel.rowCount() === 0
            Layout.fillWidth: true
            Layout.fillHeight: true
            theme: root.theme
            title: root.fileModel.loading ? "Loading directory" : "No filesystem selected"
            body: root.fileModel.emptyMessage
            actionText: "Add disk image"
            onActionTriggered: root.controller.addImage()
        }
    }
}
