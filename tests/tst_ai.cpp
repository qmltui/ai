#include "AiAcpAgent.h"
#include "AiApprovalRequest.h"
#include "AiMcpClient.h"
#include "AiMcpServer.h"
#include "AiMessageModel.h"
#include "AiProvider.h"
#include "AiSession.h"
#include "AiTool.h"
#include "AiTypes.h"
#include "ArtifactCatalog.h"
#include "ArtifactGenerator.h"
#include "ArtifactValidator.h"
#include "ArtifactView.h"

#include <QQmlComponent>
#include <QQmlContext>
#include <QQmlEngine>
#include <QSignalSpy>
#include <QmlTui/Core/Items/Item.h>
#include <QmlTui/Core/Items/Text.h>
#include <QtTest/QtTest>
#include <memory>

using namespace qmltui;
using namespace qmltui::ai;

class TestAi : public QObject {
    Q_OBJECT

private:
    std::unique_ptr<QQmlEngine> createEngine() {
        auto engine = std::make_unique<QQmlEngine>();
        engine->setOutputWarningsToStandardError(false);
        return engine;
    }

    ArtifactView* createQmlArtifactView(QQmlEngine* engine, QObject** outRoot = nullptr) {
        QQmlComponent comp(engine);
        comp.setData(QByteArrayLiteral(R"(
            pragma ComponentBehavior: Bound
            import QmlTui
            import QmlTui.AI

            Item {
                id: hostSecretScope
                property string secretToken: "TOP-SECRET-HOST-VALUE"
                width: 60
                height: 20

                ArtifactView {
                    id: view
                    objectName: "testArtifactView"
                    anchors.fill: parent
                }
            }
        )"),
                     QUrl(QStringLiteral("file:///tst_ai_host.qml")));
        QObject* root = comp.create();
        if (!root) {
            qWarning() << "Failed to create host QML:" << comp.errorString();
            return nullptr;
        }
        if (outRoot) *outRoot = root;
        return root->findChild<ArtifactView*>(QStringLiteral("testArtifactView"));
    }

private slots:
    void validatorRejectsForbiddenImportsAndHazards() {
        const QStringList allowed{QStringLiteral("QmlTui"), QStringLiteral("QmlTui.Controls")};

        // 1. QtQuick forbidden with helpful hint.
        const auto qtQuickErrs = ArtifactValidator::validateSource(
            QStringLiteral("import QtQuick 2.15\nRectangle {}"), allowed);
        QVERIFY(!qtQuickErrs.isEmpty());
        QVERIFY(qtQuickErrs.first().message.contains(QStringLiteral("QtQuick")));

        // 2. Relative / quoted imports forbidden.
        const auto quotedErrs = ArtifactValidator::validateSource(
            QStringLiteral("import \"./evil\"\nimport QmlTui\nItem {}"), allowed);
        QVERIFY(!quotedErrs.isEmpty());
        QVERIFY(quotedErrs.first().message.contains(QStringLiteral("disallowed")));

        // 3. Disallowed module URI rejected.
        const auto unallowedErrs = ArtifactValidator::validateSource(
            QStringLiteral("import QmlTui\nimport QmlTui.PtyView\nItem {}"), allowed);
        QVERIFY(!unallowedErrs.isEmpty());
        QVERIFY(unallowedErrs.first().message.contains(QStringLiteral("QmlTui.PtyView")));

        // 4. Qt.quit() rejected, but mentioning "Qt.quit()" inside a string literal is fine.
        const auto quitErrs = ArtifactValidator::validateSource(
            QStringLiteral("import QmlTui\nItem { Component.onCompleted: Qt.quit() }"), allowed);
        QVERIFY(!quitErrs.isEmpty());
        QVERIFY(quitErrs.first().message.contains(QStringLiteral("Qt.quit")));

        const auto stringMentionOk = ArtifactValidator::validateSource(
            QStringLiteral("import QmlTui\nText { text: \"Do not call Qt.quit()\" }"), allowed);
        QVERIFY(stringMentionOk.isEmpty());

        // 5. Terminal root rejected.
        const auto termErrs = ArtifactValidator::validateSource(
            QStringLiteral("import QmlTui\nTerminal { Text { text: \"hi\" } }"), allowed);
        QVERIFY(!termErrs.isEmpty());
        QVERIFY(termErrs.first().message.contains(QStringLiteral("Terminal")));
    }

