import QtQuick

Item {
    id: root

    property var theme
    property bool vertical: false

    signal dragStarted()
    signal dragged(real delta)

    // As a SplitView handle the item takes no layout space, so the specified
    // column widths stay exact. The same type is placed over each seam as a
    // 12px interaction strip; there it has an explicit width and height.
    implicitWidth: 0
    implicitHeight: 0

    MouseArea {
        id: dragArea
        anchors.fill: parent
        enabled: root.width > 0 || root.height > 0
        hoverEnabled: enabled
        cursorShape: root.vertical ? Qt.SplitVCursor : Qt.SplitHCursor

        property real startX: 0
        property real startY: 0

        onPressed: function(mouse) {
            const point = dragArea.mapToItem(null, mouse.x, mouse.y);
            startX = point.x;
            startY = point.y;
            root.dragStarted();
        }
        onPositionChanged: function(mouse) {
            if (!pressed) {
                return;
            }
            const point = dragArea.mapToItem(null, mouse.x, mouse.y);
            root.dragged(root.vertical ? point.y - startY : point.x - startX);
        }
    }

    Rectangle {
        anchors.centerIn: parent
        width: root.vertical ? parent.width : 1
        height: root.vertical ? 1 : parent.height
        color: dragArea.containsMouse ? root.theme.accent : root.theme.borderSubtle
    }
}
