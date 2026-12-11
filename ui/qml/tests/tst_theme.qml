import QtQuick
import QtTest
import ".."

TestCase {
    name: "Theme"

    Theme { id: lightTheme }
    Theme {
        id: darkTheme
        dark: true
    }

    function test_surface_tokens() {
        verify(Qt.colorEqual(lightTheme.surfaceMuted, "#F0ECE3"));
        verify(Qt.colorEqual(darkTheme.surfaceMuted, "#22201C"));
        verify(Qt.colorEqual(lightTheme.selection, "#F4EADA"));
        verify(Qt.colorEqual(darkTheme.selection, "#2B2418"));
        verify(Qt.colorEqual(lightTheme.overlay, "#1413118C"));
        verify(Qt.colorEqual(darkTheme.overlay, "#000000A6"));
    }

    function test_layout_tokens() {
        compare(lightTheme.panelHeaderHeight, 36);
        compare(lightTheme.statusBarHeight, 28);
        compare(lightTheme.rowHeight, 28);
        compare(lightTheme.tableHeaderHeight, 26);
        compare(darkTheme.panelHeaderHeight, 36);
        compare(darkTheme.statusBarHeight, 28);
        compare(darkTheme.rowHeight, 28);
        compare(darkTheme.tableHeaderHeight, 26);
    }

    function test_type_scale() {
        const expected = [11, 12, 13, 14, 16];
        const themes = [lightTheme, darkTheme];
        for (let index = 0; index < themes.length; ++index) {
            compare(themes[index].fontCaption, expected[0]);
            compare(themes[index].fontBody, expected[1]);
            compare(themes[index].fontDialog, expected[2]);
            compare(themes[index].fontSection, expected[3]);
            compare(themes[index].fontTitle, expected[4]);
        }
    }

    function test_light_and_dark_tokens_differ() {
        compare(lightTheme.text === darkTheme.text, false);
        compare(lightTheme.background === darkTheme.background, false);
        compare(lightTheme.surfaceMuted === darkTheme.surfaceMuted, false);
        compare(lightTheme.selection === darkTheme.selection, false);
    }

    function test_fonts_are_installed() {
        compare(lightTheme.uiFont.length > 0, true);
        compare(lightTheme.monoFont.length > 0, true);
    }
}