    void artifactViewCompilesIsolatesContextClampsTimersAndRetainsLastGood() {
        auto engine = createEngine();
        QObject* hostRoot = nullptr;
        ArtifactView* view = createQmlArtifactView(engine.get(), &hostRoot);
        QVERIFY(view != nullptr);
        std::unique_ptr<QObject> guard(hostRoot);

        view->setContextData({{QStringLiteral("greeting"), QStringLiteral("Hello QmlTui")}});

        QSignalSpy compiledSpy(view, &ArtifactView::compiled);
        QSignalSpy actionSpy(view, &ArtifactView::actionRequested);

        // Compile valid QML using contextData, Timer (too fast -> clamped), and artifactHost.
        const QString goodQml = QStringLiteral(R"(
            pragma ComponentBehavior: Bound
            import QtQml
            import QmlTui

            Item {
                anchors.fill: parent
                Timer {
                    objectName: "fastTimer"
                    interval: 1
                    running: false
                }
                Text {
                    objectName: "label"
                    text: greeting
                }
                Component.onCompleted: artifactHost.emitAction("ready", ({ ok: true }))
            }
        )");
        QVERIFY2(view->compileSource(goodQml), qPrintable(view->diagnosticsText()));
        QCOMPARE(view->status(), ArtifactView::Ready);
        QCOMPARE(compiledSpy.count(), 1);
        QVERIFY(view->item() != nullptr);
        QCOMPARE(view->item()->width(), 60);
        QCOMPARE(view->item()->height(), 20);
        QCOMPARE(actionSpy.count(), 1);
        QCOMPARE(actionSpy.first().at(0).toString(), QStringLiteral("ready"));

        auto* label = view->item()->findChild<qmltui::Text*>(QStringLiteral("label"));
        QVERIFY(label != nullptr);
        QCOMPARE(label->text(), QStringLiteral("Hello QmlTui"));

        // Runaway Timer interval was clamped to >= minTimerIntervalMs (50).
        QObject* timerObj = view->item()->findChild<QObject*>(QStringLiteral("fastTimer"));
        QVERIFY(timerObj != nullptr);
        QVERIFY(timerObj->property("interval").toInt() >= view->minTimerIntervalMs());

        // Live contextData update propagates reactively without recompiling.
        view->setContextData({{QStringLiteral("greeting"), QStringLiteral("Updated Live")}});
        QCOMPARE(label->text(), QStringLiteral("Updated Live"));

        // Context isolation: generated QML must NOT be able to read hostSecretScope.secretToken.
        QPointer<qmltui::Item> previousGood = view->item();
        const QString leakAttemptQml = QStringLiteral(R"(
            import QmlTui
            Text { text: hostSecretScope.secretToken }
        )");
        QVERIFY(!view->compileSource(leakAttemptQml));
        QCOMPARE(view->status(), ArtifactView::Error);
        QVERIFY(!view->errors().isEmpty());
        // retainLastGood defaults to true -> previous good item stays mounted!
        QCOMPARE(view->item(), previousGood.data());

        // Resizing host container propagates through ArtifactView to mounted item.
        auto* hostItem = qobject_cast<qmltui::Item*>(hostRoot);
        QVERIFY(hostItem != nullptr);
        hostItem->setWidth(90);
        hostItem->setHeight(30);
        QCOMPARE(view->item()->width(), 90);
        QCOMPARE(view->item()->height(), 30);
    }

