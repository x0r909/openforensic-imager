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
        property int retries: 0
        property int upRequests: 0
        property int focusRequests: 0
        function navigateUp() { upRequests += 1 }
        function retryPanelRequest() { retries += 1 }
        function focusEvidence() { focusRequests += 1 }
        function addImage() {}
        function selectFile(entry) { selections += 1 }
        function openFile(entry) { activations += 1 }
    }

    component MockFileModel: ListModel {
        property string breadcrumb: ""
        property string failureMessage: ""
        property bool failedBeforeListing: false
        property bool loading: false
        property bool failed: false
        property bool empty: false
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
              deleted: false, unknownMetadata: false, isDirectory: false },
            { name: "system", sizeText: "0 B", typeText: "Directory",
              metadataText: "3", statusText: "Allocated",
              deleted: false, unknownMetadata: false, isDirectory: true },
            { name: "old.log", sizeText: "1 KB", typeText: "File",
              metadataText: "7", statusText: "Deleted",
              deleted: true, unknownMetadata: false, isDirectory: false },
            { name: "orphan.bin", sizeText: "2 KB", typeText: "Unknown",
              metadataText: "0", statusText: "Unknown metadata",
              deleted: false, unknownMetadata: true, isDirectory: false }
        ];
    }

    function makeList(rows) {
        controller.selections = 0;
        controller.activations = 0;
        controller.retries = 0;
        controller.upRequests = 0;
        controller.focusRequests = 0;
        fileModel.clear();
        fileModel.loading = false;
        fileModel.failed = false;
        fileModel.empty = rows.length === 0;
        fileModel.failureMessage = "";
        fileModel.failedBeforeListing = false;
        for (let index = 0; index < rows.length; ++index) {
            fileModel.append(rows[index]);
        }
        wait(50);
        // A previous test may have left focus on the empty-state action; each
        // selection test starts from the list so keyboard navigation is real.
        const list = findChild(testCase, "fileList");
        if (list !== null) {
            list.forceActiveFocus();
        }
        wait(0);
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

    function test_breadcrumb_elides_the_middle_and_keeps_the_trail() {
        const harness = makeList(fileRows());
        harness.fileModel.breadcrumb =
            "ws01-cdrive.raw / Partition 1 (NTFS) / Users / examiner";
        wait(0);
        const breadcrumb = findChild(harness, "fileBreadcrumb");
        verify(breadcrumb !== null, "missing breadcrumb");
        compare(breadcrumb.text,
                "ws01-cdrive.raw / Partition 1 (NTFS) / Users / examiner");
        compare(breadcrumb.elide, Text.ElideMiddle);
        compare(breadcrumb.Accessible.description,
                "ws01-cdrive.raw / Partition 1 (NTFS) / Users / examiner");

        // The tooltip redraws the same evidence text without parsing it.
        const tip = findChild(breadcrumb, "breadcrumbTooltip");
        verify(tip !== null, "missing breadcrumb tooltip");
        compare(tip.contentItem.textFormat, Text.PlainText);
        compare(tip.contentItem.text,
                "ws01-cdrive.raw / Partition 1 (NTFS) / Users / examiner");
    }

    function test_columns_match_the_reference_proportions() {
        const harness = makeList(fileRows());
        const header = findChild(harness, "fileListHeader");
        verify(header !== null, "missing table header");
        compare(header.width, 660 - 2 * harness.theme.space3);

        const expected = [0.40, 0.10, 0.14, 0.22, 0.14];
        const names = ["nameColumn", "sizeColumn", "typeColumn",
                       "metadataColumn", "statusColumn"];
        for (let index = 0; index < names.length; ++index) {
            const column = findChild(header, names[index]);
            verify(column !== null, "missing column " + names[index]);
            verify(Math.abs(column.width - header.width * expected[index]) < 1,
                   names[index] + " is " + column.width + "px, expected "
                   + (header.width * expected[index]) + "px");
        }
    }

    function test_deleted_and_unknown_metadata_render_as_text_badges() {
        const harness = makeList(fileRows());
        const list = findChild(harness, "fileList");
        const deletedRow = list.itemAtIndex(2);
        const unknownRow = list.itemAtIndex(3);
        verify(deletedRow !== null && unknownRow !== null, "missing status rows");

        const deleted = findChild(deletedRow, "deletedBadge");
        compare(deleted.visible, true);
        compare(findChild(deleted, "badgeLabel").text, "Deleted");
        verify(Qt.colorEqual(findChild(deleted, "badgeMarker").color,
                             harness.theme.error));

        const unknown = findChild(unknownRow, "unknownMetadataBadge");
        compare(unknown.visible, true);
        compare(findChild(unknown, "badgeLabel").text, "Unknown metadata");
        verify(Qt.colorEqual(findChild(unknown, "badgeMarker").color,
                             harness.theme.textMuted));
        compare(findChild(unknownRow, "statusText").visible, false);

        const allocated = findChild(list.itemAtIndex(0), "statusText");
        compare(allocated.visible, true);
        compare(allocated.text, "Allocated");
        compare(findChild(list.itemAtIndex(0), "deletedBadge").visible, false);
        compare(findChild(list.itemAtIndex(0), "unknownMetadataBadge").visible, false);
    }

    function test_up_is_disabled_at_the_root() {
        const harness = makeList(fileRows());
        const up = findChild(harness, "upButton");
        verify(up !== null, "missing Up");
        compare(up.enabled, false);
        harness.controller.canNavigateUp = true;
        wait(0);
        compare(up.enabled, true);
    }

    function test_empty_loading_and_failed_states_name_the_next_action() {
        // Failed: Retry re-runs the request that failed.
        let harness = makeList([]);
        harness.fileModel.failed = true;
        harness.fileModel.empty = false;
        harness.fileModel.failureMessage = "Permission denied.";
        wait(0);
        let state = findChild(harness, "fileListEmptyState");
        verify(state !== null, "missing empty state");
        compare(state.visible, true);
        compare(state.title, "Directory could not be read");
        compare(state.body, "Permission denied.");
        compare(state.actionText, "Retry");
        verify(Qt.colorEqual(findChild(state, "emptyTitle").color,
                             harness.theme.error));
        mouseClick(findChild(state, "emptyAction"), 10, 10);
        wait(0);
        compare(harness.controller.retries, 1);

        // A failure before any directory was read says so, instead of claiming
        // a directory could not be read.
        harness.fileModel.failedBeforeListing = true;
        wait(0);
        compare(state.title, "Partition could not be opened");
        compare(state.actionText, "Retry");
        harness.fileModel.failedBeforeListing = false;

        // Loading: the next action is Up once the listing finishes.
        harness.fileModel.failed = false;
        harness.fileModel.loading = true;
        harness.controller.canNavigateUp = true;
        wait(0);
        compare(state.title, "Loading entries…");
        verify(state.body.indexOf("Use Up") >= 0);
        compare(state.busy, true);
        compare(state.actionText, "Up");
        mouseClick(findChild(state, "emptyAction"), 10, 10);
        wait(0);
        compare(harness.controller.upRequests, 1);

        // Loading at the filesystem root: no parent to go up to, so the next
        // action moves focus to Evidence instead of leaving no action at all.
        harness.controller.canNavigateUp = false;
        wait(0);
        compare(state.title, "Loading entries…");
        compare(state.actionText, "Choose partition");
        verify(state.body.indexOf("partition") >= 0);
        mouseClick(findChild(state, "emptyAction"), 10, 10);
        wait(0);
        compare(harness.controller.focusRequests, 1);
        harness.controller.canNavigateUp = true;

        // Empty directory: Up returns to the parent.
        harness.fileModel.loading = false;
        harness.fileModel.empty = true;
        wait(0);
        compare(state.title, "No entries");
        verify(state.body.indexOf("Use Up") >= 0);
        compare(state.busy, false);
        compare(state.actionText, "Up");
        mouseClick(findChild(state, "emptyAction"), 10, 10);
        wait(0);
        compare(harness.controller.upRequests, 2);

        // An empty root cannot go up; the action moves focus to Evidence.
        harness.controller.canNavigateUp = false;
        wait(0);
        compare(state.actionText, "Choose partition");
        verify(state.body.indexOf("Choose another partition") >= 0);
        mouseClick(findChild(state, "emptyAction"), 10, 10);
        wait(0);
        compare(harness.controller.focusRequests, 2);

        // Nothing selected: the next action adds an image.
        harness.fileModel.empty = false;
        wait(0);
        compare(state.title, "No filesystem selected");
        compare(state.actionText, "Add disk image");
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
