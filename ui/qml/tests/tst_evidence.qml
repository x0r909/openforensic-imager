import QtQuick
import QtQuick.Controls
import QtTest
import ".."

TestCase {
    id: testCase
    name: "EvidencePanel"
    when: windowShown
    width: 420
    height: 420

    component MockController: QtObject {
        property int activations: 0
        function addImage() {}
        function activateNode(node) { activations += 1 }
    }

    component MockEvidenceModel: ListModel {
        property int evidenceCount: 0
        function toggle(index) {}
        function nodeAt(index) { return get(index) }
    }

    property var theme: Theme {}
    property var controller: MockController {}
    property var evidenceModel: MockEvidenceModel {}

    EvidenceTree {
        anchors.fill: parent
        theme: testCase.theme
        controller: testCase.controller
        evidenceModel: testCase.evidenceModel
    }

    // The panel is parented to the TestCase root, whose window qmltestrunner
    // leaves hidden; Qt propagates `visible` down, so without this every
    // visibility assertion here would read false and keys would find no focus.
    function initTestCase() {
        testCase.visible = true;
        wait(100);
    }

    function imageRows() {
        return [
            { name: "ws01-cdrive.raw", kind: "RAW", secondary: "RAW · 512 GB",
              verification: "Verified", verificationTone: "verified",
              depth: 0, expandable: true, expanded: true },
            { name: "Partition 1", kind: "512 GB", secondary: "512 GB",
              verification: "", verificationTone: "",
              depth: 1, expandable: false, expanded: false },
            { name: "ws01-ddrive.E01", kind: "EWF1", secondary: "EWF1 · 200 GB",
              verification: "Partial", verificationTone: "partial",
              depth: 0, expandable: false, expanded: false },
            { name: "ws01-edrive.raw", kind: "RAW", secondary: "RAW · 64 GB",
              verification: "Unverified", verificationTone: "unverified",
              depth: 0, expandable: false, expanded: false }
        ];
    }

    function makeTree(rows) {
        evidenceModel.clear();
        for (let index = 0; index < rows.length; ++index) {
            evidenceModel.append(rows[index]);
        }
        evidenceModel.evidenceCount = rows.length;
        wait(50);
        return testCase;
    }

    function test_empty_panel_shows_only_the_empty_state() {
        const harness = makeTree([]);
        const header = findChild(harness, "evidenceHeader");
        verify(header !== null, "missing evidence header");

        const action = findChild(header, "panelHeaderAction");
        verify(action !== null, "missing header action");
        compare(action.visible, false);

        const emptyState = findChild(harness, "evidenceEmptyState");
        verify(emptyState !== null, "missing empty state");
        compare(emptyState.visible, true);
        compare(emptyState.actionText, "Add disk image");

        const list = findChild(harness, "evidenceList");
        verify(list !== null, "missing evidence list");
        compare(list.visible, false);
    }

    function test_rows_state_identity_and_verification() {
        const harness = makeTree(imageRows());
        const list = findChild(harness, "evidenceList");
        const action = findChild(findChild(harness, "evidenceHeader"), "panelHeaderAction");
        compare(action.visible, true);
        compare(action.text, "Add image");
        compare(list.count, 4);

        const raw = list.itemAtIndex(0);
        verify(raw !== null, "missing first row");
        compare(findChild(raw, "rowSecondary").text, "RAW · 512 GB");
        const verified = findChild(raw, "rowVerification");
        verify(verified !== null, "missing verification badge");
        compare(verified.visible, true);
        compare(findChild(verified, "badgeLabel").text, "Verified");
        compare(findChild(verified, "badgeMarker").width, 8);
        verify(Qt.colorEqual(findChild(verified, "badgeMarker").color, harness.theme.success));

        const partition = list.itemAtIndex(1);
        compare(findChild(partition, "rowSecondary").text, "512 GB");
        compare(findChild(partition, "rowVerification").visible, false);

        const ewf = list.itemAtIndex(2);
        compare(findChild(ewf, "rowSecondary").text, "EWF1 · 200 GB");
        const partial = findChild(ewf, "rowVerification");
        compare(findChild(partial, "badgeLabel").text, "Partial");
        verify(Qt.colorEqual(findChild(partial, "badgeMarker").color, harness.theme.accent));

        const unverified = findChild(list.itemAtIndex(3), "rowVerification");
        compare(findChild(unverified, "badgeLabel").text, "Unverified");
        verify(Qt.colorEqual(findChild(unverified, "badgeMarker").color, harness.theme.textMuted));
    }

    function test_selection_matches_between_mouse_and_keyboard() {
        const harness = makeTree(imageRows());
        const list = findChild(harness, "evidenceList");
        const first = list.itemAtIndex(0);
        const second = list.itemAtIndex(1);
        verify(first !== null && second !== null, "missing rows");

        mouseClick(first, first.width / 2, first.height / 2);
        wait(0);
        compare(list.currentIndex, 0);
        compare(list.activeFocus, true);
        verify(Qt.colorEqual(findChild(first, "rowBackground").color, harness.theme.selection));
        compare(findChild(first, "selectionRule").visible, true);
        compare(findChild(first, "selectionRule").width, 2);

        keyClick(Qt.Key_Down);
        wait(0);
        compare(list.currentIndex, 1);
        compare(findChild(first, "selectionRule").visible, false);
        verify(Qt.colorEqual(findChild(second, "rowBackground").color, harness.theme.selection));
        compare(findChild(second, "selectionRule").visible, true);
        compare(findChild(second, "selectionRule").width, 2);
        verify(Qt.colorEqual(findChild(second, "selectionRule").color, harness.theme.accent));

        keyClick(Qt.Key_Return);
        wait(0);
        compare(harness.controller.activations, 1);
    }
}