    void mockProviderStreamingThinkingAndModelList() {
        QCOMPARE(AiProvider::defaultUrlForKind(AiProvider::Ollama),
                 QStringLiteral("http://localhost:11434"));
        QCOMPARE(AiProvider::defaultUrlForKind(AiProvider::LlamaCpp),
                 QStringLiteral("http://localhost:8080"));
        QCOMPARE(AiProvider::defaultUrlForKind(AiProvider::OpenAI),
                 QStringLiteral("https://api.openai.com/v1"));
        QCOMPARE(AiProvider::defaultUrlForKind(AiProvider::OpenAIResponses),
                 QStringLiteral("https://api.openai.com/v1"));
        QCOMPARE(AiProvider::defaultUrlForKind(AiProvider::Claude),
                 QStringLiteral("https://api.anthropic.com"));
        QCOMPARE(AiProvider::defaultUrlForKind(AiProvider::Google),
                 QStringLiteral("https://generativelanguage.googleapis.com/v1beta"));
        QCOMPARE(AiProvider::defaultUrlForKind(AiProvider::Mistral),
                 QStringLiteral("https://api.mistral.ai"));

        AiProvider provider;
        provider.setKind(AiProvider::Mock);
        provider.setMockChunkDelayMs(2);
        provider.setMockScript({
            QVariantMap{
                {QStringLiteral("thinking"), QStringLiteral("Analyzing user prompt")},
                {QStringLiteral("chunks"),
                 QStringList{QStringLiteral("Hello "), QStringLiteral("from "),
                             QStringLiteral("LLMQore!")}},
                {QStringLiteral("promptTokens"), 30},
                {QStringLiteral("completionTokens"), 12},
            },
        });

        QSignalSpy modelsSpy(&provider, &AiProvider::modelsRefreshed);
        provider.refreshModels();
        QTRY_COMPARE_WITH_TIMEOUT(modelsSpy.count(), 1, 2000);
        QVERIFY(provider.models().contains(QStringLiteral("mock-coder-v1")));

        AiSession session;
        session.setProvider(&provider);
        session.setSystemPrompt(QStringLiteral("Be concise."));

        QSignalSpy doneSpy(&session, &AiSession::turnCompleted);
        QSignalSpy thinkingSpy(&session, &AiSession::thinkingReceived);

        session.send(QStringLiteral("Say hi"));
        QVERIFY(session.isBusy());
        QTRY_COMPARE_WITH_TIMEOUT(doneSpy.count(), 1, 3000);

        QVERIFY(!session.isBusy());
        QCOMPARE(doneSpy.first().at(0).toString(), QStringLiteral("Hello from LLMQore!"));
        QCOMPARE(thinkingSpy.count(), 1);
        QCOMPARE(session.promptTokens(), 30);
        QCOMPARE(session.completionTokens(), 12);
        QCOMPARE(session.totalTokens(), 42);
        QCOMPARE(session.messages()->count(), 2);

        // Conversation JSON round-trip.
        const QString exported = session.exportConversationJson();
        QVERIFY(exported.contains(QStringLiteral("Say hi")));
        AiSession restored;
        QVERIFY(restored.importConversationJson(exported));
        QVERIFY(restored.messages()->count() >= 2);
    }

    void toolInvocationAndExecutionGateApprovalWorkflow() {
        AiProvider provider;
        provider.setKind(AiProvider::Mock);
        provider.setMockChunkDelayMs(2);
        provider.setMockScript({
            QVariantMap{
                {QStringLiteral("toolCalls"),
                 QVariantList{QVariantMap{
                     {QStringLiteral("name"), QStringLiteral("deploy_config")},
                     {QStringLiteral("arguments"),
                      QVariantMap{{QStringLiteral("env"), QStringLiteral("staging")}}},
                 }}},
            },
            QVariantMap{
                {QStringLiteral("onToolSuccess"), true},
                {QStringLiteral("text"), QStringLiteral("Deployed to staging.")},
            },
        });

        AiTool tool;
        tool.setName(QStringLiteral("deploy_config"));
        tool.setDisplayName(QStringLiteral("Deploy Config"));
        tool.setDescription(QStringLiteral("Mutating deploy test"));
        tool.setSafety(Ai::Mutating);
        tool.setParametersSchema(
            {{QStringLiteral("env"), QVariantMap{{QStringLiteral("type"), QStringLiteral("string")},
                                                 {QStringLiteral("required"), true}}}});
        QVERIFY(tool.requiresApproval());

        int invokedCount = 0;
        connect(&tool, &AiTool::invoked, &tool, [&invokedCount](AiToolCall* call) {
            ++invokedCount;
            QCOMPARE(call->arguments().value(QStringLiteral("env")).toString(),
                     QStringLiteral("staging"));
            call->resolve(QStringLiteral("OK deployed staging"));
        });

        AiSession session;
        session.setProvider(&provider);
        session.addTool(&tool);

        QSignalSpy approvalSpy(&session, &AiSession::approvalRequested);
        QSignalSpy doneSpy(&session, &AiSession::turnCompleted);

        session.send(QStringLiteral("Deploy staging"));
        QTRY_COMPARE_WITH_TIMEOUT(approvalSpy.count(), 1, 3000);
        QVERIFY(session.pendingApproval() != nullptr);
        QCOMPARE(session.pendingApproval()->toolName(), QStringLiteral("deploy_config"));
        QCOMPARE(invokedCount, 0);

        session.pendingApproval()->approve();
        QTRY_COMPARE_WITH_TIMEOUT(doneSpy.count(), 1, 3000);
        QCOMPARE(invokedCount, 1);
        QVERIFY(session.pendingApproval() == nullptr);
        QCOMPARE(doneSpy.first().at(0).toString(), QStringLiteral("Deployed to staging."));
    }

