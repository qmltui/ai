pragma ComponentBehavior: Bound

import QmlTui
import QmlTui.Controls
import QmlTui.AI

Panel {
    id: root

    property AcpPermissionRequest request: null
    property color accentColor: "ansi:yellow"

    function handleShortcutKey(key: int): bool {
        if (!root.request || root.request.resolved)
            return false;
        if (key === Qt.Key_A || key === Qt.Key_Y) {
            root.request.allowFirst();
            return true;
        }
        if (key === Qt.Key_D || key === Qt.Key_N) {
            root.request.cancel();
            return true;
        }
        if (key >= Qt.Key_1 && key <= Qt.Key_9) {
            const idx = key - Qt.Key_1;
            const opts = root.request.options;
            if (opts && idx < opts.length) {
                root.request.selectOption(opts[idx].optionId);
                return true;
            }
        }
        return false;
    }

    visible: root.request !== null && !root.request.resolved
    implicitHeight: visible ? 4 : 0
    border.style: Border.Rounded
    border.color: root.accentColor

    title: Text {
        text: root.request ? ("! ACP Permission: " + (root.request.toolTitle.length > 0 ? root.request.toolTitle : root.request.toolKind)) : "! ACP Permission"
        bold: true
        color: root.accentColor
    }

    titleTrailing: Text {
        text: root.request && root.request.toolKind.length > 0 ? ("[" + root.request.toolKind.toUpperCase() + "]") : "[ACP]"
        bold: true
        color: "ansi:red"
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        Text {
            Layout.fillWidth: true
            Layout.preferredHeight: 1
            clip: true
            dim: true
            text: root.request ? ("Tool call: " + root.request.toolCallId + " · Press [A] to allow, [1-" + Math.max(1, root.request.options ? root.request.options.length : 1) + "] to pick option, or [D]/[Esc] to deny") : ""
        }

        RowLayout {
            Layout.fillWidth: true
            Layout.preferredHeight: 1
            spacing: 1

            Button {
                objectName: "acpAllowButton"
                Layout.preferredHeight: 1
                topPadding: 0
                bottomPadding: 0
                color: "ansi:green"
                textColor: "ansi:black"
                text: "Allow (A)"
                onClicked: {
                    if (root.request)
                        root.request.allowFirst();
                }
            }

            Button {
                objectName: "acpDenyButton"
                Layout.preferredHeight: 1
                topPadding: 0
                bottomPadding: 0
                color: "ansi:red"
                textColor: "ansi:brightwhite"
                text: "Deny (D)"
                onClicked: {
                    if (root.request)
                        root.request.cancel();
                }
            }

            Item {
                Layout.fillWidth: true
            }
        }
    }
}
