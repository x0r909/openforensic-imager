pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Rectangle {
    id: root

    property var theme
    property var controller
    property var fileModel
    readonly property string listState: root.fileModel.loading ? "loading"
        : root.fileModel.failed ? "failed"
        : root.fileModel.empty ? "empty"
        : "none"
    // The reference column split, 40/10/14/22/14 at every width, in the order
    // the header and the rows draw them.
    readonly property var columns: [
        { key: "name", label: "Name", weight: 0.40 },
        { key: "size", label: "Size", weight: 0.10 },
        { key: "type", label: "Type", weight: 0.14 },
        { key: "metadata", label: "Metadata", weight: 0.22 },
        { key: "status", label: "Status", weight: 0.14 }
    ]
    function columnWidth(totalWidth, key) {
        for (const column of root.columns) {
            if (column.key === key) {
                return totalWidth * column.weight;
            }
        }
        return 0;
    }
    // One state copy table, so a new state cannot leave the title, body, and
    // action disagreeing. `run` is what the action does.
    readonly property var stateCopy: (function() {
        const canGoUp = root.controller.canNavigateUp;
        switch (root.listState) {
        case "loading":
            return canGoUp
                ? { title: "Loading entries…",
                    body: "Reading entries. Use Up to return to the parent directory.",
                    action: "Up",
                    run: function() { root.controller.navigateUp(); } }
                : { title: "Loading entries…",
                    body: "Reading entries. Choose another partition in Evidence to browse elsewhere.",
                    action: "Choose partition",
                    run: function() { root.controller.focusEvidence(); } };
        case "failed":
            return { title: root.fileModel.failedBeforeListing
                        ? "Partition could not be opened"
                        : "Directory could not be read",
                     body: root.fileModel.failureMessage,
                     action: "Retry",
                     run: function() { root.controller.retryPanelRequest(); } };
        case "empty":
            return canGoUp
                ? { title: "No entries",
                    body: "This directory contains no entries. Use Up to return to the parent directory.",
                    action: "Up",
                    run: function() { root.controller.navigateUp(); } }
                : { title: "No entries",
                    body: "This directory contains no entries. Choose another partition in Evidence.",
                    action: "Choose partition",
                    run: function() { root.controller.focusEvidence(); } };
        default:
            return { title: "No filesystem selected",
                     body: "Add an image, then choose a partition to browse.",
                     action: "Add disk image",
                     run: function() { root.controller.addImage(); } };
        }
    })()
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
                    objectName: "upButton"
                    text: "Up"
                    variant: "secondary"
                    theme: root.theme
                    enabled: root.controller.canNavigateUp
                    onClicked: root.controller.navigateUp()
                    Accessible.name: "Go to parent directory"
                    Accessible.description: root.fileModel.breadcrumb
                }

                Text {
                    id: breadcrumb
                    objectName: "fileBreadcrumb"
                    Layout.fillWidth: true
                    text: root.fileModel.breadcrumb.length > 0
                        ? root.fileModel.breadcrumb : "—"
                    textFormat: Text.PlainText
                    color: root.theme.textMuted
                    font.family: root.theme.uiFont
                    font.pixelSize: root.theme.fontCaption
                    elide: Text.ElideMiddle
                    // The full trail stays reachable when the middle elides.
                    Accessible.description: root.fileModel.breadcrumb

                    HoverHandler {
                        id: breadcrumbHover
                    }

                    ToolTip {
                        objectName: "breadcrumbTooltip"
                        visible: breadcrumbHover.hovered && breadcrumb.truncated
                        delay: 400
                        text: root.fileModel.breadcrumb
                        // Evidence text is never parsed: the tooltip draws the
                        // same bytes the label does, in plain text.
                        contentItem: Text {
                            text: root.fileModel.breadcrumb
                            textFormat: Text.PlainText
                            color: root.theme.text
                            font.family: root.theme.uiFont
                            font.pixelSize: root.theme.fontCaption
                        }
                    }
                }
            }
        }

        Row {
            id: header
            objectName: "fileListHeader"
            Layout.fillWidth: true
            Layout.preferredHeight: root.theme.tableHeaderHeight
            Layout.leftMargin: root.theme.space3
            Layout.rightMargin: root.theme.space3
            visible: root.fileModel.rowCount() > 0
            Repeater {
                model: root.columns
                delegate: Text {
                    required property var modelData
                    objectName: modelData.key + "Column"
                    width: root.columnWidth(header.width, modelData.key)
                    text: modelData.label
                    color: root.theme.textMuted
                    font.family: root.theme.uiFont
                    font.pixelSize: root.theme.fontCaption
                    font.weight: Font.Medium
                    elide: Text.ElideRight
                }
            }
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
                required property bool unknownMetadata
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
                        width: root.columnWidth(parent.width, "name")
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
                        width: root.columnWidth(parent.width, "size")
                        text: row.sizeText
                        textFormat: Text.PlainText
                        color: root.theme.textMuted
                        font.family: root.theme.monoFont
                        font.pixelSize: root.theme.fontCaption
                        elide: Text.ElideRight
                        anchors.verticalCenter: parent.verticalCenter
                    }
                    Text {
                        width: root.columnWidth(parent.width, "type")
                        text: row.typeText
                        textFormat: Text.PlainText
                        color: root.theme.textMuted
                        font.family: root.theme.uiFont
                        font.pixelSize: root.theme.fontCaption
                        elide: Text.ElideRight
                        anchors.verticalCenter: parent.verticalCenter
                    }
                    Text {
                        width: root.columnWidth(parent.width, "metadata")
                        text: row.metadataText
                        textFormat: Text.PlainText
                        color: root.theme.textMuted
                        font.family: root.theme.monoFont
                        font.pixelSize: root.theme.fontCaption
                        elide: Text.ElideRight
                        anchors.verticalCenter: parent.verticalCenter
                    }
                    Item {
                        width: root.columnWidth(parent.width, "status")
                        height: parent.height
                        anchors.verticalCenter: parent.verticalCenter

                        // Badges are right-aligned so a long status such as
                        // `Unknown metadata` keeps its text inside the panel.
                        Badge {
                            objectName: "deletedBadge"
                            visible: row.deleted
                            anchors.right: parent.right
                            anchors.verticalCenter: parent.verticalCenter
                            theme: root.theme
                            text: "Deleted"
                            tone: "deleted"
                        }
                        Badge {
                            objectName: "unknownMetadataBadge"
                            visible: row.unknownMetadata
                            anchors.right: parent.right
                            anchors.verticalCenter: parent.verticalCenter
                            theme: root.theme
                            text: "Unknown metadata"
                            tone: "muted"
                        }
                        Text {
                            objectName: "statusText"
                            visible: !row.deleted && !row.unknownMetadata
                            text: row.statusText
                            textFormat: Text.PlainText
                            color: root.theme.textMuted
                            font.family: root.theme.uiFont
                            font.pixelSize: root.theme.fontCaption
                            elide: Text.ElideRight
                            anchors.right: parent.right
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

        // Each state names what the examiner can do next. A failed listing
        // keeps the trail in the header and offers Retry; an empty directory
        // offers Up unless it is the filesystem root.
        EmptyState {
            objectName: "fileListEmptyState"
            visible: root.fileModel.rowCount() === 0
            Layout.fillWidth: true
            Layout.fillHeight: true
            theme: root.theme
            busy: root.listState === "loading"
            tone: root.listState === "failed" ? "error" : "default"
            title: root.stateCopy.title
            body: root.stateCopy.body
            actionText: root.stateCopy.action
            onActionTriggered: root.stateCopy.run()
        }
    }
}
