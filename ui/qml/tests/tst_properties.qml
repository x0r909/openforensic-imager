import QtQuick
import QtQuick.Controls
import QtTest
import ".."

TestCase {
    id: testCase
    name: "PropertiesPanel"
    when: windowShown
    width: 320
    height: 424

    property var theme: Theme {}

    // The four groups the ticket names, with the two digest rows the design
    // gives a mono column and a block.
    ListModel {
        id: properties
        ListElement {
            group: "SELECTION"; groupStart: true; key: "Name"
            value: "IMG_2041.jpg"; provenance: ""; monospace: false; block: false
        }
        ListElement {
            group: "TIMESTAMPS"; groupStart: true; key: "Created"
            value: "2025-03-11 09:14:22 UTC"
            provenance: "NTFS $STANDARD_INFORMATION (UTC)"; monospace: false; block: false
        }
        ListElement {
            group: "EVIDENCE"; groupStart: true; key: "MD5"
            value: "d41d8cd98f00b204e9800998ecf8427e"; provenance: ""; monospace: true; block: false
        }
        ListElement {
            group: "EVIDENCE"; groupStart: false; key: "SHA-256"
            value: "9f2c1d3e4b5a60718293a4b5c6d7e8f90112233445566778899aabbccddeeff0"
            provenance: ""; monospace: true; block: true
        }
        ListElement {
            group: "SOURCE"; groupStart: true; key: "Access"
            value: "Read-only"; provenance: ""; monospace: false; block: false
        }
    }

    PropertiesPanel {
        id: panel
        anchors.fill: parent
        theme: testCase.theme
        propertiesModel: properties
    }

    function initTestCase() {
        testCase.visible = true;
        wait(100);
    }

    // ListView delegates are not in a plain child walk, so this collects by
    // object name through the content item.
    function collect(name) {
        const found = [];
        const list = findChild(panel, "propertyList");
        if (list === null) {
            return found;
        }
        function walk(node) {
            if (node.objectName === name) {
                found.push(node);
            }
            const kids = node.children;
            for (let i = 0; i < kids.length; ++i) {
                walk(kids[i]);
            }
        }
        walk(list);
        return found;
    }

    function test_groups_are_named_and_labelled() {
        const labels = collect("propertyGroup").filter(label => label.visible);
        compare(labels.length, 4);
        compare(labels.map(label => label.text),
                ["SELECTION", "TIMESTAMPS", "EVIDENCE", "SOURCE"]);
        // 11px group labels, from the type scale.
        compare(labels[0].font.pixelSize, 11);
        compare(labels[0].textFormat, Text.PlainText);
    }

    function test_sha256_is_an_unelided_mono_block() {
        // Every delegate builds its block, so only the visible one counts.
        const blocks = collect("propertyBlock").filter(block => block.visible);
        compare(blocks.length, 1);
        const digest = blocks[0].children.find(child => child.objectName
                                              === "propertyBlockValue");
        verify(digest !== undefined, "missing block value");
        compare(digest.text,
                "9f2c1d3e4b5a60718293a4b5c6d7e8f90112233445566778899aabbccddeeff0");
        compare(digest.textFormat, Text.PlainText);
        compare(digest.elide, Text.ElideNone);
        compare(digest.wrapMode, Text.WrapAnywhere);
        compare(digest.font.family, theme.monoFont);
        // The block gets its own lines, so the shared key/value row is hidden.
        const inline = collect("propertyValue").filter(value => value.text
                                                     === digest.text);
        for (const value of inline) {
            verify(!value.parent.visible, "the SHA-256 row also drew inline");
        }
    }

    function test_technical_values_are_mono() {
        const values = collect("propertyValue").filter(value => value.visible);
        const md5 = values.find(value => value.text
                                === "d41d8cd98f00b204e9800998ecf8427e");
        verify(md5 !== undefined, "missing MD5 row");
        compare(md5.font.family, theme.monoFont);
        const name = values.find(value => value.text === "IMG_2041.jpg");
        verify(name !== undefined, "missing name row");
        compare(name.font.family, theme.uiFont);
    }

    function test_provenance_is_its_own_line() {
        const rows = collect("propertyProvenance").filter(row => row.visible);
        compare(rows.length, 1);
        compare(rows[0].text, "NTFS $STANDARD_INFORMATION (UTC)");
    }
}
