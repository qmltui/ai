#include <LLMQore/AcpTypes.hpp>
#include <LLMQore/FutureUtils.hpp>
#include <LLMQore/JsonRpcSession.hpp>
#include <LLMQore/McpClient.hpp>
#include <LLMQore/McpHttpTransport.hpp>
#include <LLMQore/McpStdioServerTransport.hpp>

#include <QCoreApplication>
#include <QFutureWatcher>
#include <QJsonArray>
#include <QJsonObject>
#include <QLoggingCategory>
#include <QPromise>
#include <QUrl>
#include <memory>

namespace {

using namespace LLMQore;
using namespace LLMQore::Acp;

constexpr const char* kStaticSnapshotQml = R"qml(pragma ComponentBehavior: Bound
import QmlTui
import QmlTui.Controls
ColumnLayout {
    spacing: 1
    RowLayout {
        Layout.fillWidth: true
        Layout.preferredHeight: 1
        spacing: 2
        Text { text: 'ACP Healthy: ' + metrics.healthyCount; bold: true; color: 'ansi:brightgreen' }
        Text { text: 'Warn: ' + metrics.degradedCount; bold: true; color: metrics.degradedCount > 0 ? 'ansi:yellow' : 'ansi:green' }
        Text { text: 'Avg: ' + metrics.avgLatencyMs + 'ms'; color: 'ansi:cyan' }
        Item { Layout.fillWidth: true }
    }
    RowLayout {
        Layout.fillWidth: true
        Layout.preferredHeight: 1
        spacing: 1
        Text { text: 'Trend:'; dim: true }
        Sparkline {
            Layout.preferredWidth: Math.max(10, metrics.latencyHistory.length)
            Layout.preferredHeight: 1
            values: metrics.latencyHistory
            from: 0
            to: 120
            color: 'ansi:cyan'
        }
        Item { Layout.fillWidth: true }
    }
    Column {
        id: acpSvcList
        Layout.fillWidth: true
        Layout.preferredHeight: servicesModel.count
        spacing: 0
        Repeater {
            model: servicesModel
            delegate: RowLayout {
                required property string serviceName
                required property string status
                required property int latencyMs
                width: acpSvcList.width
                height: 1
                spacing: 2
                Text { Layout.fillWidth: true; text: serviceName; clip: true }
                Text { text: latencyMs + 'ms'; color: latencyMs > metrics.alertThresholdMs ? 'ansi:yellow' : 'default' }
                Text { text: status; bold: true; color: status === 'OK' ? 'ansi:green' : 'ansi:red' }
            }
        }
    }
}
)qml";

constexpr const char* kInteractiveAlertQml = R"qml(pragma ComponentBehavior: Bound
import QmlTui
import QmlTui.Controls
ColumnLayout {
    anchors.fill: parent
    spacing: 1
    Text { Layout.fillWidth: true; Layout.preferredHeight: 1; text: 'ACP Alert SLA Control (Threshold: ' + metrics.alertThresholdMs + 'ms)'; bold: true; color: 'ansi:brightcyan'; clip: true }
    Slider {
        objectName: 'acpThresholdSlider'
        Layout.fillWidth: true
        Layout.preferredHeight: 1
        from: 20
        to: 160
        stepSize: 10
        value: metrics.alertThresholdMs
        onValueChanged: artifactHost.emitAction('set_threshold', ({ thresholdMs: Math.round(value) }))
    }
    Rectangle {
        Layout.fillWidth: true
        Layout.fillHeight: true
        border.style: Border.Single
        border.color: 'ansi:brightblack'
        ListView {
            anchors.fill: parent
            model: servicesModel
            delegate: RowLayout {
                required property string serviceName
                required property string status
                required property int latencyMs
                width: ListView.view ? ListView.view.width : 40
                height: 1
                spacing: 2
                Text { Layout.fillWidth: true; text: serviceName; clip: true }
                Text { text: latencyMs + 'ms' }
                Text { text: status === 'OK' ? '[OK]' : '[ALERT]'; bold: true; color: status === 'OK' ? 'ansi:green' : 'ansi:red' }
            }
        }
    }
    RowLayout {
        Layout.fillWidth: true
        Layout.preferredHeight: 1
        spacing: 1
        Button { objectName: 'acpSpikeBtn'; Layout.preferredHeight: 1; topPadding: 0; bottomPadding: 0; color: 'ansi:yellow'; textColor: 'ansi:black'; text: 'Spike'; onClicked: artifactHost.emitAction('spike', ({})) }
        Button { objectName: 'acpAckBtn'; Layout.preferredHeight: 1; topPadding: 0; bottomPadding: 0; color: 'ansi:green'; textColor: 'ansi:black'; text: 'Ack Alerts'; onClicked: artifactHost.emitAction('ack', ({})) }
        Text { Layout.fillWidth: true; text: metrics.lastAction; dim: true; clip: true }
    }
}
)qml";

