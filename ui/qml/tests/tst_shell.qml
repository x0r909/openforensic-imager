import QtQuick
import QtTest
import ".."

TestCase {
    id: testCase
    name: "WorkbenchShell"
    when: windowShown

    component MockApp: QtObject {
        property bool dark: false
        property bool canNavigateUp: false
        property string caseId: ""
        property string caseDatabasePath: ""
        property string evidenceDescription: ""
        property string acquisitionDestination: ""
        property string acquisitionBaseName: "evidence"
        property string acquisitionFormat: "raw"
        property string reportsDirectory: ""
        signal errorRaised(string message)
        signal casePanelRequested()
        signal evidenceFocusRequested()
        function addImage() {}
        function activateNode(node) {}
        function selectFile(entry) {}
        function openFile(entry) {}
        function navigateUp() {}
        function retryPanelRequest() {}
        function focusEvidence() { evidenceFocusRequested() }
        function cancelJob(jobId) {}
        function createCase() {}
        function addEvidenceToCase() {}
        function requestAcquisitionSource() {}
        function requestVerificationImage() {}
        function requestAcquisitionDestination() {}
        function requestReportsDirectory() {}
        function requestCaseDatabase() {}
    }

    component MockViewerModel: QtObject {
        property var hexRows: []
        property string text: ""
        property string metadata: ""
        property string signature: ""
        property string status: ""
        property bool loading: false
    }

    Component {
        id: shellComponent

        Window {
            width: 1280
            height: 724
            visible: true

            App {
                id: shell
                objectName: "shell"
                anchors.fill: parent
                app: MockApp {}
                evidenceModel: ListModel {
                    property int evidenceCount: 0
                    function toggle(index) {}
                    function nodeAt(index) { return {}; }
                }
                fileModel: ListModel {
                    property string breadcrumb: ""
                    property string failureMessage: ""
                    property bool loading: false
                    property bool failed: false
                    property bool empty: false
                    function entryAt(index) { return {}; }
                }
                propertiesModel: ListModel {}
                taskModel: ListModel {}
                viewerModel: MockViewerModel {}
            }
        }
    }

    function makeShell(width, height) {
        const created = createTemporaryObject(shellComponent, null);
        verify(created !== null, "could not create the workbench shell");
        created.width = width;
        created.height = height;
        wait(50);
        return created;
    }

    function pane(shellWindow, name) {
        const item = findChild(shellWindow, name);
        verify(item !== null, "missing pane " + name);
        return item;
    }

    function drag(shellWindow, handleName, fromX, fromY, toX, toY) {
        const handle = findChild(shellWindow, handleName);
        verify(handle !== null, "missing handle " + handleName);
        mousePress(handle, fromX, fromY, Qt.LeftButton);
        mouseMove(handle, toX, toY);
        mouseRelease(handle, toX, toY, Qt.LeftButton);
        wait(50);
    }

    function test_default_layout() {
        const shellWindow = makeShell(1280, 724);
        compare(findChild(shellWindow, "shell").compact, false);
        compare(pane(shellWindow, "evidencePane").width, 300);
        compare(pane(shellWindow, "centerPane").width, 660);
        compare(pane(shellWindow, "railPane").width, 320);
        compare(pane(shellWindow, "fileListPane").height, 424);
        compare(pane(shellWindow, "viewerPane").height, 300);
        compare(pane(shellWindow, "propertiesPane").height, 424);
        compare(pane(shellWindow, "tasksPane").height, 300);
    }

    function test_minimum_layout() {
        const shellWindow = makeShell(960, 544);
        compare(findChild(shellWindow, "shell").compact, true);
        compare(pane(shellWindow, "evidencePane").width, 240);
        compare(pane(shellWindow, "centerPane").width, 480);
        compare(pane(shellWindow, "railPane").width, 240);
        compare(pane(shellWindow, "fileListPane").height, 304);
        compare(pane(shellWindow, "viewerPane").height, 240);
        compare(pane(shellWindow, "propertiesPane").height, 344);
        compare(pane(shellWindow, "tasksPane").height, 200);
    }

    function test_evidence_seam_resizes_columns() {
        const shellWindow = makeShell(1280, 724);
        drag(shellWindow, "evidenceDrag", 6, 100, 56, 100);
        compare(pane(shellWindow, "evidencePane").width, 350);
        compare(pane(shellWindow, "centerPane").width, 610);
        compare(pane(shellWindow, "railPane").width, 320);
    }

    function test_rail_seam_resizes_columns() {
        const shellWindow = makeShell(1280, 724);
        drag(shellWindow, "railDrag", 6, 100, -44, 100);
        compare(pane(shellWindow, "evidencePane").width, 300);
        compare(pane(shellWindow, "centerPane").width, 610);
        compare(pane(shellWindow, "railPane").width, 370);
    }

    function test_viewer_seam_resizes_rows() {
        const shellWindow = makeShell(1280, 724);
        drag(shellWindow, "viewerDrag", 300, 6, 300, 56);
        compare(pane(shellWindow, "fileListPane").height, 474);
        compare(pane(shellWindow, "viewerPane").height, 250);
        compare(pane(shellWindow, "tasksPane").height, 300);
    }

    function test_tasks_seam_resizes_rows() {
        const shellWindow = makeShell(1280, 724);
        drag(shellWindow, "tasksDrag", 100, 6, 100, 56);
        compare(pane(shellWindow, "propertiesPane").height, 474);
        compare(pane(shellWindow, "tasksPane").height, 250);
        compare(pane(shellWindow, "viewerPane").height, 300);
    }

    function test_seam_drag_stops_at_minimum() {
        const shellWindow = makeShell(1280, 724);
        drag(shellWindow, "evidenceDrag", 6, 100, -294, 100);
        compare(pane(shellWindow, "evidencePane").width, 200);
        compare(pane(shellWindow, "centerPane").width, 760);
    }

    function test_evidence_header_action_follows_model() {
        const shellWindow = makeShell(1280, 724);
        const header = findChild(shellWindow, "evidenceHeader");
        verify(header !== null, "missing evidence header");
        const action = findChild(header, "panelHeaderAction");
        verify(action !== null, "missing evidence header action");

        compare(action.visible, false);

        findChild(shellWindow, "shell").evidenceModel.evidenceCount = 1;
        wait(0);
        compare(action.visible, true);
        compare(action.text, "Add image");
        compare(action.height, 28);
    }

    function test_dark_theme_applies_to_surfaces() {
        const shellWindow = makeShell(1280, 724);
        const shell = findChild(shellWindow, "shell");
        const header = findChild(shellWindow, "evidenceHeader");
        verify(Qt.colorEqual(header.color, "#F0ECE3"));

        shell.app.dark = true;
        wait(0);

        verify(Qt.colorEqual(header.color, "#22201C"));
        verify(Qt.colorEqual(pane(shellWindow, "evidencePane").color, "#141311"));
    }

    function test_error_raised_shows_banner() {
        const shellWindow = makeShell(1280, 724);
        const banner = findChild(shellWindow, "errorBanner");
        verify(banner !== null, "missing error banner");
        compare(banner.visible, false);

        findChild(shellWindow, "shell").app.errorRaised("Directory could not be read.");

        compare(banner.visible, true);
        compare(banner.body, "Directory could not be read.");
    }
}
