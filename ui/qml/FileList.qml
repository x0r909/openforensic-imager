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
    readonly property var columnProportions: [0.40, 0.10, 0.14, 0.22, 0.14]
    // One state copy table, so a new state cannot leave the title, body, and
    // action disagreeing.
    readonly property var stateCopy: (function() {
        const canGoUp = root.controller.canNavigateUp;
        switch (root.listState) {
        case "loading":
            return {
                title: "Loading entries…",
                body: canGoUp
                    ? "Reading entries. Use Up to return to the parent directory."
                    : "Reading entries. The listing appears when the directory finishes.",
                action: canGoUp ? "Up" : ""
            };
        case "failed":
            return {
                title: "Directory could not be read",
                body: root.fileModel.failureMessage,
                action: "Retry"
            };
        case "empty":
            return {
                title: "No entries",
                body: canGoUp
                    ? "This directory contains no entries. Use Up to return to the parent directory."
                    : "This directory contains no entries. Choose another partition in Evidence.",
                action: canGoUp ? "Up" : "Choose partition"
            };
        default:
            return {
                title: "No filesystem selected",
                body: "Add an image, then choose a partition to browse.",
                action: "Add disk image"
            };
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
                    ToolTip.visible: breadcrumbHover.hovered && breadcrumb.truncated
                    ToolTip.text: root.fileModel.breadcrumb
                    ToolTip.delay: 400

                    HoverHandler {
                        id: breadcrumbHover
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
            Text { objectName: "nameColumn"; width: header.width * root.columnProportions[0]; text: "Name"; color: root.theme.textMuted; font.family: root.theme.uiFont; font.pixelSize: root.theme.fontCaption; font.weight: Font.Medium; elide: Text.ElideRight }
            Text { objectName: "sizeColumn"; width: header.width * root.columnProportions[1]; text: "Size"; color: root.theme.textMuted; font.family: root.theme.uiFont; font.pixelSize: root.theme.fontCaption; font.weight: Font.Medium; elide: Text.ElideRight }
            Text { objectName: "typeColumn"; width: header.width * root.columnProportions[2]; text: "Type"; color: root.theme.textMuted; font.family: root.theme.uiFont; font.pixelSize: root.theme.fontCaption; font.weight: Font.Medium; elide: Text.ElideRight }
            Text { objectName: "metadataColumn"; width: header.width * root.columnProportions[3]; text: "Metadata"; color: root.theme.textMuted; font.family: root.theme.uiFont; font.pixelSize: root.theme.fontCaption; font.weight: Font.Medium; elide: Text.ElideRight }
            Text { objectName: "statusColumn"; width: header.width * root.columnProportions[4]; text: "Status"; color: root.theme.textMuted; font.family: root.theme.uiFont; font.pixelSize: root.theme.fontCaption; font.weight: Font.Medium; elide: Text.ElideRight }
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
                        width: parent.width * root.columnProportions[0]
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
                        width: parent.width * root.columnProportions[1]
                        text: row.sizeText
                        textFormat: Text.PlainText
                        color: root.theme.textMuted
                        font.family: root.theme.monoFont
                        font.pixelSize: root.theme.fontCaption
                        elide: Text.ElideRight
                        anchors.verticalCenter: parent.verticalCenter
                    }
                    Text {
                        width: parent.width * root.columnProportions[2]
                        text: row.typeText
                        textFormat: Text.PlainText
                        color: root.theme.textMuted
                        font.family: root.theme.uiFont
                        font.pixelSize: root.theme.fontCaption
                        elide: Text.ElideRight
                        anchors.verticalCenter: parent.verticalCenter
                    }
                    Text {
                        width: parent.width * root.columnProportions[3]
                        text: row.metadataText
                        textFormat: Text.PlainText
                        color: root.theme.textMuted
                        font.family: root.theme.monoFont
                        font.pixelSize: root.theme.fontCaption
                        elide: Text.ElideRight
                        anchors.verticalCenter: parent.verticalCenter
                    }
                    Item {
                        width: parent.width * root.columnProportions[4]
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
            onActionTriggered: {
                if (root.stateCopy.action === "Retry") {
                    root.controller.retryListing();
                } else if (root.stateCopy.action === "Up") {
                    root.controller.navigateUp();
                } else if (root.stateCopy.action === "Choose partition") {
                    root.controller.focusEvidence();
                } else {
                    root.controller.addImage();
                }
            }
        }
    }
}