QFuture<QJsonValue> resolvedJson(const QJsonValue& value) {
    auto promise = std::make_shared<QPromise<QJsonValue>>();
    promise->start();
    promise->addResult(value);
    promise->finish();
    return promise->future();
}

} // namespace

int main(int argc, char* argv[]) {
    // Keep stdout strictly reserved for NDJSON JSON-RPC 2.0 traffic.
    QLoggingCategory::setFilterRules(QStringLiteral("llmqore.*=false\n*.debug=false"));

    QCoreApplication app(argc, argv);
    const QStringList args = app.arguments();
    const bool advertiseHttpMcp = !args.contains(QStringLiteral("--no-http-mcp"));

    auto* transport = new Mcp::McpStdioServerTransport(&app);
    auto* session = new Rpc::JsonRpcSession(transport, &app);

    QString activeSessionId = QStringLiteral("acp-sess-1");
    QString currentMode = QStringLiteral("code");
    QUrl mcpEndpoint;
    QPointer<Mcp::McpClient> mcpClient;

    auto sendUpdate = [session](const QString& sid, const SessionUpdate& update) {
        SessionNotification n;
        n.sessionId = sid;
        n.update = update;
        session->sendNotification(QLatin1String(Method::SessionUpdate), n.toJson());
    };

    auto sendThought = [&](const QString& sid, const QString& text) {
        SessionUpdate u;
        u.sessionUpdate = QString::fromLatin1(SessionUpdateKind::AgentThoughtChunk);
        u.content = ContentBlock::makeText(text);
        sendUpdate(sid, u);
    };

    auto sendMessage = [&](const QString& sid, const QString& text) {
        SessionUpdate u;
        u.sessionUpdate = QString::fromLatin1(SessionUpdateKind::AgentMessageChunk);
        u.content = ContentBlock::makeText(text);
        sendUpdate(sid, u);
    };

    auto sendTool = [&](const QString& sid, const QString& id, const QString& title,
                        const QString& kind, const QString& status, bool isUpdate) {
        SessionUpdate u;
        u.sessionUpdate = QString::fromLatin1(isUpdate ? SessionUpdateKind::ToolCallUpdate
                                                       : SessionUpdateKind::ToolCall);
        ToolCall tc;
        tc.toolCallId = id;
        tc.title = title;
        tc.kind = kind;
        tc.status = status;
        u.toolCall = tc;
        sendUpdate(sid, u);
    };

    auto sendPlan = [&](const QString& sid, const QString& step1Status,
                        const QString& step2Status) {
        SessionUpdate u;
        u.sessionUpdate = QString::fromLatin1(SessionUpdateKind::Plan);
        Plan plan;
        plan.entries = {
            PlanEntry{QStringLiteral("Inspect service metrics"), QStringLiteral("high"),
                      step1Status},
            PlanEntry{QStringLiteral("Render QmlTui artifact"), QStringLiteral("medium"),
                      step2Status},
        };
        u.plan = plan;
        sendUpdate(sid, u);
    };

    auto ensureMcpConnected = [&]() -> QFuture<bool> {
        auto promise = std::make_shared<QPromise<bool>>();
        promise->start();
        QFuture<bool> fut = promise->future();

        if (!mcpEndpoint.isValid()) {
            promise->addResult(false);
            promise->finish();
            return fut;
        }
        if (mcpClient && mcpClient->isInitialized()) {
            promise->addResult(true);
            promise->finish();
            return fut;
        }

        Mcp::HttpTransportConfig cfg;
        cfg.endpoint = mcpEndpoint;
        cfg.spec = Mcp::McpHttpSpec::V2025_03_26;
        auto* httpTransport = Mcp::makeHttpTransport(std::move(cfg), nullptr, &app);
        mcpClient = new Mcp::McpClient(
            httpTransport,
            Mcp::Implementation{QStringLiteral("mock-acp-agent"), QStringLiteral("0.6.0")}, &app);

        auto* watcher = new QFutureWatcher<Mcp::InitializeResult>(&app);
        QObject::connect(watcher, &QFutureWatcherBase::finished, &app, [watcher, promise]() {
            watcher->deleteLater();
            try {
                (void)watcher->result();
                promise->addResult(true);
            } catch (...) {
                promise->addResult(false);
            }
            promise->finish();
        });
        watcher->setFuture(mcpClient->connectAndInitialize(std::chrono::milliseconds(5000)));
        return fut;
    };

    session->setRequestHandler(
        QLatin1String(Method::Initialize), [advertiseHttpMcp](const QJsonObject&) {
            InitializeResult res;
            res.protocolVersion = kAcpProtocolVersion;
            res.agentInfo = Implementation{QStringLiteral("mock-acp-agent"),
                                           QStringLiteral("0.6.0"), QStringLiteral("Mock ACP")};
            res.agentCapabilities.mcpCapabilities.http = advertiseHttpMcp;
            return resolvedJson(res.toJson());
        });

    session->setRequestHandler(
        QLatin1String(Method::NewSession),
        [&activeSessionId, &currentMode, &mcpEndpoint](const QJsonObject& raw) {
            const NewSessionParams params = NewSessionParams::fromJson(raw);
            mcpEndpoint = QUrl();
            for (const McpServer& srv : params.mcpServers) {
                if (srv.type == QLatin1String("http") && !srv.url.isEmpty()) {
                    mcpEndpoint = QUrl(srv.url);
                    break;
                }
            }
            NewSessionResult res;
            res.sessionId = activeSessionId;
            SessionModeState modes;
            modes.currentModeId = currentMode;
            modes.availableModes = {
                SessionMode{QStringLiteral("code"), QStringLiteral("Code"),
                            QStringLiteral("Build & render live widgets")},
                SessionMode{QStringLiteral("plan"), QStringLiteral("Plan"),
                            QStringLiteral("Read-only planning mode")},
            };
            res.modes = modes;
            return resolvedJson(res.toJson());
        });

    session->setRequestHandler(
        QLatin1String(Method::SetMode), [&currentMode, &sendUpdate](const QJsonObject& params) {
            const QString sid = params.value(QStringLiteral("sessionId")).toString();
            currentMode = params.value(QStringLiteral("modeId")).toString();
            SessionUpdate u;
            u.sessionUpdate = QString::fromLatin1(SessionUpdateKind::CurrentModeUpdate);
            u.currentModeId = currentMode;
            sendUpdate(sid, u);
            return resolvedJson(QJsonObject{});
        });

    session->setRequestHandler(
        QLatin1String(Method::Prompt), [&](const QJsonObject& raw) -> QFuture<QJsonValue> {
            const PromptParams params = PromptParams::fromJson(raw);
            const QString sid = params.sessionId;
            QString userText;
            for (const ContentBlock& block : params.prompt) {
                if (!block.text.isEmpty()) userText += block.text;
            }
            const QString lower = userText.toLower();

            auto donePromise = std::make_shared<QPromise<QJsonValue>>();
            donePromise->start();
            QFuture<QJsonValue> doneFuture = donePromise->future();

            auto finishTurn = [donePromise]() {
                PromptResult pr;
                pr.stopReason = QString::fromLatin1(StopReason::EndTurn);
                donePromise->addResult(pr.toJson());
                donePromise->finish();
            };

            if (lower.contains(QStringLiteral("snapshot"))) {
                sendPlan(sid, QStringLiteral("completed"), QStringLiteral("in_progress"));
                sendThought(sid, QStringLiteral("Generating static QmlTui snapshot via ACP..."));
                sendTool(sid, QStringLiteral("tc-snap-1"), QStringLiteral("render_tui_artifact"),
                         QStringLiteral("other"), QStringLiteral("in_progress"), false);

                auto* connWatcher = new QFutureWatcher<bool>(&app);
                QObject::connect(
                    connWatcher, &QFutureWatcherBase::finished, &app,
                    [&, connWatcher, sid, finishTurn]() {
                        connWatcher->deleteLater();
                        const bool hasMcp = connWatcher->result();
                        if (hasMcp && mcpClient) {
                            auto* callWatcher = new QFutureWatcher<ToolResult>(&app);
                            QObject::connect(
                                callWatcher, &QFutureWatcherBase::finished, &app,
                                [&, callWatcher, sid, finishTurn]() {
                                    callWatcher->deleteLater();
                                    sendTool(sid, QStringLiteral("tc-snap-1"),
                                             QStringLiteral("render_tui_artifact"),
                                             QStringLiteral("other"), QStringLiteral("completed"),
                                             true);
                                    sendPlan(sid, QStringLiteral("completed"),
                                             QStringLiteral("completed"));
                                    sendMessage(sid,
                                                QStringLiteral("Rendered ACP Service Snapshot into "
                                                               "scrollback via MCP bridge."));
                                    finishTurn();
                                });
                            callWatcher->setFuture(mcpClient->callTool(
                                QStringLiteral("render_tui_artifact"),
                                QJsonObject{
                                    {QStringLiteral("title"),
                                     QStringLiteral("ACP Service Snapshot")},
                                    {QStringLiteral("interactive"), false},
                                    {QStringLiteral("qml"), QString::fromUtf8(kStaticSnapshotQml)},
                                }));
                        } else {
                            sendTool(sid, QStringLiteral("tc-snap-1"),
                                     QStringLiteral("render_tui_artifact"), QStringLiteral("other"),
                                     QStringLiteral("completed"), true);
                            sendPlan(sid, QStringLiteral("completed"), QStringLiteral("completed"));
                            sendMessage(sid,
                                        QStringLiteral("Here is the static snapshot:\n```qml\n") +
                                            QString::fromUtf8(kStaticSnapshotQml) +
                                            QStringLiteral("```"));
                            finishTurn();
                        }
                    });
                connWatcher->setFuture(ensureMcpConnected());
                return doneFuture;
            }

            if (lower.contains(QStringLiteral("alert"))) {
                sendPlan(sid, QStringLiteral("in_progress"), QStringLiteral("pending"));
                sendThought(sid,
                            QStringLiteral("Requesting ACP permission to adjust alert SLA..."));
                sendTool(sid, QStringLiteral("tc-sla-1"),
                         QStringLiteral("Update Alert Threshold (60ms)"), QStringLiteral("execute"),
                         QStringLiteral("pending"), false);

                RequestPermissionParams perm;
                perm.sessionId = sid;
                perm.toolCall.toolCallId = QStringLiteral("tc-sla-1");
                perm.toolCall.title = QStringLiteral("Update Alert Threshold (60ms)");
                perm.toolCall.kind = QStringLiteral("execute");
                perm.toolCall.status = QStringLiteral("pending");
                perm.options = {
                    PermissionOption{QStringLiteral("allow-once"), QStringLiteral("Allow once"),
                                     QString::fromLatin1(PermissionOptionKind::AllowOnce)},
                    PermissionOption{QStringLiteral("reject-once"), QStringLiteral("Reject"),
                                     QString::fromLatin1(PermissionOptionKind::RejectOnce)},
                };

                auto* permWatcher = new QFutureWatcher<QJsonValue>(&app);
                QObject::connect(
                    permWatcher, &QFutureWatcherBase::finished, &app,
                    [&, permWatcher, sid, finishTurn]() {
                        permWatcher->deleteLater();
                        bool allowed = false;
                        try {
                            const RequestPermissionResult r =
                                RequestPermissionResult::fromJson(permWatcher->result().toObject());
                            allowed = (r.outcome == QLatin1String("selected") &&
                                       r.optionId == QLatin1String("allow-once"));
                        } catch (...) {
                            allowed = false;
                        }

                        if (!allowed) {
                            sendTool(sid, QStringLiteral("tc-sla-1"),
                                     QStringLiteral("Update Alert Threshold (60ms)"),
                                     QStringLiteral("execute"), QStringLiteral("failed"), true);
                            sendMessage(sid, QStringLiteral("ACP permission denied by user."));
                            finishTurn();
                            return;
                        }

                        sendTool(sid, QStringLiteral("tc-sla-1"),
                                 QStringLiteral("Update Alert Threshold (60ms)"),
                                 QStringLiteral("execute"), QStringLiteral("completed"), true);
                        sendPlan(sid, QStringLiteral("completed"), QStringLiteral("in_progress"));

                        auto* connWatcher = new QFutureWatcher<bool>(&app);
                        QObject::connect(
                            connWatcher, &QFutureWatcherBase::finished, &app,
                            [&, connWatcher, sid, finishTurn]() {
                                connWatcher->deleteLater();
                                const bool hasMcp = connWatcher->result();
                                if (hasMcp && mcpClient) {
                                    auto* threshWatcher = new QFutureWatcher<ToolResult>(&app);
                                    QObject::connect(
                                        threshWatcher, &QFutureWatcherBase::finished, &app,
                                        [&, threshWatcher, sid, finishTurn]() {
                                            threshWatcher->deleteLater();
                                            auto* renderWatcher =
                                                new QFutureWatcher<ToolResult>(&app);
                                            QObject::connect(
                                                renderWatcher, &QFutureWatcherBase::finished, &app,
                                                [&, renderWatcher, sid, finishTurn]() {
                                                    renderWatcher->deleteLater();
                                                    sendPlan(sid, QStringLiteral("completed"),
                                                             QStringLiteral("completed"));
                                                    sendMessage(
                                                        sid,
                                                        QStringLiteral(
                                                            "ACP Alert SLA Control ready. Press "
                                                            "[O] to open in AltScreen."));
                                                    finishTurn();
                                                });
                                            renderWatcher->setFuture(mcpClient->callTool(
                                                QStringLiteral("render_tui_artifact"),
                                                QJsonObject{
                                                    {QStringLiteral("title"),
                                                     QStringLiteral("ACP Alert SLA Control")},
                                                    {QStringLiteral("interactive"), true},
                                                    {QStringLiteral("qml"),
                                                     QString::fromUtf8(kInteractiveAlertQml)},
                                                }));
                                        });
                                    threshWatcher->setFuture(mcpClient->callTool(
                                        QStringLiteral("set_alert_threshold"),
                                        QJsonObject{{QStringLiteral("thresholdMs"), 60}}));
                                } else {
                                    sendPlan(sid, QStringLiteral("completed"),
                                             QStringLiteral("completed"));
                                    sendMessage(sid, QStringLiteral(
                                                         "Interactive control ready:\n```qml\n") +
                                                         QString::fromUtf8(kInteractiveAlertQml) +
                                                         QStringLiteral("```"));
                                    finishTurn();
                                }
                            });
                        connWatcher->setFuture(ensureMcpConnected());
                    });
                permWatcher->setFuture(
                    session->sendRequest(QLatin1String(Method::RequestPermission), perm.toJson()));
                return doneFuture;
            }

            sendMessage(sid, QStringLiteral("ACP echo (mode=%1, mcp=%2): %3")
                                 .arg(currentMode,
                                      mcpEndpoint.isValid() ? QStringLiteral("http")
                                                            : QStringLiteral("none"),
                                      userText));
            finishTurn();
            return doneFuture;
        });

    QObject::connect(transport, &Rpc::Transport::closed, &app, &QCoreApplication::quit);
    transport->start();
    return app.exec();
}
