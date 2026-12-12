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

    /// Moves keyboard focus to the tree so the examiner can choose a partition.
    function focusList() {
        list.forceActiveFocus();
    }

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
            objectName: "evidenceEmptyState"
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
            objectName: "evidenceList"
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

            function activateRow(row) {
                if (row < 0 || row >= count) {
                    return;
                }
                const node = root.evidenceModel.nodeAt(row);
                if (node.expandable) {
                    root.evidenceModel.toggle(row);
                } else {
                    root.controller.activateNode(node);
                }
            }

            Keys.onUpPressed: (event) => {
                if (list.currentIndex > 0) {
                    list.currentIndex -= 1;
                }
                event.accepted = true;
            }

            Keys.onDownPressed: (event) => {
                if (list.currentIndex < list.count - 1) {
                    list.currentIndex += 1;
                }
                event.accepted = true;
            }

            function activateSelected(event) {
                list.activateRow(list.currentIndex);
                event.accepted = true;
            }

            Keys.onReturnPressed: (event) => list.activateSelected(event)
            Keys.onEnterPressed: (event) => list.activateSelected(event)

            delegate: ItemDelegate {
                id: row
                required property int index
                required property string name
                required property string secondary
                required property string verification
                required property string verificationTone
                required property int depth
                required property bool expandable
                required property bool expanded
                width: ListView.view.width
                height: root.theme.rowHeight
                padding: 0
                hoverEnabled: true
                // Keep focus on the list so mouse and keyboard select through one path.
                focusPolicy: Qt.NoFocus
                // Attached properties belong to the object that reads them, so the
                // flags below must be read on the delegate rather than in a child.
                readonly property bool current: ListView.isCurrentItem
                Accessible.name: name
                Accessible.description: (secondary.length > 0
                    ? secondary + (verification.length > 0 ? ", " + verification : "")
                    : verification)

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
                        objectName: "rowName"
                        text: row.name
                        textFormat: Text.PlainText
                        color: root.theme.text
                        font.family: root.theme.uiFont
                        font.pixelSize: root.theme.fontBody
                        elide: Text.ElideRight
                        Layout.fillWidth: true
                    }

                    Text {
                        objectName: "rowSecondary"
                        visible: row.secondary.length > 0
                        text: row.secondary
                        textFormat: Text.PlainText
                        color: root.theme.textMuted
                        font.family: root.theme.uiFont
                        font.pixelSize: root.theme.fontCaption
                        elide: Text.ElideRight
                        horizontalAlignment: Text.AlignRight
                        Layout.maximumWidth: 92
                        Layout.alignment: Qt.AlignVCenter
                    }

                    Badge {
                        objectName: "rowVerification"
                        visible: row.verification.length > 0
                        text: row.verification
                        tone: row.verificationTone
                        theme: root.theme
                        Layout.alignment: Qt.AlignVCenter
                    }
                }

                onClicked: {
                    list.forceActiveFocus();
                    list.currentIndex = index;
                    list.activateRow(index);
                }

                onDoubleClicked: root.controller.activateNode(root.evidenceModel.nodeAt(index))
            }
        }
    }
}
