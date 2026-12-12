pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Rectangle {
    id: window

    property var app
    property var evidenceModel
    property var fileModel
    property var propertiesModel
    property var taskModel
    property var viewerModel
    property var selectedNode: ({})

    // The reference compact layout applies at the 960 minimum and just above.
    readonly property bool compact: width <= 1120

    color: appTheme.background

    Dialog {
        id: caseDialog
        title: "Case and Acquisition"
        modal: true
        standardButtons: Dialog.Close
        width: Math.min(window.width - 80, 760)
        height: Math.min(window.height - 80, 520)
        anchors.centerIn: Overlay.overlay
        background: Rectangle {
            color: appTheme.surface
            border.color: appTheme.border
            border.width: 1
            radius: appTheme.radius
        }
        Overlay.modal: Rectangle {
            color: appTheme.overlay
        }
        contentItem: CasePanel {
            theme: appTheme
            controller: window.app
        }
    }

    Theme {
        id: appTheme
        dark: window.app ? window.app.dark : false
    }

    Connections {
        target: window.app
        function onErrorRaised(message) {
            errorBanner.message = message;
            errorBanner.visible = true;
            errorTimer.restart();
        }
        function onCasePanelRequested() {
            caseDialog.open();
        }
        function onEvidenceFocusRequested() {
            evidenceTree.focusList();
        }
    }

    Timer {
        id: errorTimer
        interval: 8000
        onTriggered: errorBanner.visible = false
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        Callout {
            id: errorBanner
            objectName: "errorBanner"
            visible: false
            property string message: ""
            Layout.fillWidth: true
            theme: appTheme
            tone: "error"
            title: "Error"
            body: message
        }

        SplitView {
            id: mainSplit
            Layout.fillWidth: true
            Layout.fillHeight: true
            orientation: Qt.Horizontal
            handle: SplitterHandle {
                theme: appTheme
                vertical: false
            }

            Rectangle {
                id: evidencePane
                objectName: "evidencePane"
                SplitView.preferredWidth: window.compact ? 240 : 300
                SplitView.minimumWidth: 200
                color: appTheme.background
                border.color: appTheme.borderSubtle
                border.width: 1
                clip: true

                EvidenceTree {
                    id: evidenceTree
                    anchors.fill: parent
                    theme: appTheme
                    controller: window.app
                    evidenceModel: window.evidenceModel
                }
            }

            SplitView {
                id: centerPane
                objectName: "centerPane"
                SplitView.fillWidth: true
                SplitView.minimumWidth: 320
                orientation: Qt.Vertical
                handle: SplitterHandle {
                    theme: appTheme
                    vertical: true
                }

                Rectangle {
                    id: fileListPane
                    objectName: "fileListPane"
                    SplitView.fillHeight: true
                    color: appTheme.background
                    border.color: appTheme.borderSubtle
                    border.width: 1
                    clip: true

                    FileList {
                        anchors.fill: parent
                        theme: appTheme
                        controller: window.app
                        fileModel: window.fileModel
                    }
                }

                Rectangle {
                    id: viewerPane
                    objectName: "viewerPane"
                    SplitView.preferredHeight: window.compact ? 240 : 300
                    SplitView.minimumHeight: 160
                    color: appTheme.background
                    border.color: appTheme.borderSubtle
                    border.width: 1
                    clip: true

                    ViewerTabs {
                        anchors.fill: parent
                        theme: appTheme
                        viewerModel: window.viewerModel
                    }
                }
            }

            SplitView {
                id: railPane
                objectName: "railPane"
                SplitView.preferredWidth: window.compact ? 240 : 320
                SplitView.minimumWidth: 200
                orientation: Qt.Vertical
                handle: SplitterHandle {
                    theme: appTheme
                    vertical: true
                }

                Rectangle {
                    id: propertiesPane
                    objectName: "propertiesPane"
                    SplitView.fillHeight: true
                    color: appTheme.background
                    border.color: appTheme.borderSubtle
                    border.width: 1
                    clip: true

                    PropertiesPanel {
                        anchors.fill: parent
                        theme: appTheme
                        propertiesModel: window.propertiesModel
                    }
                }

                Rectangle {
                    id: tasksPane
                    objectName: "tasksPane"
                    SplitView.preferredHeight: window.compact ? 200 : 300
                    SplitView.minimumHeight: 140
                    color: appTheme.background
                    border.color: appTheme.borderSubtle
                    border.width: 1
                    clip: true

                    TaskPanel {
                        anchors.fill: parent
                        theme: appTheme
                        controller: window.app
                        taskModel: window.taskModel
                    }
                }
            }
        }
    }

    Item {
        id: dragLayer
        anchors.fill: parent
        z: 10

        SplitterHandle {
            id: evidenceDrag
            objectName: "evidenceDrag"
            theme: appTheme
            vertical: false
            x: evidencePane.width - width / 2
            y: mainSplit.y
            width: 12
            height: mainSplit.height
            property real startWidth: 0
            onDragStarted: startWidth = evidencePane.width
            onDragged: (delta) => {
                const maximum = mainSplit.width - railPane.width - 320;
                evidencePane.SplitView.preferredWidth =
                    Math.max(200, Math.min(startWidth + delta, maximum));
            }
        }

        SplitterHandle {
            id: railDrag
            objectName: "railDrag"
            theme: appTheme
            vertical: false
            x: evidencePane.width + centerPane.width - width / 2
            y: mainSplit.y
            width: 12
            height: mainSplit.height
            property real startWidth: 0
            onDragStarted: startWidth = railPane.width
            onDragged: (delta) => {
                const maximum = mainSplit.width - evidencePane.width - 320;
                railPane.SplitView.preferredWidth =
                    Math.max(200, Math.min(startWidth - delta, maximum));
            }
        }

        SplitterHandle {
            id: viewerDrag
            objectName: "viewerDrag"
            theme: appTheme
            vertical: true
            x: centerPane.x
            y: mainSplit.y + fileListPane.height - height / 2
            width: centerPane.width
            height: 12
            property real startHeight: 0
            onDragStarted: startHeight = viewerPane.height
            onDragged: (delta) => {
                const maximum = centerPane.height - 160;
                viewerPane.SplitView.preferredHeight =
                    Math.max(160, Math.min(startHeight - delta, maximum));
            }
        }

        SplitterHandle {
            id: tasksDrag
            objectName: "tasksDrag"
            theme: appTheme
            vertical: true
            x: railPane.x
            y: mainSplit.y + propertiesPane.height - height / 2
            width: railPane.width
            height: 12
            property real startHeight: 0
            onDragStarted: startHeight = tasksPane.height
            onDragged: (delta) => {
                const maximum = railPane.height - 160;
                tasksPane.SplitView.preferredHeight =
                    Math.max(140, Math.min(startHeight - delta, maximum));
            }
        }
    }
}
