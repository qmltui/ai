pragma ComponentBehavior: Bound

import QtQml
import QmlTui
import QmlTui.Controls
import QmlTui.AI
import AiInlineExample

Terminal {
    id: root

    property bool altScreenActive: false
    property int altTab: 0 // 0: Live Artifact, 1: Generated QML, 2: Diagnostics

    property bool hasInteractiveArtifact: false
    property string interactiveArtifactTitle: ""
    property string interactiveArtifactSource: ""
    property int interactiveArtifactCompileMs: 0
    property int interactiveArtifactHeals: 0
    property int snapshotCount: 0

    // Active-turn tracking for the live inline streaming card & scrollback commit
    property var liveTools: []
    property bool hasPendingArtifact: false
    property string pendingArtifactTitle: ""
    property string pendingArtifactSource: ""
    property bool pendingArtifactInteractive: false
    property int pendingArtifactCompileMs: 0
    property int pendingArtifactHeals: 0

    readonly property bool isBusy: AppConfig.useAcp ? acpAgent.busy : aiSession.busy
    readonly property string activeThinking: AppConfig.useAcp ? acpAgent.streamingThinking : aiSession.streamingThinking
    readonly property string activeStreamingText: AppConfig.useAcp ? acpAgent.streamingText : aiSession.streamingText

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

    readonly property string brokenSnapshotQml: "import QtQuick 2.15\n" + "Rectangle { color: 'blue'; Text { text: 'Broken QtQuick draft' } }\n"

    // Static, finite-height visual QmlTui widget (no interactive controls -> auto-detected as snapshot -> Scrollback)
    readonly property string staticHealthReportQml: "pragma ComponentBehavior: Bound\n" + "import QmlTui\n" + "import QmlTui.Controls\n" + "ColumnLayout {\n" + "    spacing: 1\n" + "    RowLayout {\n" + "        Layout.fillWidth: true\n" + "        Layout.preferredHeight: 1\n" + "        spacing: 2\n" + "        Text { text: 'Healthy: ' + metrics.healthyCount; bold: true; color: 'ansi:brightgreen' }\n" + "        Text { text: 'Warn: ' + metrics.degradedCount; bold: true; color: metrics.degradedCount > 0 ? 'ansi:yellow' : 'ansi:green' }\n" + "        Text { text: 'Avg: ' + metrics.avgLatencyMs + 'ms'; color: 'ansi:cyan' }\n" + "        Text { text: 'SLA: ' + metrics.alertThresholdMs + 'ms'; dim: true }\n" + "        Item { Layout.fillWidth: true }\n" + "    }\n" + "    RowLayout {\n" + "        Layout.fillWidth: true\n" + "        Layout.preferredHeight: 1\n" + "        spacing: 1\n" + "        Text { text: 'Trend:'; dim: true }\n" + "        Sparkline {\n" + "            Layout.preferredWidth: Math.max(10, metrics.latencyHistory.length)\n" + "            Layout.preferredHeight: 1\n" + "            values: metrics.latencyHistory\n" + "            from: 0\n" + "            to: 120\n" + "            color: 'ansi:cyan'\n" + "        }\n" + "        Item { Layout.fillWidth: true }\n" + "    }\n" + "    RowLayout {\n" + "        Layout.fillWidth: true\n" + "        Layout.preferredHeight: 1\n" + "        spacing: 1\n" + "        Text { text: 'Load: '; dim: true }\n" + "        ProgressBar {\n" + "            Layout.fillWidth: true\n" + "            Layout.preferredHeight: 1\n" + "            from: 0\n" + "            to: 150\n" + "            value: metrics.avgLatencyMs\n" + "            showPercentage: true\n" + "            color: metrics.degradedCount > 0 ? 'ansi:yellow' : 'ansi:green'\n" + "        }\n" + "    }\n" + "    Column {\n" + "        id: svcTable\n" + "        Layout.fillWidth: true\n" + "        Layout.preferredHeight: servicesModel.count\n" + "        spacing: 0\n" + "        Repeater {\n" + "            model: servicesModel\n" + "            delegate: RowLayout {\n" + "                required property string serviceName\n" + "                required property string status\n" + "                required property int latencyMs\n" + "                required property int cpuPct\n" + "                width: svcTable.width\n" + "                height: 1\n" + "                spacing: 2\n" + "                Text { Layout.fillWidth: true; text: serviceName; clip: true }\n" + "                Text { text: latencyMs + 'ms'; color: latencyMs > metrics.alertThresholdMs ? 'ansi:yellow' : 'default' }\n" + "                Text { text: cpuPct + '% cpu'; dim: true }\n" + "                Text { text: status; bold: true; color: status === 'OK' ? 'ansi:green' : 'ansi:red' }\n" + "            }\n" + "        }\n" + "    }\n" + "}\n"

    // Interactive full-screen QmlTui app (Slider + ListView + Buttons -> auto-detected as interactive -> [O] AltScreen)
    readonly property string interactiveAlertControlQml: "pragma ComponentBehavior: Bound\n" + "import QmlTui\n" + "import QmlTui.Controls\n" + "ColumnLayout {\n" + "    anchors.fill: parent\n" + "    spacing: 1\n" + "    Text { Layout.fillWidth: true; Layout.preferredHeight: 1; text: 'Alert SLA Control (Threshold: ' + metrics.alertThresholdMs + 'ms)'; bold: true; color: 'ansi:brightcyan'; clip: true }\n" + "    Slider {\n" + "        objectName: 'artifactThresholdSlider'\n" + "        Layout.fillWidth: true\n" + "        Layout.preferredHeight: 1\n" + "        from: 20\n" + "        to: 160\n" + "        stepSize: 10\n" + "        value: metrics.alertThresholdMs\n" + "        onValueChanged: artifactHost.emitAction('set_threshold', ({ thresholdMs: Math.round(value) }))\n" + "    }\n" + "    RowLayout {\n" + "        Layout.fillWidth: true\n" + "        Layout.preferredHeight: 1\n" + "        spacing: 1\n" + "        Text { text: 'Load:'; dim: true }\n" + "        ProgressBar {\n" + "            Layout.fillWidth: true\n" + "            Layout.preferredHeight: 1\n" + "            from: 0\n" + "            to: 150\n" + "            value: metrics.avgLatencyMs\n" + "            showPercentage: true\n" + "            color: metrics.degradedCount > 0 ? 'ansi:yellow' : 'ansi:green'\n" + "        }\n" + "    }\n" + "    Rectangle {\n" + "        Layout.fillWidth: true\n" + "        Layout.fillHeight: true\n" + "        border.style: Border.Single\n" + "        border.color: 'ansi:brightblack'\n" + "        ListView {\n" + "            anchors.fill: parent\n" + "            model: servicesModel\n" + "            delegate: RowLayout {\n" + "                required property string serviceName\n" + "                required property string status\n" + "                required property int latencyMs\n" + "                required property int cpuPct\n" + "                width: ListView.view ? ListView.view.width : 40\n" + "                height: 1\n" + "                spacing: 2\n" + "                Text { Layout.fillWidth: true; text: serviceName; clip: true }\n" + "                Text { text: latencyMs + 'ms'; color: latencyMs > metrics.alertThresholdMs ? 'ansi:yellow' : 'default' }\n" + "                Text { text: cpuPct + '%'; dim: true }\n" + "                Text { text: status === 'OK' ? '[OK]' : '[ALERT]'; bold: true; color: status === 'OK' ? 'ansi:green' : 'ansi:red' }\n" + "            }\n" + "        }\n" + "    }\n" + "    RowLayout {\n" + "        Layout.fillWidth: true\n" + "        Layout.preferredHeight: 1\n" + "        spacing: 1\n" + "        Button { objectName: 'artifactSpikeBtn'; Layout.preferredHeight: 1; topPadding: 0; bottomPadding: 0; color: 'ansi:yellow'; textColor: 'ansi:black'; text: 'Spike'; onClicked: artifactHost.emitAction('spike', ({})) }\n" + "        Button { objectName: 'artifactAckBtn'; Layout.preferredHeight: 1; topPadding: 0; bottomPadding: 0; color: 'ansi:green'; textColor: 'ansi:black'; text: 'Ack Alerts'; onClicked: artifactHost.emitAction('ack', ({})) }\n" + "        Button { objectName: 'artifactResetBtn'; Layout.preferredHeight: 1; topPadding: 0; bottomPadding: 0; color: 'ansi:brightblack'; textColor: 'ansi:brightwhite'; text: 'Reset'; onClicked: artifactHost.emitAction('reset', ({})) }\n" + "        Text { Layout.fillWidth: true; text: metrics.lastAction; dim: true; clip: true }\n" + "    }\n" + "}\n"

    function formatToolSummary(tools: var): string {
        if (!tools || tools.length === 0)
            return "";
        let lines = [];
        for (let i = 0; i < tools.length; ++i) {
            const t = tools[i];
            const suffix = t.running ? " …" : (t.isError ? " ✕ (healing)" : " ✓");
            lines.push("  ⚙ " + t.name + suffix);
        }
        return lines.join("\n");
    }

    function commitPendingArtifact(): void {
        if (!root.hasPendingArtifact)
            return;
        const title = root.pendingArtifactTitle.length > 0 ? root.pendingArtifactTitle : "Generated Artifact";
        const src = root.pendingArtifactSource;
        const interactive = root.pendingArtifactInteractive;
        const compileMs = root.pendingArtifactCompileMs;
        const heals = root.pendingArtifactHeals;
        root.hasPendingArtifact = false;

        if (!interactive) {
            // Static / visual QML -> render directly into native terminal Scrollback!
            root.snapshotCount += 1;
            artifactScrollback.append({
                artifactTitle: title,
                qmlSource: src,
                compileMs: compileMs,
                healCount: heals
            });
        } else {
            // Interactive QML -> compile into the AltScreen host & stay inline until user presses [O].
            liveArtifactView.title = title;
            if (liveArtifactView.compileSource(src)) {
                root.hasInteractiveArtifact = true;
                root.interactiveArtifactTitle = title;
                root.interactiveArtifactSource = src;
                root.interactiveArtifactCompileMs = liveArtifactView.compileTimeMs;
                root.interactiveArtifactHeals = heals;
                chatHistory.append({
                    kind: "notice",
                    header: "⚡ Interactive artifact ready: " + title,
                    thinking: "",
                    tools: "",
                    body: "Press [O] (or type /open) to launch in AltScreen full-screen mode."
                });
            }
        }
    }

    function enterAltScreen(): void {
        if (!root.hasInteractiveArtifact || root.altScreenActive)
            return;
        root.altTab = 0;
        root.altScreenActive = true;
        liveArtifactView.focus = true;
    }

    function leaveAltScreen(): void {
        if (!root.altScreenActive)
            return;
        const title = root.interactiveArtifactTitle;
        root.altScreenActive = false;
        root.altTab = 0;
        root.focus = true;
        chatHistory.append({
            kind: "return",
            header: "↩ Returned to inline chat",
            thinking: "",
            tools: "",
            body: title + " · SLA " + sampleMetrics.alertThresholdMs + "ms · " + sampleMetrics.lastAction + " (press [O] to reopen)"
        });
    }

    function stageArtifact(title: string, source: string, interactive: bool, compileMs: int, heals: int): void {
        root.pendingArtifactTitle = title;
        root.pendingArtifactSource = source;
        root.pendingArtifactInteractive = interactive;
        root.pendingArtifactCompileMs = compileMs;
        root.pendingArtifactHeals = heals;
        root.hasPendingArtifact = true;
        if (!root.isBusy)
            root.commitPendingArtifact();
    }

    function formatPlanSummary(entries: var): string {
        if (!entries || entries.length === 0)
            return "";
        let lines = [];
        for (let i = 0; i < entries.length; ++i) {
            const e = entries[i];
            const icon = e.status === "completed" ? "✓" : (e.status === "in_progress" ? "◐" : "○");
            lines.push("  " + icon + " " + e.content);
        }
        return lines.join("\n");
    }

    function connectAcp(): void {
        if (!AppConfig.useAcp)
            return;
        if (!mcpServer.running)
            mcpServer.start();
        acpAgent.connectToAgent().then(() => acpAgent.startSession()).then(res => {
            const name = acpAgent.agentName.length > 0 ? (acpAgent.agentName + (acpAgent.agentVersion.length > 0 ? (" " + acpAgent.agentVersion) : "")) : AppConfig.acpCommand;
            const mcpInfo = acpAgent.supportsHttpMcp && mcpServer.running ? (" · MCP bridge: " + mcpServer.endpointUrl) : " · Fenced QML extraction enabled";
            const modeInfo = res && res.currentMode ? (" · mode: " + res.currentMode) : "";
            chatHistory.append({
                kind: "banner",
                header: "◆ QmlTui.AI · ACP Connected (" + name + ")",
                thinking: "",
                tools: "",
                body: "Session: " + acpAgent.sessionId + modeInfo + mcpInfo + " · Static QML -> Scrollback · Interactive QML -> [O] AltScreen"
            });
        }).catch(err => {
            chatHistory.append({
                kind: "error",
                header: "✕ ACP Connection Failed",
                thinking: "",
                tools: "",
                body: String(err) + " (type /reconnect to retry)"
            });
        });
    }

    function submitPrompt(text: string): void {
        const trimmed = text.trim();
        if (trimmed.length === 0)
            return;
        promptInput.text = "";

        if (trimmed === "/open" || trimmed === "/alt") {
            if (root.hasInteractiveArtifact) {
                root.focus = true;
                root.enterAltScreen();
            } else {
                chatHistory.append({
                    kind: "notice",
                    header: "No interactive artifact yet",
                    thinking: "",
                    tools: "",
                    body: "Press [2] or ask the AI to build an interactive control widget first."
                });
            }
            return;
        }
        if (trimmed === "/reconnect" && AppConfig.useAcp) {
            root.connectAcp();
            return;
        }
        if (trimmed.indexOf("/mode ") === 0 && AppConfig.useAcp) {
            const modeId = trimmed.substring(6).trim();
            if (modeId.length > 0) {
                acpAgent.setMode(modeId).then(() => {
                    chatHistory.append({
                        kind: "notice",
                        header: "ACP mode switched",
                        thinking: "",
                        tools: "",
                        body: "Active mode: " + modeId
                    });
                }).catch(err => {
                    chatHistory.append({
                        kind: "error",
                        header: "✕ Failed to switch ACP mode",
                        thinking: "",
                        tools: "",
                        body: String(err)
                    });
                });
            }
            return;
        }
        if (trimmed === "/quit" || trimmed === "/exit") {
            Qt.quit();
            return;
        }
        if (trimmed === "/1") {
            root.sendPresetSnapshot();
            return;
        }
        if (trimmed === "/2") {
            root.sendPresetInteractive();
            return;
        }
        if (root.isBusy)
            return;

        if (AppConfig.useAcp) {
            if (!acpAgent.connected || acpAgent.sessionId.length === 0) {
                chatHistory.append({
                    kind: "error",
                    header: "✕ ACP agent not ready",
                    thinking: "",
                    tools: "",
                    body: "Wait for connection or type /reconnect."
                });
                return;
            }
            root.liveTools = [];
            root.hasPendingArtifact = false;
            chatHistory.append({
                kind: "user",
                header: "▸ You",
                thinking: "",
                tools: "",
                body: trimmed
            });
            acpAgent.prompt(trimmed).catch(err => {
                chatHistory.append({
                    kind: "error",
                    header: "✕ ACP Error",
                    thinking: "",
                    tools: root.formatToolSummary(root.liveTools),
                    body: String(err)
                });
                root.liveTools = [];
                root.hasPendingArtifact = false;
            });
            return;
        }

        root.liveTools = [];
        root.hasPendingArtifact = false;
        chatHistory.append({
            kind: "user",
            header: "▸ You",
            thinking: "",
            tools: "",
            body: trimmed
        });
        aiSession.send(trimmed);
    }

    function sendPresetSnapshot(): void {
        root.submitPrompt("Show a service health report snapshot");
    }

    function sendPresetInteractive(): void {
        root.submitPrompt("Build an interactive alert SLA controller and set threshold to 60ms");
    }

    mode: root.altScreenActive ? Terminal.AltScreen : Terminal.Inline
    mouseReporting: root.altScreenActive
    title: root.altScreenActive && root.interactiveArtifactTitle.length > 0 ? ("QmlTui.AI · " + root.interactiveArtifactTitle) : "QmlTui.AI · Inline Copilot"
    focus: true

    Component.onCompleted: {
        if (AppConfig.useAcp) {
            chatHistory.append({
                kind: "banner",
                header: "◆ QmlTui.AI · Hybrid Inline + Scrollback + AltScreen (ACP)",
                thinking: "",
                tools: "",
                body: "Launching ACP agent: " + AppConfig.acpCommand + (AppConfig.acpArgs.length > 0 ? (" " + AppConfig.acpArgs.join(" ")) : "")
            });
            root.connectAcp();
        } else {
            chatHistory.append({
                kind: "banner",
                header: "◆ QmlTui.AI · Hybrid Inline + Scrollback + AltScreen",
                thinking: "",
                tools: "",
                body: "Provider: " + aiProvider.kindName + ":" + aiProvider.model + " · Static QML commits to native Scrollback · Interactive QML opens in AltScreen with [O]"
            });
        }
    }

    Keys.onPressed: event => {
        if ((event.modifiers & Qt.ControlModifier) && event.key === Qt.Key_Q) {
            Qt.quit();
            event.accepted = true;
            return;
        }

        // AltScreen mode key handling
        if (root.altScreenActive) {
            if (event.key === Qt.Key_Escape) {
                if (root.altTab !== 0)
                    root.altTab = 0;
                else
                    root.leaveAltScreen();
                event.accepted = true;
                return;
            }
            if (event.key === Qt.Key_S) {
                root.altTab = (root.altTab + 1) % 3;
                event.accepted = true;
                return;
            }
            return;
        }

        // Inline mode key handling
        if (event.key === Qt.Key_Escape) {
            if (acpAgent.pendingPermission && !acpAgent.pendingPermission.resolved) {
                acpAgent.pendingPermission.cancel();
            } else if (aiSession.pendingApproval && !aiSession.pendingApproval.resolved) {
                aiSession.pendingApproval.deny("Cancelled with Escape");
            } else if (promptInput.activeFocus) {
                if (promptInput.text.length > 0)
                    promptInput.text = "";
                else
                    root.focus = true;
            } else if (root.isBusy) {
                if (AppConfig.useAcp)
                    acpAgent.cancel();
                else
                    aiSession.cancel();
            } else {
                Qt.quit();
            }
            event.accepted = true;
            return;
        }
        if (promptInput.activeFocus)
            return;
        if (acpPermissionBanner.visible && acpPermissionBanner.handleShortcutKey(event.key)) {
            event.accepted = true;
            return;
        }
        if (approvalBanner.visible && approvalBanner.handleShortcutKey(event.key)) {
            event.accepted = true;
            return;
        }
        if (event.key === Qt.Key_1) {
            root.sendPresetSnapshot();
            event.accepted = true;
        } else if (event.key === Qt.Key_2) {
            root.sendPresetInteractive();
            event.accepted = true;
        } else if (event.key === Qt.Key_O && root.hasInteractiveArtifact) {
            root.enterAltScreen();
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
        model: AppConfig.modelName.length > 0 ? AppConfig.modelName : "mock-inline-v1"
        mockChunkDelayMs: 12
        mockScript: [
            {
                match: "snapshot",
                reusable: true,
                thinking: "Drafting a static visual health card for native terminal scrollback...",
                toolCalls: [
                    {
                        name: "render_artifact",
                        arguments: {
                            title: "Service Health Snapshot",
                            interactive: false,
                            qml: root.brokenSnapshotQml
                        }
                    }
                ],
                promptTokens: 96,
                completionTokens: 24
            },
            {
                onToolError: true,
                reusable: true,
                thinking: "Caught QtQuick diagnostic — repairing with finite-height QmlTui snapshot layout.",
                toolCalls: [
                    {
                        name: "render_artifact",
                        arguments: {
                            title: "Service Health Snapshot",
                            interactive: false,
                            qml: root.staticHealthReportQml
                        }
                    }
                ],
                promptTokens: 148,
                completionTokens: 86
            },
            {
                match: "alert",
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
                promptTokens: 132,
                completionTokens: 30
            },
            {
                onToolSuccess: true,
                match: "Threshold updated",
                reusable: true,
                thinking: "Threshold applied — compiling interactive SLA control for AltScreen.",
                toolCalls: [
                    {
                        name: "render_artifact",
                        arguments: {
                            title: "Alert SLA Control",
                            interactive: true,
                            qml: root.interactiveAlertControlQml
                        }
                    }
                ],
                promptTokens: 174,
                completionTokens: 90
            },
            {
                onToolSuccess: true,
                match: "(interactive)",
                reusable: true,
                chunks: ["Interactive Alert SLA Control compiled with slider and action buttons. ", "Press [O] whenever you want to launch it in AltScreen."],
                promptTokens: 184,
                completionTokens: 22
            },
            {
                onToolSuccess: true,
                reusable: true,
                chunks: ["Compiled a static QmlTui health report and committed it directly into terminal scrollback."],
                promptTokens: 162,
                completionTokens: 18
            }
        ]
    }

    AiSession {
        id: aiSession
        provider: aiProvider
        systemPrompt: "You are a concise QmlTui terminal UI engineer inside an inline chat shell."

        onToolCallStarted: (toolId, toolName, arguments) => {
            let next = root.liveTools.slice();
            next.push({
                id: toolId,
                name: toolName,
                running: true,
                isError: false
            });
            root.liveTools = next;
        }

        onToolCallFinished: (toolId, toolName, result) => {
            let next = root.liveTools.slice();
            const failed = result.indexOf("Error") === 0;
            for (let i = 0; i < next.length; ++i) {
                if (next[i].id === toolId) {
                    next[i] = {
                        id: toolId,
                        name: toolName,
                        running: false,
                        isError: failed
                    };
                    break;
                }
            }
            root.liveTools = next;
        }

        onTurnCompleted: fullText => {
            chatHistory.append({
                kind: "assistant",
                header: "◆ AI",
                thinking: aiSession.streamingThinking,
                tools: root.formatToolSummary(root.liveTools),
                body: fullText
            });
            root.liveTools = [];
            root.commitPendingArtifact();
        }

        onErrorOccurred: err => {
            chatHistory.append({
                kind: "error",
                header: "✕ Error",
                thinking: "",
                tools: root.formatToolSummary(root.liveTools),
                body: err
            });
            root.liveTools = [];
            root.hasPendingArtifact = false;
        }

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

    // Off-screen staging target for ArtifactGenerator compilation & self-healing.
    ArtifactView {
        id: compileTarget
        visible: false
        width: Math.max(40, root.width - 2)
        height: 16
        contextData: ({
                metrics: sampleMetrics,
                servicesModel: sampleMetrics.servicesModel
            })
    }

    ArtifactGenerator {
        id: artifactGen
        session: aiSession
        target: compileTarget
        maxRetries: 3
        extraInstructions: "For static visual reports/charts/summaries set interactive: false and use finite-height ColumnLayout/Column (no anchors.fill: parent, no Layout.fillHeight: true) so they commit cleanly to native Scrollback. For interactive controls (Button, Slider, TextInput, ListView, artifactHost.emitAction) set interactive: true and use anchors.fill: parent for AltScreen."
        contextSchema: ({
                metrics: "SampleMetrics { alertThresholdMs, healthyCount, degradedCount, avgLatencyMs, latencyHistory, lastAction }",
                servicesModel: "ListModel with roles: serviceName, status, latencyMs, cpuPct, rps"
            })

        onArtifactReady: (title, source) => {
            root.stageArtifact(title, source, artifactGen.lastArtifactInteractive, compileTarget.compileTimeMs, artifactGen.healAttempts);
        }
    }

    // Embedded local HTTP MCP server forwarded into ACP sessions so external ACP
    // agents can call render_tui_artifact, lookup_qmltui_api, and host tools directly.
    McpServer {
        id: mcpServer
        name: "qmltui-artifacts"
        transport: McpServer.Http
        host: "127.0.0.1"
        port: 0
        autoStart: false
        artifactTarget: compileTarget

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

        onArtifactRendered: (title, source, interactive, compileMs) => {
            root.stageArtifact(title, source, interactive, compileMs, 0);
        }
    }

    // External ACP coding agent host (active when launched with --acp <command>)
    AcpAgent {
        id: acpAgent
        command: AppConfig.acpCommand
        args: AppConfig.acpArgs
        cwd: AppConfig.cwd
        allowFileSystem: AppConfig.allowFs
        allowTerminal: AppConfig.allowTerminal
        mcpServers: [mcpServer]

        onToolCallStarted: (toolCallId, title, kind) => {
            let next = root.liveTools.slice();
            next.push({
                id: toolCallId,
                name: title.length > 0 ? title : kind,
                running: true,
                isError: false
            });
            root.liveTools = next;
        }

        onToolCallUpdated: (toolCallId, title, status) => {
            let next = root.liveTools.slice();
            const running = status === "pending" || status === "in_progress";
            const failed = status === "failed";
            let found = false;
            for (let i = 0; i < next.length; ++i) {
                if (next[i].id === toolCallId) {
                    next[i] = {
                        id: toolCallId,
                        name: title.length > 0 ? title : next[i].name,
                        running: running,
                        isError: failed
                    };
                    found = true;
                    break;
                }
            }
            if (!found) {
                next.push({
                    id: toolCallId,
                    name: title,
                    running: running,
                    isError: failed
                });
            }
            root.liveTools = next;
        }

        onTurnCompleted: fullText => {
            const headerName = acpAgent.agentName.length > 0 ? ("◆ " + acpAgent.agentName) : "◆ ACP";
            chatHistory.append({
                kind: "assistant",
                header: headerName,
                thinking: acpAgent.streamingThinking,
                tools: root.formatToolSummary(root.liveTools),
                body: fullText
            });
            root.liveTools = [];

            // Fallback: if the ACP agent did not invoke render_tui_artifact via MCP
            // but returned a fenced ```qml block, compile and route it automatically!
            if (!root.hasPendingArtifact) {
                const fenced = compileTarget.extractFencedQml(fullText);
                if (fenced.length > 0 && compileTarget.compileSource(fenced)) {
                    const fallbackTitle = compileTarget.interactive ? "ACP Interactive Artifact" : "ACP QML Snapshot";
                    root.stageArtifact(fallbackTitle, fenced, compileTarget.interactive, compileTarget.compileTimeMs, 0);
                }
            }
            root.commitPendingArtifact();
        }
    }

    // Scrollback #1: chat turns, tool logs, and interactive-artifact launch notices
    Scrollback {
        id: chatHistory
        spacing: 1
        reuseItems: false

        delegate: Column {
            id: entryRoot

            required property string kind
            required property string header
            required property string thinking
            required property string tools
            required property string body

            spacing: 0

            Text {
                width: entryRoot.width
                text: entryRoot.header
                bold: true
                color: entryRoot.kind === "user" ? "ansi:brightyellow" : (entryRoot.kind === "error" ? "ansi:red" : (entryRoot.kind === "notice" ? "ansi:brightgreen" : (entryRoot.kind === "return" ? "ansi:magenta" : "ansi:brightcyan")))
                wrapMode: Text.WordWrap
            }

            Text {
                visible: entryRoot.thinking.length > 0
                width: entryRoot.width
                text: "  thought: " + entryRoot.thinking
                dim: true
                wrapMode: Text.WordWrap
            }

            Text {
                visible: entryRoot.tools.length > 0
                width: entryRoot.width
                text: entryRoot.tools
                color: "ansi:green"
                wrapMode: Text.WordWrap
            }

            Text {
                visible: entryRoot.body.length > 0
                width: entryRoot.width
                text: entryRoot.kind === "banner" ? entryRoot.body : ("  " + entryRoot.body)
                dim: entryRoot.kind === "banner" || entryRoot.kind === "return"
                color: entryRoot.kind === "error" ? "ansi:red" : "default"
                wrapMode: Text.WordWrap
            }
        }
    }

    // Scrollback #2: compiled static QML widgets rendered directly into terminal scrollback!
    Scrollback {
        id: artifactScrollback
        spacing: 1
        reuseItems: false

        delegate: Panel {
            id: snapCard

            required property string artifactTitle
            required property string qmlSource
            required property int compileMs
            required property int healCount

            height: Math.max(3, snapView.implicitHeight + 2)
            border.style: Border.Rounded
            border.color: "ansi:green"

            title: Text {
                text: "◆ " + snapCard.artifactTitle
                bold: true
                color: "ansi:brightgreen"
            }

            titleTrailing: Text {
                text: "scrollback · " + snapCard.compileMs + "ms" + (snapCard.healCount > 0 ? (" · healed x" + snapCard.healCount) : "")
                dim: true
            }

            ArtifactView {
                id: snapView
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.top: parent.top
                anchors.leftMargin: 1
                anchors.rightMargin: 1
                source: snapCard.qmlSource
                contextData: ({
                        metrics: sampleMetrics,
                        servicesModel: sampleMetrics.servicesModel
                    })
            }
        }
    }

    // =========================================================================
    // VIEW 1: Terminal.Inline bottom live region (content-sized, finite height)
    // =========================================================================
    Column {
        id: inlineRoot
        visible: !root.altScreenActive
        width: root.width
        spacing: 0

        // Live streaming turn preview (appears only while busy, collapses cleanly via CSI J when done)
        Panel {
            id: streamingCard
            visible: root.isBusy
            width: inlineRoot.width
            height: Math.min(12, Math.max(3, streamCol.implicitHeight + 2))
            border.style: Border.Single
            border.color: "ansi:cyan"

            title: Text {
                text: AppConfig.useAcp ? ("◆ " + (acpAgent.agentName.length > 0 ? acpAgent.agentName : "ACP") + " (streaming)") : "◆ AI (streaming)"
                bold: true
                color: "ansi:brightcyan"
            }

            Column {
                id: streamCol
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.top: parent.top
                spacing: 0

                Text {
                    visible: root.activeThinking.length > 0
                    width: streamCol.width
                    text: "thought: " + root.activeThinking
                    dim: true
                    wrapMode: Text.WordWrap
                }

                Text {
                    visible: AppConfig.useAcp && acpAgent.plan.length > 0
                    width: streamCol.width
                    text: root.formatPlanSummary(acpAgent.plan)
                    color: "ansi:cyan"
                    wrapMode: Text.WordWrap
                }

                Text {
                    visible: root.liveTools.length > 0
                    width: streamCol.width
                    text: root.formatToolSummary(root.liveTools)
                    color: "ansi:green"
                    wrapMode: Text.WordWrap
                }

                Text {
                    width: streamCol.width
                    text: root.activeStreamingText.length > 0 ? root.activeStreamingText : "…"
                    wrapMode: Text.WordWrap
                }
            }
        }

        // Interactive tool approval banner (LLM AiTool ExecutionGate)
        AiApprovalBanner {
            id: approvalBanner
            objectName: "approvalBanner"
            width: inlineRoot.width
            height: visible ? 4 : 0
            request: aiSession.pendingApproval
        }

        // Interactive ACP permission banner (external ACP agent session/request_permission)
        AiAcpPermissionBanner {
            id: acpPermissionBanner
            objectName: "acpPermissionBanner"
            width: inlineRoot.width
            height: visible ? 4 : 0
            request: acpAgent.pendingPermission
        }

        // Launch bar when an interactive artifact is ready (press [O] to enter AltScreen)
        Rectangle {
            id: interactiveBar
            objectName: "interactiveReadyBar"
            visible: root.hasInteractiveArtifact
            width: inlineRoot.width
            height: 1
            color: "ansi:green"

            RowLayout {
                anchors.fill: parent
                spacing: 1

                Text {
                    text: " ⚡ Interactive: " + root.interactiveArtifactTitle
                    bold: true
                    color: "ansi:black"
                    clip: true
                }

                Item {
                    Layout.fillWidth: true
                }

                Text {
                    text: "[O] Open in AltScreen "
                    bold: true
                    color: "ansi:black"
                }
            }
        }

        // Compact inline prompt composer
        Panel {
            id: composerPanel
            width: inlineRoot.width
            height: 3
            border.style: Border.Rounded
            border.color: promptInput.activeFocus ? "ansi:brightcyan" : "ansi:cyan"

            title: Text {
                text: AppConfig.useAcp ? "Inline ACP Chat" : "Inline Chat"
                bold: true
                color: "ansi:brightcyan"
            }

            titleTrailing: Row {
                spacing: 0

                AiStatusBadge {
                    visible: !AppConfig.useAcp
                    session: aiSession
                    artifact: compileTarget
                    generator: artifactGen
                }

                Text {
                    visible: AppConfig.useAcp
                    text: acpAgent.busy ? "◐ ACP streaming…" : (acpAgent.connected ? ("● ACP " + (acpAgent.agentName.length > 0 ? acpAgent.agentName : "ready") + (acpAgent.currentMode.length > 0 ? (" [" + acpAgent.currentMode + "]") : "")) : (acpAgent.state === Ai.Connecting ? "◐ ACP connecting…" : "✕ ACP disconnected"))
                    color: acpAgent.busy ? "ansi:yellow" : (acpAgent.connected ? "ansi:green" : "ansi:red")
                    bold: true
                }
            }

            RowLayout {
                anchors.fill: parent
                spacing: 1

                Text {
                    text: "❯"
                    bold: true
                    color: "ansi:brightcyan"
                }

                TextInput {
                    id: promptInput
                    objectName: "promptInput"
                    Layout.fillWidth: true
                    Layout.minimumWidth: 8
                    Layout.preferredHeight: 1
                    cursorBlinking: false
                    placeholderText: "Press [/] to type prompt, [1] Snapshot, [2] Interactive"
                    onAccepted: root.submitPrompt(text)
                }
            }
        }

        // Key hints row (responsive so [Ctrl+Q] Quit never clips at 60 cols)
        Text {
            width: inlineRoot.width
            height: 1
            text: root.width < 76 ? (root.hasInteractiveArtifact ? " [1] Snap  [2] Inter  [O] Alt  [/] Ask  [Ctrl+Q] Quit" : " [1] Snap  [2] Inter  [/] Ask  [Ctrl+Q] Quit") : (root.hasInteractiveArtifact ? " [1] Snapshot->Scrollback  [2] Interactive  [O] Open AltScreen  [/] Prompt  [Ctrl+Q] Quit" : " [1] Snapshot->Scrollback  [2] Interactive  [/] Prompt  [Ctrl+Q] Quit")
            dim: true
            clip: true
        }
    }

    // =========================================================================
    // VIEW 2: Terminal.AltScreen full-screen interactive artifact workspace
    // =========================================================================
    ColumnLayout {
        id: altScreenRoot
        visible: root.altScreenActive
        width: root.width
        height: root.height
        spacing: 0

        // AltScreen top header bar
        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 1
            color: "ansi:blue"

            RowLayout {
                anchors.fill: parent
                spacing: 1

                Text {
                    text: " ◆ AltScreen · " + (root.interactiveArtifactTitle.length > 0 ? root.interactiveArtifactTitle : "Interactive Artifact") + " "
                    bold: true
                    color: "ansi:brightwhite"
                    clip: true
                }

                Item {
                    Layout.fillWidth: true
                }

                Text {
                    text: " [S] " + (root.altTab === 0 ? "Live" : (root.altTab === 1 ? "Source" : "Diag")) + "  [Esc] Inline Chat "
                    color: "ansi:brightcyan"
                }
            }
        }

        // Full-viewport interactive ArtifactView / QML Source / Diagnostics
        Panel {
            Layout.fillWidth: true
            Layout.fillHeight: true
            border.style: Border.Rounded
            border.color: liveArtifactView.status === ArtifactView.Error ? "ansi:red" : "ansi:green"

            title: Text {
                text: root.altTab === 0 ? (liveArtifactView.title.length > 0 ? liveArtifactView.title : "Interactive Artifact") : (root.altTab === 1 ? "Generated QML" : "Diagnostics")
                bold: true
                color: root.altTab === 0 ? "ansi:brightgreen" : "ansi:yellow"
            }

            titleTrailing: Text {
                text: root.interactiveArtifactCompileMs + "ms"
                dim: true
            }

            Item {
                anchors.fill: parent

                ArtifactView {
                    id: liveArtifactView
                    objectName: "liveArtifactView"
                    anchors.fill: parent
                    visible: root.altTab === 0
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

                TextArea {
                    anchors.fill: parent
                    visible: root.altTab === 1
                    readOnly: true
                    cursorBlinking: false
                    cursorVisible: false
                    text: root.interactiveArtifactSource.length > 0 ? root.interactiveArtifactSource : "// No interactive QML mounted."
                }

                ColumnLayout {
                    anchors.fill: parent
                    visible: root.altTab === 2
                    spacing: 1

                    Text {
                        Layout.fillWidth: true
                        bold: true
                        text: "Compile time: " + root.interactiveArtifactCompileMs + "ms · Self-heals: " + root.interactiveArtifactHeals + " · Interactive: " + liveArtifactView.interactive
                        clip: true
                    }

                    Text {
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        text: liveArtifactView.diagnosticsText().length > 0 ? liveArtifactView.diagnosticsText() : "0 errors, 0 runtime warnings."
                        color: liveArtifactView.errorString.length > 0 ? "ansi:red" : "ansi:green"
                        wrapMode: Text.WordWrap
                    }
                }
            }
        }

        // Bottom AltScreen hints bar (responsive at 60 cols)
        Text {
            Layout.fillWidth: true
            Layout.preferredHeight: 1
            text: root.width < 88 ? " [Tab] Move  [S] View  [Esc] Inline  [Ctrl+Q] Quit" : " [Tab] Navigate  [Enter/Space] Activate  [S] Source/Diag  [Esc] Back to Inline Chat  [Ctrl+Q] Quit"
            dim: true
            clip: true
        }
    }
}
