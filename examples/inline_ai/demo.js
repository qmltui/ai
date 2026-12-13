/** @param {Runner} app */
function main(app) {
    app.marker("Inline Mode Startup");
    app.expectText("Inline Chat");
    app.expectScrollbackText("Hybrid Inline + Scrollback + AltScreen");
    app.sleep(700);

    app.marker("Static QML Snapshot into Scrollback");
    app.press("1");
    app.advanceTime(700);
    app.waitForScrollbackText("Service Health Snapshot");
    app.sleep(1200);

    app.marker("Interactive Artifact + Approval Gate");
    app.press("2");
    app.advanceTime(300);
    app.expectText("Approve Tool");
    app.sleep(1000);

    app.press("a");
    app.advanceTime(600);
    app.expectText("[O] Open in AltScreen");
    app.sleep(1000);

    app.marker("Press [O] -> Full-Screen AltScreen");
    app.press("o");
    app.advanceTime(50);
    app.expectText("AltScreen · Alert SLA Control");
    app.sleep(900);

    app.clickText("Spike");
    app.sleep(800);
    app.clickText("Ack Alerts");
    app.sleep(900);

    app.marker("Inspect QML & Return to Inline Chat");
    app.press("s");
    app.sleep(900);
    app.press("Escape");
    app.sleep(500);
    app.press("Escape");
    app.advanceTime(50);
    app.expectText("Inline Chat");
    app.sleep(1000);

    app.press("Q", ["Ctrl"]);
}
