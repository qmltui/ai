pragma ComponentBehavior: Bound

import QtQml
import QmlTui
import QmlTui.Controls
import QmlTui.AI
import AiHelloExample

Terminal {
    id: root

    property int rightTab: 0 // 0: Live Artifact, 1: Generated QML, 2: Diagnostics

    readonly property int resolvedProviderKind: {
        const p = AppConfig.providerName;
        if (p === "ollama")
            return AiProvider.Ollama;
        if (p === "llamacpp")
            return AiProvider.LlamaCpp;
        if (p === "openai")
            return AiProvider.OpenAI;
        if (p === "openai_responses")
            return AiProvider.OpenAIResponses;
        if (p === "claude")
            return AiProvider.Claude;
        if (p === "google")
            return AiProvider.Google;
        if (p === "mistral")
            return AiProvider.Mistral;
        return AiProvider.Mock;
    }

    readonly property string resolvedApiKeyEnv: {
        const p = AppConfig.providerName;
        if (p === "claude")
            return "ANTHROPIC_API_KEY";
        if (p === "google")
            return "GEMINI_API_KEY";
        if (p === "mistral")
            return "MISTRAL_API_KEY";
        if (p === "openai" || p === "openai_responses")
            return "OPENAI_API_KEY";
        return "";
    }

    readonly property string brokenServiceQml: "import QtQuick 2.15\n" + "Rectangle { color: 'blue'; Text { text: 'Broken QtQuick draft' } }\n"

    readonly property string healthyServiceQml: "pragma ComponentBehavior: Bound\n" + "import QmlTui\n" + "import QmlTui.Controls\n" + "ColumnLayout {\n" + "    anchors.fill: parent\n" + "    spacing: 1\n" + "    RowLayout {\n" + "        Layout.fillWidth: true\n" + "        Layout.preferredHeight: 1\n" + "        spacing: 2\n" + "        Text { text: 'Healthy: ' + metrics.healthyCount; bold: true; color: 'ansi:brightgreen' }\n" + "        Text { text: 'Warn: ' + metrics.degradedCount; bold: true; color: metrics.degradedCount > 0 ? 'ansi:yellow' : 'ansi:green' }\n" + "        Text { text: 'Avg: ' + metrics.avgLatencyMs + 'ms'; color: 'ansi:cyan' }\n" + "        Item { Layout.fillWidth: true }\n" + "    }\n" + "    RowLayout {\n" + "        Layout.fillWidth: true\n" + "        Layout.preferredHeight: 1\n" + "        spacing: 1\n" + "        Text { text: 'Trend:'; dim: true }\n" + "        Sparkline {\n" + "            Layout.fillWidth: true\n" + "            Layout.preferredHeight: 1\n" + "            values: metrics.latencyHistory\n" + "            from: 0\n" + "            to: 120\n" + "            color: 'ansi:cyan'\n" + "        }\n" + "    }\n" + "    Rectangle {\n" + "        Layout.fillWidth: true\n" + "        Layout.fillHeight: true\n" + "        border.style: Border.Single\n" + "        border.color: 'ansi:brightblack'\n" + "        ListView {\n" + "            anchors.fill: parent\n" + "            model: servicesModel\n" + "            delegate: RowLayout {\n" + "                required property string serviceName\n" + "                required property string status\n" + "                required property int latencyMs\n" + "                required property int cpuPct\n" + "                width: ListView.view ? ListView.view.width : 36\n" + "                height: 1\n" + "                spacing: 1\n" + "                Text { Layout.fillWidth: true; text: serviceName; clip: true }\n" + "                Text { text: latencyMs + 'ms'; color: latencyMs > metrics.alertThresholdMs ? 'ansi:yellow' : 'default' }\n" + "                Text { text: cpuPct + '%'; dim: true }\n" + "                Text { text: status; bold: true; color: status === 'OK' ? 'ansi:green' : 'ansi:red' }\n" + "            }\n" + "        }\n" + "    }\n" + "    RowLayout {\n" + "        Layout.fillWidth: true\n" + "        Layout.preferredHeight: 1\n" + "        spacing: 1\n" + "        Button { objectName: 'artifactSpikeBtn'; Layout.preferredHeight: 1; topPadding: 0; bottomPadding: 0; color: 'ansi:yellow'; textColor: 'ansi:black'; text: 'Spike'; onClicked: artifactHost.emitAction('spike', ({})) }\n" + "        Button { objectName: 'artifactAckBtn'; Layout.preferredHeight: 1; topPadding: 0; bottomPadding: 0; color: 'ansi:green'; textColor: 'ansi:black'; text: 'Ack Alerts'; onClicked: artifactHost.emitAction('ack', ({})) }\n" + "        Text { Layout.fillWidth: true; text: metrics.lastAction; dim: true; clip: true }\n" + "    }\n" + "}\n"

    readonly property string alertControlQml: "pragma ComponentBehavior: Bound\n" + "import QmlTui\n" + "import QmlTui.Controls\n" + "ColumnLayout {\n" + "    anchors.fill: parent\n" + "    spacing: 1\n" + "    Text { Layout.fillWidth: true; Layout.preferredHeight: 1; text: 'Alert SLA Control (Threshold: ' + metrics.alertThresholdMs + 'ms)'; bold: true; color: 'ansi:brightcyan'; clip: true }\n" + "    Slider {\n" + "        objectName: 'artifactThresholdSlider'\n" + "        Layout.fillWidth: true\n" + "        Layout.preferredHeight: 1\n" + "        from: 20\n" + "        to: 160\n" + "        stepSize: 10\n" + "        value: metrics.alertThresholdMs\n" + "        onValueChanged: artifactHost.emitAction('set_threshold', ({ thresholdMs: Math.round(value) }))\n" + "    }\n" + "    RowLayout {\n" + "        Layout.fillWidth: true\n" + "        Layout.preferredHeight: 1\n" + "        spacing: 1\n" + "        Text { text: 'Load:'; dim: true }\n" + "        ProgressBar {\n" + "            Layout.fillWidth: true\n" + "            Layout.preferredHeight: 1\n" + "            from: 0\n" + "            to: 150\n" + "            value: metrics.avgLatencyMs\n" + "            showPercentage: true\n" + "            color: metrics.degradedCount > 0 ? 'ansi:yellow' : 'ansi:green'\n" + "        }\n" + "    }\n" + "    Rectangle {\n" + "        Layout.fillWidth: true\n" + "        Layout.fillHeight: true\n" + "        border.style: Border.Single\n" + "        border.color: 'ansi:brightblack'\n" + "        ListView {\n" + "            anchors.fill: parent\n" + "            model: servicesModel\n" + "            delegate: RowLayout {\n" + "                required property string serviceName\n" + "                required property string status\n" + "                required property int latencyMs\n" + "                width: ListView.view ? ListView.view.width : 36\n" + "                height: 1\n" + "                spacing: 1\n" + "                Text { Layout.fillWidth: true; text: serviceName; clip: true }\n" + "                Text { text: latencyMs + 'ms' }\n" + "                Text { text: status === 'OK' ? '[OK]' : '[ALERT]'; bold: true; color: status === 'OK' ? 'ansi:green' : 'ansi:red' }\n" + "            }\n" + "        }\n" + "    }\n" + "    RowLayout {\n" + "        Layout.fillWidth: true\n" + "        Layout.preferredHeight: 1\n" + "        spacing: 1\n" + "        Button { objectName: 'artifactAckBtn'; Layout.preferredHeight: 1; topPadding: 0; bottomPadding: 0; color: 'ansi:green'; textColor: 'ansi:black'; text: 'Ack Alerts'; onClicked: artifactHost.emitAction('ack', ({})) }\n" + "        Button { objectName: 'artifactResetBtn'; Layout.preferredHeight: 1; topPadding: 0; bottomPadding: 0; color: 'ansi:brightblack'; textColor: 'ansi:brightwhite'; text: 'Reset'; onClicked: artifactHost.emitAction('reset', ({})) }\n" + "        Text { Layout.fillWidth: true; text: metrics.lastAction; dim: true; clip: true }\n" + "    }\n" + "}\n"

    function submitPrompt(text: string): void {
        const trimmed = text.trim();
        if (trimmed.length === 0 || aiSession.busy)
            return;
        promptInput.text = "";
        root.rightTab = 0;
        aiSession.send(trimmed);
    }

    function sendPresetHealth(): void {
        root.submitPrompt("Build a live service health monitor");
    }

    function sendPresetAlerts(): void {
        root.submitPrompt("Add alert threshold controls and set threshold to 60ms");
    }

    focus: true

    Keys.onPressed: event => {
        if ((event.modifiers & Qt.ControlModifier) && event.key === Qt.Key_Q) {
            Qt.quit();
            event.accepted = true;
            return;
        }
        if (event.key === Qt.Key_Escape) {
            if (aiSession.pendingApproval && !aiSession.pendingApproval.resolved) {
                aiSession.pendingApproval.deny("Cancelled with Escape");
            } else if (promptInput.activeFocus) {
                if (promptInput.text.length > 0)
                    promptInput.text = "";
                else
                    root.focus = true;
            } else if (root.rightTab !== 0) {
                root.rightTab = 0;
            } else if (aiSession.busy) {
                aiSession.cancel();
            } else {
                Qt.quit();
            }
            event.accepted = true;
            return;
        }
        if (promptInput.activeFocus)
            return;
        if (approvalBanner.visible && approvalBanner.handleShortcutKey(event.key)) {
            event.accepted = true;
            return;
        }
        if (event.key === Qt.Key_1) {
            root.sendPresetHealth();
            event.accepted = true;
        } else if (event.key === Qt.Key_2) {
            root.sendPresetAlerts();
            event.accepted = true;
        } else if (event.key === Qt.Key_S) {
            root.rightTab = (root.rightTab + 1) % 3;
            event.accepted = true;
        } else if (event.key === Qt.Key_Slash) {
            promptInput.focus = true;
            event.accepted = true;
        } else if (event.key === Qt.Key_Q) {
            Qt.quit();
            event.accepted = true;
        }
    }

    SampleMetrics {
        id: sampleMetrics
    }

    AiProvider {
        id: aiProvider
        kind: root.resolvedProviderKind
        url: AppConfig.url
        apiKeyEnvVar: root.resolvedApiKeyEnv
        model: AppConfig.modelName.length > 0 ? AppConfig.modelName : "mock-coder-v1"
        mockChunkDelayMs: 12
        mockScript: [
            {
                match: "health monitor",
                reusable: true,
                thinking: "Inspecting live ServiceListModel and drafting a QML monitor...",
                toolCalls: [
                    {
                        name: "render_artifact",
                        arguments: {
                            title: "Service Health Monitor",
                            qml: root.brokenServiceQml
                        }
                    }
                ],
                promptTokens: 110,
                completionTokens: 28
            },
            {
                onToolError: true,
                reusable: true,
                thinking: "Caught QtQuick import diagnostic — switching to QmlTui + QmlTui.Controls.",
                toolCalls: [
                    {
                        name: "render_artifact",
                        arguments: {
                            title: "Service Health Monitor",
                            qml: root.healthyServiceQml
                        }
                    }
                ],
                promptTokens: 165,
                completionTokens: 96
            },
            {
                match: "alert threshold",
                reusable: true,
                thinking: "Threshold update mutates live SLA state — requesting tool approval first.",
                toolCalls: [
                    {
                        name: "set_alert_threshold",
                        arguments: {
                            thresholdMs: 60
                        }
                    }
                ],
                promptTokens: 140,
                completionTokens: 32
            },
            {
                onToolSuccess: true,
                match: "Threshold updated",
                reusable: true,
                thinking: "Threshold approved and applied — rendering interactive SLA control.",
                toolCalls: [
                    {
                        name: "render_artifact",
                        arguments: {
                            title: "Alert SLA Control",
                            qml: root.alertControlQml
                        }
                    }
                ],
                promptTokens: 180,
                completionTokens: 84
            },
            {
                onToolSuccess: true,
                reusable: true,
                chunks: ["Mounted live interactive widget ", "bound directly to SampleMetrics. ", "Use buttons or press [S] to inspect QML."],
                promptTokens: 190,
                completionTokens: 24
            }
        ]
    }

    AiSession {
        id: aiSession
        provider: aiProvider
        systemPrompt: "You are a concise QmlTui terminal UI engineer."

        AiTool {
            name: "set_alert_threshold"
            displayName: "Update Alert Threshold"
            description: "Mutate the live service alert latency threshold in milliseconds."
            safety: Ai.Mutating
            parametersSchema: ({
                    thresholdMs: {
                        type: "integer",
                        description: "New alert latency threshold in ms (10-250)",
                        required: true
                    }
                })
            onInvoked: call => {
                const ms = Number(call.arguments.thresholdMs);
                if (!isNaN(ms) && ms >= 10 && ms <= 250) {
                    sampleMetrics.alertThresholdMs = Math.round(ms);
                    sampleMetrics.recordAction("Threshold set to " + sampleMetrics.alertThresholdMs + "ms");
                    call.resolve("Threshold updated to " + sampleMetrics.alertThresholdMs + "ms");
                } else {
                    call.reject("thresholdMs must be between 10 and 250");
                }
            }
        }
    }

    ArtifactGenerator {
        id: artifactGen
        session: aiSession
        target: artifactView
        maxRetries: 3
        contextSchema: ({
                metrics: "SampleMetrics { alertThresholdMs, healthyCount, degradedCount, avgLatencyMs, latencyHistory, lastAction }",
                servicesModel: "ListModel with roles: serviceName, status, latencyMs, cpuPct, rps"
            })
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        // Top header bar
        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 1
            color: "ansi:blue"

            RowLayout {
                anchors.fill: parent
                spacing: 1

                Text {
                    text: " ◆ QmlTui.AI "
                    bold: true
                    color: "ansi:brightwhite"
                }

                Text {
                    text: aiProvider.kindName + ":" + aiProvider.model
                    color: "ansi:brightcyan"
                    clip: true
                }

                Item {
                    Layout.fillWidth: true
                }

                AiStatusBadge {
                    session: aiSession
                    artifact: artifactView
                    generator: artifactGen
                }

                Text {
                    text: " "
                }
            }
        }

        // Main two-pane workspace
        RowLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: 0

            // Left pane: Copilot transcript + prompt
            Panel {
                id: chatPanel
                Layout.preferredWidth: Math.max(24, Math.floor(root.width * 0.42))
                Layout.fillHeight: true
                border.style: Border.Rounded
                border.color: promptInput.activeFocus ? "ansi:brightcyan" : "ansi:cyan"

                title: Text {
                    text: " Copilot "
                    bold: true
                    color: "ansi:brightcyan"
                }

                titleTrailing: Text {
                    text: " " + aiSession.messages.count + " msg "
                    dim: true
                }

                ColumnLayout {
                    anchors.fill: parent
                    spacing: 0

                    Item {
                        id: transcriptViewport
                        objectName: "transcriptView"
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        clip: true

                        Column {
                            id: transcriptColumn
                            width: transcriptViewport.width
                            y: Math.min(0, transcriptViewport.height - implicitHeight)
                            spacing: 1

                            Repeater {
                                model: aiSession.messages

                                delegate: Column {
                                    id: msgDelegate

                                    required property string roleName
                                    required property string text
                                    required property string thinking
                                    required property bool isStreaming
                                    required property var toolCalls
                                    required property string error

                                    width: transcriptColumn.width
                                    spacing: 0

                                    Text {
                                        width: msgDelegate.width
                                        text: msgDelegate.roleName === "user" ? "▸ You" : "◆ AI"
                                        bold: true
                                        color: msgDelegate.roleName === "user" ? "ansi:brightyellow" : "ansi:brightcyan"
                                        clip: true
                                    }

                                    Text {
                                        visible: msgDelegate.thinking.length > 0
                                        width: msgDelegate.width
                                        text: "  thought: " + msgDelegate.thinking
                                        dim: true
                                        wrapMode: Text.WordWrap
                                    }

                                    Repeater {
                                        model: msgDelegate.toolCalls
                                        delegate: Text {
                                            required property var modelData
                                            width: msgDelegate.width
                                            text: "  ⚙ " + modelData.toolName + (modelData.running ? " …" : (modelData.isError ? " ✕ (healing)" : " ✓"))
                                            color: modelData.isError ? "ansi:yellow" : "ansi:green"
                                            clip: true
                                        }
                                    }

                                    Text {
                                        visible: msgDelegate.text.length > 0 || msgDelegate.isStreaming
                                        width: msgDelegate.width
                                        text: msgDelegate.text.length > 0 ? msgDelegate.text : "…"
                                        wrapMode: Text.WordWrap
                                    }

                                    Text {
                                        visible: msgDelegate.error.length > 0
                                        width: msgDelegate.width
                                        text: "  Error: " + msgDelegate.error
                                        color: "ansi:red"
                                        wrapMode: Text.WordWrap
                                    }
                                }
                            }
                        }
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        Layout.preferredHeight: 1
                        spacing: 1

                        Button {
                            objectName: "presetHealthBtn"
                            Layout.preferredHeight: 1
                            Layout.minimumWidth: 10
                            leftPadding: 1
                            rightPadding: 1
                            topPadding: 0
                            bottomPadding: 0
                            color: "ansi:brightblack"
                            textColor: "ansi:brightwhite"
                            text: "1:Health"
                            enabled: !aiSession.busy
                            onClicked: root.sendPresetHealth()
                        }

                        Button {
                            objectName: "presetAlertBtn"
                            Layout.preferredHeight: 1
                            Layout.minimumWidth: 9
                            leftPadding: 1
                            rightPadding: 1
                            topPadding: 0
                            bottomPadding: 0
                            color: "ansi:brightblack"
                            textColor: "ansi:brightwhite"
                            text: "2:Alert"
                            enabled: !aiSession.busy
                            onClicked: root.sendPresetAlerts()
                        }

                        Item {
                            Layout.fillWidth: true
                        }
                    }

                    Rectangle {
                        Layout.fillWidth: true
                        Layout.preferredHeight: 3
                        border.style: Border.Single
                        border.color: promptInput.activeFocus ? "ansi:brightcyan" : "ansi:brightblack"

                        RowLayout {
                            anchors.fill: parent
                            spacing: 1

                            TextInput {
                                id: promptInput
                                objectName: "promptInput"
                                Layout.fillWidth: true
                                Layout.minimumWidth: 8
                                Layout.preferredHeight: 1
                                cursorBlinking: false
                                placeholderText: "/ prompt…"
                                onAccepted: root.submitPrompt(text)
                            }

                            Button {
                                objectName: "sendButton"
                                Layout.preferredHeight: 1
                                Layout.minimumWidth: 6
                                leftPadding: 1
                                rightPadding: 1
                                topPadding: 0
                                bottomPadding: 0
                                color: "ansi:blue"
                                textColor: "ansi:brightwhite"
                                text: "Send"
                                enabled: !aiSession.busy
                                onClicked: root.submitPrompt(promptInput.text)
                            }
                        }
                    }
                }
            }

            // Right pane: Live Artifact / QML Source / Diagnostics
            Panel {
                id: artifactPanel
                Layout.fillWidth: true
                Layout.fillHeight: true
                border.style: Border.Rounded
                border.color: artifactView.status === ArtifactView.Error ? "ansi:red" : (artifactView.status === ArtifactView.Ready ? "ansi:green" : "ansi:brightblack")

                title: Text {
                    text: root.rightTab === 0 ? (" " + (artifactView.title.length > 0 ? artifactView.title : "Live Artifact") + " ") : (root.rightTab === 1 ? " Generated QML " : " Diagnostics ")
                    bold: true
                    color: root.rightTab === 0 ? "ansi:brightgreen" : "ansi:yellow"
                }

                titleTrailing: Text {
                    text: " [S] View "
                    dim: true
                }

                Item {
                    anchors.fill: parent

                    // Tab 0: Live compiled QmlTui ArtifactView
                    ArtifactView {
                        id: artifactView
                        objectName: "artifactView"
                        anchors.fill: parent
                        visible: root.rightTab === 0 && status !== ArtifactView.Null
                        contextData: ({
                                metrics: sampleMetrics,
                                servicesModel: sampleMetrics.servicesModel
                            })
                        onActionRequested: (name, payload) => {
                            if (name === "spike") {
                                sampleMetrics.simulateSpike();
                            } else if (name === "ack") {
                                sampleMetrics.ackAlerts();
                            } else if (name === "reset") {
                                sampleMetrics.resetMetrics();
                            } else if (name === "set_threshold" && payload && payload.thresholdMs !== undefined) {
                                sampleMetrics.alertThresholdMs = Number(payload.thresholdMs);
                                sampleMetrics.recordAction("Threshold -> " + sampleMetrics.alertThresholdMs + "ms");
                            }
                        }
                    }

                    // Empty state before first artifact is generated
                    ColumnLayout {
                        anchors.fill: parent
                        visible: root.rightTab === 0 && artifactView.status === ArtifactView.Null
                        spacing: 1

                        Item {
                            Layout.fillHeight: true
                        }

                        Text {
                            Layout.fillWidth: true
                            horizontalAlignment: Qt.AlignHCenter
                            bold: true
                            color: "ansi:brightcyan"
                            text: "No live artifact mounted yet"
                            wrapMode: Text.WordWrap
                        }

                        Text {
                            Layout.fillWidth: true
                            horizontalAlignment: Qt.AlignHCenter
                            dim: true
                            text: "Press [1] for self-healing Health Monitor"
                            wrapMode: Text.WordWrap
                        }

                        Text {
                            Layout.fillWidth: true
                            horizontalAlignment: Qt.AlignHCenter
                            dim: true
                            text: "Press [2] for tool-approved Alert Controls"
                            wrapMode: Text.WordWrap
                        }

                        Item {
                            Layout.fillHeight: true
                        }
                    }

                    // Tab 1: Generated QML source preview
                    TextArea {
                        anchors.fill: parent
                        visible: root.rightTab === 1
                        readOnly: true
                        cursorBlinking: false
                        cursorVisible: false
                        text: artifactGen.lastGeneratedSource.length > 0 ? artifactGen.lastGeneratedSource : "// No QML generated yet."
                    }

                    // Tab 2: Compiler & runtime diagnostics
                    ColumnLayout {
                        anchors.fill: parent
                        visible: root.rightTab === 2
                        spacing: 1

                        Text {
                            Layout.fillWidth: true
                            bold: true
                            text: "Compile time: " + artifactView.compileTimeMs + "ms · Self-heals: " + artifactGen.healAttempts
                            clip: true
                        }

                        Text {
                            Layout.fillWidth: true
                            Layout.fillHeight: true
                            text: artifactView.diagnosticsText().length > 0 ? artifactView.diagnosticsText() : "0 errors, 0 runtime warnings."
                            color: artifactView.errorString.length > 0 ? "ansi:red" : "ansi:green"
                            wrapMode: Text.WordWrap
                        }
                    }
                }
            }
        }

        // Interactive tool approval banner (visible only while ExecutionGate pauses a mutating call)
        AiApprovalBanner {
            id: approvalBanner
            objectName: "approvalBanner"
            Layout.fillWidth: true
            Layout.preferredHeight: visible ? 4 : 0
            request: aiSession.pendingApproval
        }

        // Bottom key hints bar
        RowLayout {
            Layout.fillWidth: true
            Layout.preferredHeight: 1
            spacing: 2

            Text {
                text: " [1] Health Monitor  [2] Alert SLA  [S] Source/Diag  [/] Prompt  [Ctrl+Q] Quit"
                dim: true
                clip: true
                Layout.fillWidth: true
            }
        }
    }
}
