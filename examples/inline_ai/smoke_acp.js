/** @param {Runner} app */
function main(app) {
    // 1. Wait for external stdio ACP agent handshake + session/new + embedded HTTP MCP bridge.
    app.waitForScrollbackText("ACP Connected (mock-acp-agent 0.6.0)", { timeout: 5000 });
    app.expectScrollbackText("MCP bridge: http://127.0.0.1:");
    app.expectText("Inline ACP Chat");
    app.expectText("ACP mock-acp-agent [code]");

    // 2. Preset [1]: ACP agent calls render_tui_artifact(interactive: false) over HTTP MCP
    //    -> compiled static QmlTui snapshot commits directly into native Scrollback!
    const mark1 = app.scrollbackRowCount();
    app.press("1");
    app.waitForScrollbackText("ACP Service Snapshot", { timeout: 5000 });
    app.expectScrollbackText("ACP Healthy:");
    app.expectScrollbackText("api-gateway");
    if (app.scrollbackRowCount() <= mark1) {
        throw new Error("Expected scrollback rows to increase after ACP snapshot");
    }
    app.expectText("Inline ACP Chat");

    // 3. Preset [2]: ACP agent sends session/request_permission -> inline AiAcpPermissionBanner pauses.
    app.press("2");
    app.waitForText("ACP Permission: Update Alert Threshold (60ms)", { timeout: 5000 });

    // Approve with [A] -> ACP agent calls set_alert_threshold(60) & render_tui_artifact(interactive: true)
    // -> stays in Inline mode with [O] Open in AltScreen launch bar!
    app.press("a");
    app.waitForScrollbackText("Interactive artifact ready: ACP Alert SLA Control", { timeout: 5000 });
    app.waitForText("Interactive: ACP Alert SLA Control", { timeout: 5000 });
    app.expectText("[O] Open in AltScreen");

    // 4. Press [O] -> transitions Terminal.mode to AltScreen with live interactive ACP widget!
    app.press("o");
    app.waitForText("AltScreen · ACP Alert SLA Control", { timeout: 3000 });
    app.expectText("Threshold: 60ms");

    // Click Spike button inside the ACP-generated full-screen artifact!
    app.clickText("Spike");
    app.waitForText("Simulated latency spike", { timeout: 3000 });

    // Press [Esc] -> returns cleanly to Terminal.Inline and flushes return summary to Scrollback!
    app.press("Escape");
    app.waitForText("Inline ACP Chat", { timeout: 3000 });
    app.waitForScrollbackText("Returned to inline chat", { timeout: 3000 });

    const stats = app.frameStats();
    if (stats.dirtyDuringPaintTotal !== 0) {
        throw new Error("Expected dirtyDuringPaintTotal === 0, got " + stats.dirtyDuringPaintTotal);
    }

    app.press("Q", ["Ctrl"]);
}