    void artifactGeneratorSelfHealsBrokenQmlThroughToolContinuation() {
        auto engine = createEngine();
        QObject* hostRoot = nullptr;
        ArtifactView* view = createQmlArtifactView(engine.get(), &hostRoot);
        QVERIFY(view != nullptr);
        std::unique_ptr<QObject> guard(hostRoot);

        AiProvider provider;
        provider.setKind(AiProvider::Mock);
        provider.setMockChunkDelayMs(2);
        provider.setMockScript({
            // Attempt 1: deliberately broken QtQuick import
            QVariantMap{
                {QStringLiteral("toolCalls"),
                 QVariantList{QVariantMap{
                     {QStringLiteral("name"), QStringLiteral("render_artifact")},
                     {QStringLiteral("arguments"),
                      QVariantMap{
                          {QStringLiteral("title"), QStringLiteral("Self-Healed Panel")},
                          {QStringLiteral("qml"),
                           QStringLiteral("import QtQuick\nRectangle { color: 'red' }")},
                      }},
                 }}},
            },
            // Attempt 2: triggered when render_artifact returns ToolResult::error
            QVariantMap{
                {QStringLiteral("onToolError"), true},
                {QStringLiteral("toolCalls"),
                 QVariantList{QVariantMap{
                     {QStringLiteral("name"), QStringLiteral("render_artifact")},
                     {QStringLiteral("arguments"),
                      QVariantMap{
                          {QStringLiteral("title"), QStringLiteral("Self-Healed Panel")},
                          {QStringLiteral("qml"),
                           QStringLiteral(
                               "pragma ComponentBehavior: Bound\n"
                               "import QmlTui\n"
                               "Rectangle {\n"
                               "    anchors.fill: parent\n"
                               "    border.style: Border.Single\n"
                               "    Text { objectName: 'healedText'; text: 'Healed OK' }\n"
                               "}\n")},
                      }},
                 }}},
            },
            QVariantMap{
                {QStringLiteral("onToolSuccess"), true},
                {QStringLiteral("text"), QStringLiteral("Mounted after 1 self-heal.")},
            },
        });

        AiSession session;
        session.setProvider(&provider);

        ArtifactGenerator generator;
        generator.setSession(&session);
        generator.setTarget(view);
        generator.setMaxRetries(3);

        QSignalSpy healSpy(&generator, &ArtifactGenerator::healingAttempted);
        QSignalSpy readySpy(&generator, &ArtifactGenerator::artifactReady);
        QSignalSpy doneSpy(&session, &AiSession::turnCompleted);

        session.send(QStringLiteral("Build a panel"));
        QTRY_COMPARE_WITH_TIMEOUT(doneSpy.count(), 1, 4000);

        QCOMPARE(healSpy.count(), 1);
        QCOMPARE(readySpy.count(), 1);
        QCOMPARE(generator.state(), ArtifactGenerator::Ready);
        QCOMPARE(generator.healAttempts(), 1);
        QCOMPARE(view->status(), ArtifactView::Ready);
        QCOMPARE(view->title(), QStringLiteral("Self-Healed Panel"));

        auto* text = view->item()->findChild<qmltui::Text*>(QStringLiteral("healedText"));
        QVERIFY(text != nullptr);
        QCOMPARE(text->text(), QStringLiteral("Healed OK"));
    }

