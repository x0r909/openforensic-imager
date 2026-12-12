pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts

Rectangle {
    id: root

    property var theme
    property var propertiesModel
    color: root.theme.background

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        PanelHeader {
            Layout.fillWidth: true
            theme: root.theme
            title: "Properties"
        }

        EmptyState {
            visible: root.propertiesModel.rowCount() === 0
            Layout.fillWidth: true
            Layout.fillHeight: true
            theme: root.theme
            title: "Nothing selected"
            body: "Select evidence or a file to inspect metadata, hashes, and provenance."
        }

        ListView {
            id: list
            objectName: "propertyList"
            visible: root.propertiesModel.rowCount() > 0
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.margins: root.theme.space3
            clip: true
            model: root.propertiesModel
            focus: true
            activeFocusOnTab: true
            spacing: root.theme.space1
            Accessible.name: "Evidence properties"
            Accessible.description: "Metadata, hashes, and timestamp provenance"

            delegate: Column {
                id: propertyRow
                required property string group
                required property bool groupStart
                required property string key
                required property string value
                required property string provenance
                required property bool monospace
                required property bool block
                width: ListView.view.width
                spacing: root.theme.space1

                Text {
                    objectName: "propertyGroup"
                    visible: propertyRow.groupStart
                    width: parent.width
                    text: propertyRow.group
                        textFormat: Text.PlainText
                    color: root.theme.textMuted
                    font.family: root.theme.uiFont
                    font.pixelSize: root.theme.fontCaption
                    font.weight: Font.DemiBold
                    topPadding: root.theme.space2
                }

                RowLayout {
                    visible: !propertyRow.block
                    width: parent.width
                    spacing: root.theme.space2
                    Text {
                        text: propertyRow.key
                        textFormat: Text.PlainText
                        color: root.theme.textMuted
                        font.family: root.theme.uiFont
                        font.pixelSize: root.theme.fontCaption
                        Layout.preferredWidth: 92
                        elide: Text.ElideRight
                    }
                    Text {
                        text: propertyRow.value
                        textFormat: Text.PlainText
                        color: root.theme.text
                        font.family: propertyRow.monospace ? root.theme.monoFont : root.theme.uiFont
                        font.pixelSize: root.theme.fontCaption
                        wrapMode: Text.WrapAnywhere
                        Layout.fillWidth: true
                        objectName: "propertyValue"
                    }
                }

                // A digest long enough to matter gets its own lines under the
                // key: never elided, wrapped at any character, in mono.
                Column {
                    visible: propertyRow.block
                    objectName: "propertyBlock"
                    width: parent.width
                    spacing: root.theme.space1

                    Text {
                        text: propertyRow.key
                        textFormat: Text.PlainText
                        color: root.theme.textMuted
                        font.family: root.theme.uiFont
                        font.pixelSize: root.theme.fontCaption
                    }

                    Text {
                        objectName: "propertyBlockValue"
                        text: propertyRow.value
                        textFormat: Text.PlainText
                        color: root.theme.text
                        font.family: root.theme.monoFont
                        font.pixelSize: root.theme.fontCaption
                        width: parent.width
                        wrapMode: Text.WrapAnywhere
                        elide: Text.ElideNone
                    }
                }

                Text {
                    objectName: "propertyProvenance"
                    visible: propertyRow.provenance.length > 0
                    width: parent.width
                    text: propertyRow.provenance
                        textFormat: Text.PlainText
                    color: root.theme.textMuted
                    font.family: root.theme.uiFont
                    font.pixelSize: root.theme.fontCaption
                    wrapMode: Text.Wrap
                }
            }
        }
    }
}
