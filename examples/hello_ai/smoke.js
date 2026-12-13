/** @param {Runner} app */
function main(app) {
    // 1. Verify clean initial frame and zero idle repaints.
    app.expectText("QmlTui.AI");
    app.expectText("No live artifact mounted yet");

    const idleStart = app.frameCount();
    app.advanceTime(300);
    if (app.frameCount() !== idleStart) {
        throw new Error("Expected 0 idle repaints at startup, got " + (app.frameCount() - idleStart));
    }

    // 2. Trigger preset 1: broken QtQuick draft -> automatic self-heal -> live mounted dashboard.
    app.press("1");
    app.advanceTime(600);
    app.expectText("Service Health Monitor");
    app.expectText("api-gateway");
    app.expectText("healed x1");

    // 3. Interact directly with a button inside the AI-generated live artifact!
    app.clickText("Spike");
    app.advanceTime(50);
    app.expectText("Simulated latency spike");

    // 4. Toggle source & diagnostics views with [S].
    app.press("s");
    app.advanceTime(20);
    app.expectText("Generated QML");
    app.expectText("ColumnLayout");

    app.press("s");
    app.advanceTime(20);
    app.expectText("Diagnostics");
    app.expectText("Self-heals: 1");

    app.press("s");
    app.advanceTime(20);

    // 5. Trigger preset 2: mutating tool pauses on AiApprovalBanner until user approves.
    app.press("2");
    app.advanceTime(300);
    app.expectText("Approve Tool: Update Alert Threshold");
    app.expectText("[MUTATING]");

    // Approve with [A] -> tool runs -> new interactive SLA Control artifact mounts!
    app.press("a");
    app.advanceTime(500);
    app.expectText("Alert SLA Control");
    app.expectText("Threshold: 60ms");

    // 6. Responsive multi-viewport check.
    app.resize(60, 18);
    app.advanceTime(20);
    app.expectText("QmlTui.AI");

    app.resize(120, 36);
    app.advanceTime(20);
    app.expectText("Alert SLA Control");

    const stats = app.frameStats();
    if (stats.dirtyDuringPaintTotal !== 0) {
        throw new Error("Expected dirtyDuringPaintTotal === 0, got " + stats.dirtyDuringPaintTotal);
    }

    app.press("Q", ["Ctrl"]);
}
