pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Rectangle {
    id: root

    property var theme
    property var controller
    property var evidenceModel
    color: root.theme.background

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        PanelHeader {
            objectName: "evidenceHeader"
            Layout.fillWidth: true
            theme: root.theme
            title: "Evidence"
            actionText: root.evidenceModel.evidenceCount > 0 ? "Add image" : ""
            onActionTriggered: root.controller.addImage()
        }

        EmptyState {
            visible: root.evidenceModel.evidenceCount === 0
            Layout.fillWidth: true
            Layout.fillHeight: true
            theme: root.theme
            title: "No evidence added"
            body: "Add a RAW/DD or E01 image to begin. Evidence is opened read-only."
            actionText: "Add disk image"
            onActionTriggered: root.controller.addImage()
        }

        ListView {
            id: list
            visible: root.evidenceModel.evidenceCount > 0
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.margins: root.theme.space3
            clip: true
            model: root.evidenceModel
            focus: true
            activeFocusOnTab: true
            Accessible.name: "Evidence tree"
            Accessible.description: "Disk images, partitions, and filesystem nodes"

            delegate: ItemDelegate {
                id: row
                required property int index
                required property string name
                required property string kind
                required property int depth
                required property bool expandable
                required property bool expanded
                width: ListView.view.width
                height: root.theme.rowHeight
                padding: 0
                hoverEnabled: true
                Accessible.name: name
                Accessible.description: kind

                background: Rectangle {
                    color: ListView.isCurrentItem ? root.theme.selection
                         : row.hovered ? root.theme.raised
                         : "transparent"

                    Rectangle {
                        visible: ListView.isCurrentItem
                        anchors.left: parent.left
                        anchors.top: parent.top
                        anchors.bottom: parent.bottom
                        width: 2
                        color: root.theme.accent
                    }
                }

                contentItem: RowLayout {
                    spacing: root.theme.space1
                    anchors.left: parent.left
                    anchors.leftMargin: root.theme.space2 + row.depth * root.theme.space3
                    anchors.right: parent.right
                    anchors.rightMargin: root.theme.space2

                    Text {
                        text: row.expandable ? (row.expanded ? "▾" : "▸") : " "
                        color: root.theme.textMuted
                        font.family: root.theme.uiFont
                        font.pixelSize: root.theme.fontBody
                        Layout.preferredWidth: 14
                        horizontalAlignment: Text.AlignHCenter
                    }

                    Text {
                        text: row.name
                        textFormat: Text.PlainText
                        color: root.theme.text
                        font.family: root.theme.uiFont
                        font.pixelSize: root.theme.fontBody
                        elide: Text.ElideRight
                        Layout.fillWidth: true
                    }

                    Text {
                        text: row.kind
                        textFormat: Text.PlainText
                        color: root.theme.textMuted
                        font.family: root.theme.uiFont
                        font.pixelSize: root.theme.fontCaption
                        elide: Text.ElideRight
                        Layout.maximumWidth: 92
                    }
                }

                onClicked: {
                    list.currentIndex = index;
                    if (expandable) {
                        root.evidenceModel.toggle(index);
                    } else {
                        root.controller.activateNode(root.evidenceModel.nodeAt(index));
                    }
                }

                onDoubleClicked: root.controller.activateNode(root.evidenceModel.nodeAt(index))
            }
        }
    }
}