    void mcpServerAndClientLoopbackCanRenderLiveArtifact() {
        auto engine = createEngine();
        QObject* hostRoot = nullptr;
        ArtifactView* view = createQmlArtifactView(engine.get(), &hostRoot);
        QVERIFY(view != nullptr);
        std::unique_ptr<QObject> guard(hostRoot);

        AiTool pingTool;
        pingTool.setName(QStringLiteral("ping_host"));
        pingTool.setDescription(QStringLiteral("Return pong with echoed message"));
        pingTool.setParametersSchema({{QStringLiteral("msg"), QStringLiteral("string")}});
        connect(&pingTool, &AiTool::invoked, &pingTool, [](AiToolCall* call) {
            call->resolve(QStringLiteral("pong:") +
                          call->arguments().value(QStringLiteral("msg")).toString());
        });

        AiMcpServer server;
        server.setName(QStringLiteral("test-qmltui-mcp"));
        server.setTransport(AiMcpServer::Http);
        server.setHost(QStringLiteral("127.0.0.1"));
        server.setPort(0); // ephemeral port
        server.addTool(&pingTool);
        server.setArtifactTarget(view);
        QVERIFY2(server.start(), qPrintable(server.lastError()));
        QVERIFY(server.actualPort() > 0);
        QVERIFY(server.endpointUrl().isValid());

        AiMcpClient client;
        client.setName(QStringLiteral("loopback"));
        client.setTransport(AiMcpClient::StreamableHttp);
        client.setUrl(server.endpointUrl());

        QSignalSpy initSpy(&client, &AiMcpClient::initialized);
        QSignalSpy toolsSpy(&client, &AiMcpClient::toolsUpdated);
        client.connectToServer();
        QTRY_COMPARE_WITH_TIMEOUT(initSpy.count(), 1, 5000);
        QTRY_VERIFY_WITH_TIMEOUT(toolsSpy.count() >= 1 && client.toolsModel()->count() >= 3, 5000);

        // Call custom AiTool over MCP HTTP.
        QSignalSpy callSpy(&client, &AiMcpClient::toolCallCompleted);
        client.callTool(QStringLiteral("ping_host"),
                        {{QStringLiteral("msg"), QStringLiteral("hello")}});
        QTRY_COMPARE_WITH_TIMEOUT(callSpy.count(), 1, 5000);
        QVERIFY(!callSpy.first().at(0).toString().isEmpty());
        QCOMPARE(callSpy.first().at(1).toString(), QStringLiteral("pong:hello"));
        QCOMPARE(callSpy.first().at(2).toBool(), false);

        // Push a live QmlTui widget from the MCP client straight into ArtifactView!
        callSpy.clear();
        client.callTool(
            QStringLiteral("render_tui_artifact"),
            {
                {QStringLiteral("title"), QStringLiteral("Remote MCP Widget")},
                {QStringLiteral("qml"),
                 QStringLiteral("pragma ComponentBehavior: Bound\n"
                                "import QmlTui\n"
                                "Text { objectName: 'mcpText'; text: 'Rendered via MCP' }\n")},
            });
        QTRY_COMPARE_WITH_TIMEOUT(callSpy.count(), 1, 5000);
        QCOMPARE(callSpy.first().at(2).toBool(), false);
        QCOMPARE(view->status(), ArtifactView::Ready);
        QCOMPARE(view->title(), QStringLiteral("Remote MCP Widget"));
        auto* mcpText = qobject_cast<qmltui::Text*>(view->item());
        QVERIFY(mcpText != nullptr);
        QCOMPARE(mcpText->text(), QStringLiteral("Rendered via MCP"));

        client.disconnectFromServer();
        server.stop();
    }

    void acpAgentValidationAndStateDefaults() {
        AiAcpAgent agent;
        QCOMPARE(agent.state(), Ai::Disconnected);
        QVERIFY(!agent.allowFileSystem());
        QVERIFY(!agent.allowTerminal());

        QSignalSpy errSpy(&agent, &AiAcpAgent::errorOccurred);
        agent.connectToAgent(); // empty command -> safe error state
        QCOMPARE(errSpy.count(), 1);
        QCOMPARE(agent.state(), Ai::ConnectionError);
    }

