/** @param {Runner} app */
function main(app) {
    app.marker("Startup");
    app.expectText("QmlTui.AI");
    app.sleep(700);

    app.marker("Self-Healing Artifact Generation");
    app.press("1");
    app.advanceTime(600);
    app.expectText("Service Health Monitor");
    app.sleep(1100);

    app.marker("Live Interaction Inside Generated Widget");
    app.clickText("Spike");
    app.sleep(900);
    app.clickText("Ack Alerts");
    app.sleep(900);

    app.marker("Inspect Generated QML");
    app.press("s");
    app.sleep(1100);
    app.press("s");
    app.sleep(800);
    app.press("s");
    app.sleep(500);

    app.marker("Mutating Tool Approval Gate");
    app.press("2");
    app.advanceTime(300);
    app.expectText("Approve Tool");
    app.sleep(1100);

    app.press("a");
    app.advanceTime(500);
    app.expectText("Alert SLA Control");
    app.sleep(1200);

    app.press("Q", ["Ctrl"]);
}
