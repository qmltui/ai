/** @param {Runner} app */
function main(app) {
    // 1. Verify startup in Terminal.Inline mode with banner committed to Scrollback.
    app.expectText("Inline Chat");
    app.expectScrollbackText("Hybrid Inline + Scrollback + AltScreen");

    const idleStart = app.frameCount();
    app.advanceTime(300);
    if (app.frameCount() !== idleStart) {
        throw new Error("Expected 0 idle repaints at startup, got " + (app.frameCount() - idleStart));
    }

    // 2. Preset [1]: broken QtQuick draft -> self-heals -> static QML rendered into Scrollback!
    const markBeforeSnap = app.scrollbackRowCount();
    app.press("1");
    app.advanceTime(700);
    app.waitForScrollbackText("Service Health Snapshot");
    app.expectScrollbackText("api-gateway");
    app.expectScrollbackText("Healthy:");
    app.expectScrollbackText("healed x1");
    if (app.scrollbackRowCount() <= markBeforeSnap) {
        throw new Error("Expected scrollback row count to grow after static snapshot");
    }

    // Confirm we remained in Terminal.Inline (no AltScreen jump for static snapshot).
    app.expectText("Inline Chat");

    // 3. Preset [2]: mutating tool pauses on inline AiApprovalBanner.
    const markBeforeInteractive = app.scrollbackRowCount();
    app.press("2");
    app.advanceTime(300);
    app.expectText("Approve Tool: Update Alert Threshold");
    app.expectText("[MUTATING]");

    // Approve with [A] -> interactive artifact compiles -> stays inline until user presses [O]!
    app.press("a");
    app.advanceTime(600);
    app.waitForScrollbackText("Interactive artifact ready: Alert SLA Control");
    if (app.scrollbackRowCount() <= markBeforeInteractive) {
        throw new Error("Expected scrollback row count to grow after interactive turn");
    }
    app.expectText("Interactive: Alert SLA Control");
    app.expectText("[O] Open in AltScreen");

    // 4. Press [O] -> switches runtime Terminal.mode to AltScreen full-screen workspace!
    app.press("o");
    app.advanceTime(50);
    app.expectText("AltScreen · Alert SLA Control");
    app.expectText("Threshold: 60ms");
    app.expectText("api-gateway");

    // Interact directly with Buttons inside the AI-generated full-screen artifact!
    app.clickText("Spike");
    app.advanceTime(50);
    app.expectText("Simulated latency spike");

    app.clickText("Ack Alerts");
    app.advanceTime(50);
    app.expectText("Acknowledged & mitigated alerts");

    // Inspect Generated QML & Diagnostics tabs inside AltScreen via [S].
    app.press("s");
    app.advanceTime(20);
    app.expectText("Generated QML");
    app.expectText("Slider");

    app.press("s");
    app.advanceTime(20);
    app.expectText("Diagnostics");
    app.expectText("Interactive: true");

    // First [Esc] from Diagnostics returns to Live Artifact tab; second [Esc] returns to Inline chat!
    app.press("Escape");
    app.advanceTime(20);
    app.expectText("Threshold: 60ms");

    app.press("Escape");
    app.advanceTime(50);
    app.expectText("Inline Chat");
    app.waitForScrollbackText("Returned to inline chat");
    app.expectScrollbackText("Acknowledged & mitigated alerts");

    // 5. Responsive multi-viewport check in Inline mode and AltScreen mode.
    app.resize(60, 18);
    app.advanceTime(20);
    app.expectText("Inline Chat");

    app.press("o");
    app.advanceTime(30);
    app.expectText("Alert SLA Control");

    app.resize(120, 36);
    app.advanceTime(20);
    app.expectText("Alert SLA Control");

    app.press("Escape");
    app.advanceTime(30);
    app.expectText("Inline Chat");

    const stats = app.frameStats();
    if (stats.dirtyDuringPaintTotal !== 0) {
        throw new Error("Expected dirtyDuringPaintTotal === 0, got " + stats.dirtyDuringPaintTotal);
    }

    app.press("Q", ["Ctrl"]);
}