    void catalogLookupAndDiagnosticHints() {
        ArtifactCatalog catalog;
        catalog.registerEntry(QStringLiteral("MyCustomModel"),
                              QStringLiteral("Custom model with roles: id, score."));
        QVERIFY(catalog.lookup(QStringLiteral("MyCustomModel")).contains(QStringLiteral("score")));
        QVERIFY(catalog.lookup(QStringLiteral("Panel")).contains(QStringLiteral("titleTrailing")));
        QVERIFY(catalog.lookup(QStringLiteral("all")).contains(QStringLiteral("Slider")));

        const QString hint = ArtifactCatalog::hintForDiagnostics({
            QVariantMap{{QStringLiteral("message"),
                         QStringLiteral("Import 'QtQuick' is forbidden; invalid elide property")}},
        });
        QVERIFY(hint.contains(QStringLiteral("import QmlTui")));
        QVERIFY(hint.contains(QStringLiteral("clip: true")));
    }

    void qmlPromiseApisChainAndRejectCleanlyInQml() {
        auto engine = createEngine();

        QQmlComponent comp(engine.get());
        comp.setData(QByteArrayLiteral(R"(
            pragma ComponentBehavior: Bound
            import QtQml
            import QmlTui
            import QmlTui.AI

            Item {
                id: root
                property int modelsCount: 0
                property string askText: ""
                property int askTokens: 0
                property string parallelJoined: ""
                property string mcpPingResult: ""
                property string acpRejectError: ""
                property bool allDone: false

                AiProvider {
                    id: prov
                    kind: AiProvider.Mock
                    mockChunkDelayMs: 2
                    mockScript: [
                        { match: "alpha", reusable: true, text: "Reply-A", promptTokens: 10, completionTokens: 5 },
                        { match: "beta", reusable: true, text: "Reply-B", promptTokens: 12, completionTokens: 6 }
                    ]
                }

                AiSession {
                    id: sess
                    provider: prov
                }

                AiTool {
                    id: echoTool
                    name: "echo_promise"
                    description: "Echo message"
                    parametersSchema: ({ msg: "string" })
                    onInvoked: call => call.resolve("echo:" + call.arguments.msg)
                }

                McpServer {
                    id: srv
                    name: "promise-mcp-server"
                    transport: McpServer.Http
                    host: "127.0.0.1"
                    port: 0
                    Component.onCompleted: {
                        addTool(echoTool);
                        start();
                    }
                }

                McpClient {
                    id: cli
                    transport: McpClient.StreamableHttp
                    url: srv.endpointUrl
                    onToolsUpdated: {
                        if (root.mcpStarted && !root.mcpToolsReady) {
                            root.mcpToolsReady = true;
                            cli.ping(2000)
                                .then(() => cli.callTool("echo_promise", { msg: "ok" }))
                                .then(res => {
                                    root.mcpPingResult = res.text;
                                    root.mcpDone = true;
                                    root.checkAllDone();
                                });
                        }
                    }
                }

                AcpAgent {
                    id: acp
                }

                property bool mcpStarted: false
                property bool mcpToolsReady: false
                property bool mcpDone: false
                property bool othersDone: false

                function checkAllDone(): void {
                    if (root.mcpDone && root.othersDone)
                        root.allDone = true;
                }

                function runChecks(): void {
                    const pModels = prov.refreshModels().then(list => {
                        root.modelsCount = list.length;
                    });

                    const pAsk = sess.askOnce("alpha").then(res => {
                        root.askText = res.text;
                        root.askTokens = res.totalTokens;
                    });

                    const pParallel = Promise.all([sess.askOnce("alpha"), sess.askOnce("beta")])
                        .then(results => {
                            root.parallelJoined = results[0].text + "+" + results[1].text;
                        });

                    root.mcpStarted = true;
                    const pMcpConnect = cli.connectToServer();

                    const pAcpReject = acp.connectToAgent().catch(err => {
                        root.acpRejectError = String(err);
                    });

                    Promise.all([pModels, pAsk, pParallel, pMcpConnect, pAcpReject]).then(() => {
                        root.othersDone = true;
                        root.checkAllDone();
                    });
                }
            }
        )"),
                     QUrl(QStringLiteral("file:///tst_qml_promise.qml")));

        QVERIFY2(!comp.isError(), qPrintable(comp.errorString()));
        std::unique_ptr<QObject> root(comp.create());
        QVERIFY(root != nullptr);

        QVERIFY(QMetaObject::invokeMethod(root.get(), "runChecks"));
        QTRY_COMPARE_WITH_TIMEOUT(root->property("allDone").toBool(), true, 5000);

        QCOMPARE(root->property("modelsCount").toInt(), 2);
        QCOMPARE(root->property("askText").toString(), QStringLiteral("Reply-A"));
        QCOMPARE(root->property("askTokens").toInt(), 15);
        QCOMPARE(root->property("parallelJoined").toString(), QStringLiteral("Reply-A+Reply-B"));
        QCOMPARE(root->property("mcpPingResult").toString(), QStringLiteral("echo:ok"));
        QVERIFY(root->property("acpRejectError").toString().contains(QStringLiteral("command")));
    }

