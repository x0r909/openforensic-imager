import QtQuick

QtObject {
    id: root

    property bool dark: false

    readonly property color background: dark ? "#141311" : "#F4F1EA"
    readonly property color surface: dark ? "#1D1B18" : "#FBFAF6"
    readonly property color raised: dark ? "#26231F" : "#FFFFFF"
    readonly property color surfaceMuted: dark ? "#22201C" : "#F0ECE3"
    readonly property color selection: dark ? "#2B2418" : "#F4EADA"
    readonly property color overlay: dark ? "#000000A6" : "#1413118C"
    readonly property color text: dark ? "#F3EEE4" : "#1C1B18"
    readonly property color textMuted: dark ? "#A8A294" : "#6F6A5E"
    readonly property color border: dark ? "#6F6A5E" : "#8A8578"
    readonly property color borderSubtle: dark ? "#3A362F" : "#C9C2B4"
    readonly property color accent: dark ? "#E0A458" : "#8A4B00"
    readonly property color accentContrast: dark ? "#1A1712" : "#FFFFFF"
    readonly property color error: dark ? "#FF9B8A" : "#A33A2A"
    readonly property color success: dark ? "#9FD3A8" : "#2F5D3A"

    readonly property int radius: 4
    readonly property int panelHeaderHeight: 36
    readonly property int statusBarHeight: 28
    readonly property int rowHeight: 28
    readonly property int tableHeaderHeight: 26
    readonly property int controlHeight: 32
    readonly property int space1: 4
    readonly property int space2: 8
    readonly property int space3: 12
    readonly property int space4: 16
    readonly property int space5: 24

    readonly property int fontCaption: 11
    readonly property int fontBody: 12
    readonly property int fontDialog: 13
    readonly property int fontSection: 14
    readonly property int fontTitle: 16

    readonly property string uiFont: "Noto Sans"
    readonly property string monoFont: "Noto Sans Mono"
}
