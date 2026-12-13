pragma ComponentBehavior: Bound

import QmlTui
import QmlTui.Controls
import QmlTui.AI

Panel {
    id: root

    property AiApprovalRequest request: null
    property color accentColor: "ansi:yellow"

    function formatArguments(args: var): string {
        if (!args)
            return "";
        try {
            return JSON.stringify(args);
        } catch (e) {
            return String(args);
        }
    }

    function handleShortcutKey(key: int): bool {
        if (!root.request || root.request.resolved)
            return false;
        if (key === Qt.Key_A || key === Qt.Key_Y) {
            root.request.approve();
            return true;
        }
        if (key === Qt.Key_S) {
            root.request.approveForSession();
            return true;
        }
        if (key === Qt.Key_D || key === Qt.Key_N) {
            root.request.deny("Denied by user");
            return true;
        }
        return false;
    }

    visible: root.request !== null && !root.request.resolved
    implicitHeight: visible ? 4 : 0
    border.style: Border.Rounded
    border.color: root.accentColor

    title: Text {
        text: root.request ? (" ! Approve Tool: " + root.request.displayName + " ") : " ! Tool Approval "
        bold: true
        color: root.accentColor
    }

    titleTrailing: Text {
        text: root.request && root.request.safety === Ai.Mutating ? " [MUTATING] " : " [READ] "
        bold: true
        color: root.request && root.request.safety === Ai.Mutating ? "ansi:red" : "ansi:cyan"
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        Text {
            Layout.fillWidth: true
            Layout.preferredHeight: 1
            clip: true
            dim: true
            text: root.request ? (root.request.toolName + "(" + root.formatArguments(root.request.arguments) + ")") : ""
        }

        RowLayout {
            Layout.fillWidth: true
            Layout.preferredHeight: 1
            spacing: 1

            Button {
                objectName: "approveOnceButton"
                Layout.preferredHeight: 1
                topPadding: 0
                bottomPadding: 0
                color: "ansi:green"
                textColor: "ansi:black"
                text: "Allow (A)"
                onClicked: {
                    if (root.request)
                        root.request.approve();
                }
            }

            Button {
                objectName: "approveSessionButton"
                Layout.preferredHeight: 1
                topPadding: 0
                bottomPadding: 0
                color: "ansi:cyan"
                textColor: "ansi:black"
                text: "Session (S)"
                onClicked: {
                    if (root.request)
                        root.request.approveForSession();
                }
            }

            Button {
                objectName: "denyButton"
                Layout.preferredHeight: 1
                topPadding: 0
                bottomPadding: 0
                color: "ansi:red"
                textColor: "ansi:brightwhite"
                text: "Deny (D)"
                onClicked: {
                    if (root.request)
                        root.request.deny("Denied by user");
                }
            }

            Item {
                Layout.fillWidth: true
            }
        }
    }
}