    void artifactViewDetectsStaticVsInteractiveArtifacts() {
        auto engine = createEngine();

        QQmlComponent comp(engine.get());
        comp.setData(QByteArrayLiteral(R"(
            import QtQml
            import QmlTui
            import QmlTui.AI
            ArtifactView {
                width: 60
            }
        )"),
                     QUrl(QStringLiteral("file:///tst_artifact_interactive.qml")));
        QVERIFY2(!comp.isError(), qPrintable(comp.errorString()));
        std::unique_ptr<QObject> obj(comp.create());
        auto* view = qobject_cast<ArtifactView*>(obj.get());
        QVERIFY(view != nullptr);
        QVERIFY(!view->isInteractive());

        // 1. Static report with Sparkline + ProgressBar + Text -> interactive == false
        const QString staticReport = QStringLiteral(R"(
            pragma ComponentBehavior: Bound
            import QmlTui
            import QmlTui.Controls
            ColumnLayout {
                spacing: 1
                Text { Layout.fillWidth: true; Layout.preferredHeight: 1; text: "Summary" }
                Sparkline { Layout.fillWidth: true; Layout.preferredHeight: 1; values: [1, 2, 3] }
                ProgressBar { Layout.fillWidth: true; Layout.preferredHeight: 1; value: 0.5 }
            }
        )");
        QVERIFY2(view->compileSource(staticReport), qPrintable(view->diagnosticsText()));
        QVERIFY(!view->isInteractive());
        QVERIFY(view->implicitHeight() >= 3);

        // 2. Static fixed-height Rectangle -> interactive == false, preserves explicit height
        const QString fixedBox = QStringLiteral(R"(
            import QmlTui
            Rectangle {
                height: 6
                border.style: Border.Single
                Text { text: "Fixed" }
            }
        )");
        QVERIFY2(view->compileSource(fixedBox), qPrintable(view->diagnosticsText()));
        QVERIFY(!view->isInteractive());
        QCOMPARE(view->implicitHeight(), 6);

        // 3. Button -> interactive == true
        const QString withButton = QStringLiteral(R"(
            import QmlTui
            import QmlTui.Controls
            Column {
                Button { text: "Run" }
            }
        )");
        QVERIFY2(view->compileSource(withButton), qPrintable(view->diagnosticsText()));
        QVERIFY(view->isInteractive());

        // 4. Slider -> interactive == true
        const QString withSlider = QStringLiteral(R"(
            import QmlTui
            import QmlTui.Controls
            Slider { from: 0; to: 100; value: 50 }
        )");
        QVERIFY2(view->compileSource(withSlider), qPrintable(view->diagnosticsText()));
        QVERIFY(view->isInteractive());

        // 5. Live Timer -> interactive == true
        const QString withTimer = QStringLiteral(R"(
            import QtQml
            import QmlTui
            Item {
                Text { text: "Live" }
                Timer { interval: 200; running: false }
            }
        )");
        QVERIFY2(view->compileSource(withTimer), qPrintable(view->diagnosticsText()));
        QVERIFY(view->isInteractive());

        // 6. Keys handler / artifactHost.emitAction -> interactive == true
        const QString withAction = QStringLiteral(R"(
            import QmlTui
            Item {
                function trigger() { artifactHost.emitAction("ping", ({})); }
                Text { text: "Action" }
            }
        )");
        QVERIFY2(view->compileSource(withAction), qPrintable(view->diagnosticsText()));
        QVERIFY(view->isInteractive());

        view->clear();
        QVERIFY(!view->isInteractive());
    }

