import QtQuick
import QtQuick.Controls
import QtTest
import ".."

TestCase {
    id: testCase
    name: "FileListPanel"
    when: windowShown
    width: 660
    height: 420

    component MockController: QtObject {
        property bool canNavigateUp: false
        property int selections: 0
        property int activations: 0
        function navigateUp() {}
        function addImage() {}
        function selectFile(entry) { selections += 1 }
        function openFile(entry) { activations += 1 }
    }

    component MockFileModel: ListModel {
        property string locationLabel: "/"
        property string emptyMessage: "No directory selected."
        property bool loading: false
        function rowCount() { return count }
        function entryAt(index) { return get(index) }
    }

    property var theme: Theme {}
    property var controller: MockController {}
    property var fileModel: MockFileModel {}

    FileList {
        anchors.fill: parent
        theme: testCase.theme
        controller: testCase.controller
        fileModel: testCase.fileModel
    }

    // The panel is parented to the TestCase root, whose window qmltestrunner
    // leaves hidden; Qt propagates `visible` down, so without this every
    // visibility assertion here would read false and keys would find no focus.
    function initTestCase() {
        testCase.visible = true;
        wait(100);
    }

    function fileRows() {
        return [
            { name: "hello.txt", sizeText: "16 B", typeText: "File",
              metadataText: "42", statusText: "Allocated",
              deleted: false, isDirectory: false },
            { name: "system", sizeText: "0 B", typeText: "Directory",
              metadataText: "3", statusText: "Allocated",
              deleted: false, isDirectory: true },
            { name: "old.log", sizeText: "1 KB", typeText: "File",
              metadataText: "7", statusText: "Deleted",
              deleted: true, isDirectory: false }
        ];
    }

    function makeList(rows) {
        controller.selections = 0;
        controller.activations = 0;
        fileModel.clear();
        for (let index = 0; index < rows.length; ++index) {
            fileModel.append(rows[index]);
        }
        wait(50);
        return testCase;
    }

    function test_selection_draws_fill_and_rule() {
        const harness = makeList(fileRows());
        const list = findChild(harness, "fileList");
        verify(list !== null, "missing file list");
        const first = list.itemAtIndex(0);
        const second = list.itemAtIndex(1);
        verify(first !== null && second !== null, "missing rows");

        mouseClick(second, second.width / 2, second.height / 2);
        wait(0);
        compare(list.currentIndex, 1);
        compare(list.activeFocus, true);
        compare(harness.controller.selections, 1);
        verify(Qt.colorEqual(findChild(second, "rowBackground").color, harness.theme.selection));
        const rule = findChild(second, "selectionRule");
        compare(rule.visible, true);
        compare(rule.width, 2);
        verify(Qt.colorEqual(rule.color, harness.theme.accent));
        compare(findChild(first, "selectionRule").visible, false);

        mouseClick(first, first.width / 2, first.height / 2);
        wait(0);
        compare(list.currentIndex, 0);
        compare(findChild(second, "selectionRule").visible, false);
        verify(Qt.colorEqual(findChild(first, "rowBackground").color, harness.theme.selection));
        compare(findChild(first, "selectionRule").visible, true);
    }

    function test_keyboard_selection_matches_mouse() {
        const harness = makeList(fileRows());
        const list = findChild(harness, "fileList");
        const first = list.itemAtIndex(0);
        const second = list.itemAtIndex(1);
        verify(first !== null && second !== null, "missing rows");

        mouseClick(first, first.width / 2, first.height / 2);
        wait(0);
        compare(list.currentIndex, 0);

        keyClick(Qt.Key_Down);
        wait(0);
        compare(list.currentIndex, 1);
        compare(findChild(first, "selectionRule").visible, false);
        verify(Qt.colorEqual(findChild(second, "rowBackground").color, harness.theme.selection));
        compare(findChild(second, "selectionRule").visible, true);
        verify(Qt.colorEqual(findChild(second, "selectionRule").color, harness.theme.accent));
    }
}
