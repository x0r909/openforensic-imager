import QtQuick
import QtQuick.Controls

Button {
    id: root

    property var theme
    property string variant: "secondary"

    readonly property bool primary: variant === "primary"
    readonly property bool danger: variant === "danger"
    readonly property bool ghost: variant === "ghost"
    readonly property color hoverAccent: theme.dark
        ? Qt.lighter(theme.accent, 1.12)
        : Qt.darker(theme.accent, 1.12)

    implicitHeight: theme.controlHeight - theme.space1
    leftPadding: theme.space2
    rightPadding: theme.space2
    focusPolicy: Qt.StrongFocus
    Accessible.name: text

    background: Rectangle {
        radius: root.theme.radius
        color: !root.enabled ? root.theme.surfaceMuted
             : root.primary ? (root.hovered ? root.hoverAccent : root.theme.accent)
             : root.ghost ? (root.hovered ? root.theme.raised : "transparent")
             : root.danger ? "transparent"
             : root.hovered ? root.theme.raised : root.theme.surface
        border.width: root.visibleBorder ? (root.visualFocus ? 2 : 1) : 0
        border.color: !root.enabled ? root.theme.borderSubtle
                    : root.primary ? (root.hovered ? root.theme.accentContrast : root.theme.accent)
                    : root.danger ? root.theme.error
                    : root.visualFocus ? root.theme.accent
                    : root.hovered ? root.theme.accent : root.theme.border
    }

    readonly property bool visibleBorder: primary || !ghost

    contentItem: Text {
        text: root.text
        color: !root.enabled ? root.theme.textMuted
             : root.primary ? root.theme.accentContrast
             : root.danger ? root.theme.error
             : root.theme.text
        font.family: root.theme.uiFont
        font.pixelSize: root.theme.fontBody
        font.weight: root.primary ? Font.DemiBold : Font.Normal
        horizontalAlignment: Text.AlignHCenter
        verticalAlignment: Text.AlignVCenter
        elide: Text.ElideRight
    }
}
