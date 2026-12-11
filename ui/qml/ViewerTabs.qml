pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Rectangle {
    id: root

    property var theme
    property var viewerModel
    color: root.theme.background

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        TabBar {
            id: tabs
            Layout.fillWidth: true
            implicitHeight: root.theme.panelHeaderHeight
            background: Rectangle {
                color: root.theme.surfaceMuted
                Rectangle {
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.bottom: parent.bottom
                    height: 1
                    color: root.theme.borderSubtle
                }
            }
            Accessible.name: "Viewer tabs"
            ViewerTab { theme: root.theme; text: "Hex" }
            ViewerTab { theme: root.theme; text: "Text" }
            ViewerTab { theme: root.theme; text: "Metadata" }
            ViewerTab { theme: root.theme; text: "Signature" }
        }

        RowLayout {
            Layout.fillWidth: true
            Layout.leftMargin: root.theme.space3
            Layout.rightMargin: root.theme.space3
            Layout.topMargin: root.theme.space2
            spacing: root.theme.space2

            Text {
                visible: root.viewerModel.loading
                text: "Loading preview"
                color: root.theme.textMuted
                font.family: root.theme.uiFont
                font.pixelSize: root.theme.fontCaption
            }
            Item { Layout.fillWidth: true }
        }

        StackLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.margins: root.theme.space3
            currentIndex: tabs.currentIndex

            Item {
                ListView {
                    anchors.fill: parent
                    clip: true
                    model: root.viewerModel.hexRows
                    Accessible.name: "Hexadecimal viewer"
                    delegate: Row {
                        id: hexRow
                        required property var modelData
                        width: ListView.view.width
                        height: 16
                        Text { width: 88; text: hexRow.modelData.offset; color: root.theme.textMuted; font.family: root.theme.monoFont; font.pixelSize: root.theme.fontCaption }
                        Text { width: Math.max(0, parent.width - 88 - 140); text: hexRow.modelData.hex; color: root.theme.text; font.family: root.theme.monoFont; font.pixelSize: root.theme.fontCaption; elide: Text.ElideRight }
                        Text { width: 140; text: hexRow.modelData.ascii; color: root.theme.textMuted; font.family: root.theme.monoFont; font.pixelSize: root.theme.fontCaption; elide: Text.ElideRight }
                    }
                }
                Text {
                    anchors.centerIn: parent
                    visible: root.viewerModel.hexRows.length === 0
                    text: "Select a file to page through its bytes."
                    color: root.theme.textMuted
                    font.family: root.theme.uiFont
                    font.pixelSize: root.theme.fontBody
                }
            }

            Item {
                ScrollView {
                    anchors.fill: parent
                    TextArea {
                        readOnly: true
                        selectByMouse: true
                        text: root.viewerModel.text
                        color: root.theme.text
                        font.family: root.theme.monoFont
                        font.pixelSize: root.theme.fontCaption
                        wrapMode: TextEdit.Wrap
                        background: Rectangle { color: root.theme.surface; border.color: root.theme.borderSubtle; border.width: 1 }
                        Accessible.name: "Text preview"
                    }
                }
            }

            Item {
                ScrollView {
                    anchors.fill: parent
                    TextArea {
                        readOnly: true
                        selectByMouse: true
                        text: root.viewerModel.metadata
                        color: root.theme.text
                        font.family: root.theme.uiFont
                        font.pixelSize: root.theme.fontBody
                        wrapMode: TextEdit.Wrap
                        background: Rectangle { color: root.theme.surface; border.color: root.theme.borderSubtle; border.width: 1 }
                        Accessible.name: "File metadata"
                    }
                }
            }

            Item {
                ColumnLayout {
                    anchors.fill: parent
                    spacing: root.theme.space2
                    Text {
                        text: root.viewerModel.signature.length > 0 ? root.viewerModel.signature : "No file selected"
                        textFormat: Text.PlainText
                        color: root.theme.text
                        font.family: root.theme.uiFont
                        font.pixelSize: root.theme.fontDialog
                        wrapMode: Text.WordWrap
                        Layout.fillWidth: true
                    }
                    Text {
                        text: root.viewerModel.status
                        textFormat: Text.PlainText
                        color: root.theme.textMuted
                        font.family: root.theme.uiFont
                        font.pixelSize: root.theme.fontCaption
                        wrapMode: Text.WordWrap
                        Layout.fillWidth: true
                    }
                    Item { Layout.fillHeight: true }
                }
            }
        }
    }
}