    void acpAgentConnectsStreamsApprovesPermissionsAndForwardsMcpServers() {
        auto engine = createEngine();

        QQmlComponent comp(engine.get());
        comp.setData(QByteArrayLiteral(R"(
            import QtQml
            import QtQml.Models
            import QmlTui
            import QmlTui.AI

            Item {
                id: root
                property string mockAgentPath: ""
                property bool connectedDone: false
                property bool snapshotDone: false
                property bool permissionSeen: false
                property bool interactiveDone: false
                property bool modeSwitched: false
                property bool fencedFallbackDone: false
                property string renderedTitle: ""
                property bool renderedInteractive: false
                property string agentName: ""
                property bool supportsHttpMcp: false
                property int modesCount: 0
                property string finalText: ""

                QtObject {
                    id: stubMetrics
                    property int healthyCount: 3
                    property int degradedCount: 1
                    property int avgLatencyMs: 42
                    property int alertThresholdMs: 60
                    property var latencyHistory: [10, 20, 30, 40]
                    property string lastAction: "Ready"
                }

                ListModel {
                    id: stubServices
                    ListElement { serviceName: "api-gateway"; status: "OK"; latencyMs: 24 }
                }

                ArtifactView {
                    id: targetView
                    width: 60
                    contextData: ({ metrics: stubMetrics, servicesModel: stubServices })
                }

                McpServer {
                    id: srv
                    name: "test-acp-mcp"
                    transport: McpServer.Http
                    host: "127.0.0.1"
                    port: 0
                    artifactTarget: targetView
                    onArtifactRendered: (title, source, interactive, compileMs) => {
                        root.renderedTitle = title;
                        root.renderedInteractive = interactive;
                    }
                }

                AcpAgent {
                    id: agent
                    command: root.mockAgentPath
                    mcpServers: [srv]
                    onPermissionRequested: req => {
                        root.permissionSeen = true;
                        req.allowFirst();
                    }
                }

                AcpAgent {
                    id: fallbackAgent
                    command: root.mockAgentPath
                    args: ["--no-http-mcp"]
                }

                function runFlow(): void {
                    srv.start();
                    agent.connectToAgent()
                        .then(() => agent.startSession())
                        .then(() => {
                            root.connectedDone = true;
                            root.agentName = agent.agentName;
                            root.supportsHttpMcp = agent.supportsHttpMcp;
                            root.modesCount = agent.availableModes.length;
                            return agent.prompt("Show a snapshot");
                        })
                        .then(() => {
                            root.snapshotDone = (root.renderedTitle === "ACP Service Snapshot" && !root.renderedInteractive);
                            return agent.setMode("plan");
                        })
                        .then(() => {
                            root.modeSwitched = true;
                            return agent.prompt("Configure alert SLA");
                        })
                        .then(res => {
                            root.finalText = res.text;
                            root.interactiveDone = (root.renderedTitle === "ACP Alert SLA Control" && root.renderedInteractive);
                            return fallbackAgent.connectToAgent();
                        })
                        .then(() => fallbackAgent.startSession())
                        .then(() => fallbackAgent.prompt("Show a snapshot"))
                        .then(res => {
                            const extracted = targetView.extractFencedQml(res.text);
                            root.fencedFallbackDone = extracted.length > 0 && targetView.compileSource(extracted) && !targetView.interactive;
                        });
                }
            }
        )"),
                     QUrl(QStringLiteral("file:///tst_acp_e2e.qml")));

        QVERIFY2(!comp.isError(), qPrintable(comp.errorString()));
        std::unique_ptr<QObject> root(comp.create());
        QVERIFY(root != nullptr);
        root->setProperty("mockAgentPath", QStringLiteral(QMLTUI_AI_MOCK_ACP_AGENT));

        QVERIFY(QMetaObject::invokeMethod(root.get(), "runFlow"));
        QTRY_COMPARE_WITH_TIMEOUT(root->property("fencedFallbackDone").toBool(), true, 10000);

        QVERIFY(root->property("connectedDone").toBool());
        QCOMPARE(root->property("agentName").toString(), QStringLiteral("mock-acp-agent"));
        QVERIFY(root->property("supportsHttpMcp").toBool());
        QCOMPARE(root->property("modesCount").toInt(), 2);
        QVERIFY(root->property("snapshotDone").toBool());
        QVERIFY(root->property("permissionSeen").toBool());
        QVERIFY(root->property("modeSwitched").toBool());
        QVERIFY(root->property("interactiveDone").toBool());
        QVERIFY(root->property("finalText").toString().contains(QStringLiteral("AltScreen")));
    }
};

QTEST_MAIN(TestAi)
#include "tst_ai.moc"
