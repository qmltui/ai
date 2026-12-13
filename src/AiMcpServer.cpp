#include "AiMcpServer.h"
#include "ArtifactCatalog.h"
#include "ArtifactView.h"

#include <LLMQore/BaseTool.hpp>
#include <LLMQore/FutureUtils.hpp>
#include <LLMQore/McpHttpServerTransport.hpp>
#include <LLMQore/McpServer.hpp>
#include <LLMQore/McpStdioServerTransport.hpp>
#include <QHostAddress>
#include <QJsonArray>
#include <QJsonObject>
#include <QMetaObject>
#include <QPromise>
#include <QThread>
#include <optional>

namespace qmltui::ai {

namespace {

class McpRenderArtifactTool : public LLMQore::BaseTool {
public:
    explicit McpRenderArtifactTool(QPointer<ArtifactView> target, QPointer<AiMcpServer> owner,
                                   QObject* parent = nullptr)
        : LLMQore::BaseTool(parent), m_target(std::move(target)), m_owner(std::move(owner)) {}

    QString id() const override { return QStringLiteral("render_tui_artifact"); }
    QString displayName() const override { return QStringLiteral("Render TUI Artifact"); }
    QString description() const override {
        return QStringLiteral(
            "Compile and render a QmlTui QML widget into the running terminal host. "
            "Never import QtQuick; use 'import QmlTui', 'import QmlTui.Controls', and "
            "'import QmlTui.Charts'. Choose borderless layouts or Panel/bordered cards as "
            "appropriate for the UI (the host itself is borderless, so avoid nested borders). "
            "Set interactive: false for finite-height visual snapshots (Scrollback) or "
            "interactive: true for full-screen interactive controls (AltScreen).");
    }
    LLMQore::ToolSafety safety() const override { return LLMQore::ToolSafety::ReadOnly; }

    QJsonObject parametersSchema() const override {
        return QJsonObject{
            {QStringLiteral("type"), QStringLiteral("object")},
            {QStringLiteral("properties"),
             QJsonObject{
                 {QStringLiteral("title"),
                  QJsonObject{{QStringLiteral("type"), QStringLiteral("string")},
                              {QStringLiteral("description"),
                               QStringLiteral("Short title for the rendered artifact")}}},
                 {QStringLiteral("qml"),
                  QJsonObject{{QStringLiteral("type"), QStringLiteral("string")},
                              {QStringLiteral("description"),
                               QStringLiteral("Complete QmlTui QML source to compile and mount")}}},
                 {QStringLiteral("interactive"),
                  QJsonObject{
                      {QStringLiteral("type"), QStringLiteral("boolean")},
                      {QStringLiteral("description"),
                       QStringLiteral("Optional hint: true for interactive controls (AltScreen), "
                                      "false for static snapshots (Scrollback). Omit to "
                                      "auto-detect.")}}},
             }},
            {QStringLiteral("required"),
             QJsonArray{QStringLiteral("title"), QStringLiteral("qml")}},
        };
    }

    QFuture<LLMQore::ToolResult> executeAsync(const QJsonObject& input) override {
        auto promise = std::make_shared<QPromise<LLMQore::ToolResult>>();
        promise->start();
        QFuture<LLMQore::ToolResult> future = promise->future();

        const QString title = input.value(QStringLiteral("title")).toString();
        const QString qml = input.value(QStringLiteral("qml")).toString();
        std::optional<bool> explicitInteractive;
        const QJsonValue interactiveVal = input.value(QStringLiteral("interactive"));
        if (interactiveVal.isBool()) explicitInteractive = interactiveVal.toBool();
        QPointer<ArtifactView> target = m_target;
        QPointer<AiMcpServer> owner = m_owner;

        auto run = [target, owner, title, qml, explicitInteractive, promise]() {
            if (!target) {
                promise->addResult(LLMQore::ToolResult::error(
                    QStringLiteral("ArtifactView target is no longer valid")));
                promise->finish();
                return;
            }
            if (!title.isEmpty()) target->setTitle(title);
            if (target->compileSource(qml)) {
                const bool interactive = explicitInteractive.value_or(target->isInteractive());
                const int compileMs = target->compileTimeMs();
                const QString resolvedTitle = title.isEmpty() ? QStringLiteral("Untitled") : title;
                if (owner) emit owner->artifactRendered(resolvedTitle, qml, interactive, compileMs);
                const QString summary =
                    QStringLiteral("OK: Rendered artifact '%1' in %2 ms (0 errors, %3).")
                        .arg(resolvedTitle)
                        .arg(compileMs)
                        .arg(interactive ? QStringLiteral("interactive")
                                         : QStringLiteral("snapshot"));
                promise->addResult(LLMQore::ToolResult::text(summary));
            } else {
                QString msg = target->diagnosticsText();
                const QString hint = ArtifactCatalog::hintForDiagnostics(target->errors());
                if (!hint.isEmpty()) msg += QStringLiteral("\n\nHint:\n") + hint;
                promise->addResult(LLMQore::ToolResult::error(msg));
            }
            promise->finish();
        };

        if (target && QThread::currentThread() != target->thread()) {
            QMetaObject::invokeMethod(target, std::move(run), Qt::QueuedConnection);
        } else {
            run();
        }
        return future;
    }

private:
    QPointer<ArtifactView> m_target;
    QPointer<AiMcpServer> m_owner;
};

class McpLookupApiTool : public LLMQore::BaseTool {
public:
    explicit McpLookupApiTool(QObject* parent = nullptr) : LLMQore::BaseTool(parent) {}

    QString id() const override { return QStringLiteral("lookup_qmltui_api"); }
    QString displayName() const override { return QStringLiteral("Lookup QmlTui API"); }
    QString description() const override {
        return QStringLiteral("Return properties, enums, and a valid QML snippet for a QmlTui type "
                              "(e.g. 'TableView', 'Panel', 'ChartView', 'Slider', 'ListView').");
    }
    LLMQore::ToolSafety safety() const override { return LLMQore::ToolSafety::ReadOnly; }

    QJsonObject parametersSchema() const override {
        return QJsonObject{
            {QStringLiteral("type"), QStringLiteral("object")},
            {QStringLiteral("properties"),
             QJsonObject{
                 {QStringLiteral("typeName"),
                  QJsonObject{{QStringLiteral("type"), QStringLiteral("string")},
                              {QStringLiteral("description"),
                               QStringLiteral("QmlTui type name or 'all' to list types")}}},
             }},
            {QStringLiteral("required"), QJsonArray{QStringLiteral("typeName")}},
        };
    }

    QFuture<LLMQore::ToolResult> executeAsync(const QJsonObject& input) override {
        const QString typeName = input.value(QStringLiteral("typeName")).toString();
        return LLMQore::readyFuture(
            LLMQore::ToolResult::text(ArtifactCatalog::lookupBuiltin(typeName)));
    }
};

} // namespace

AiMcpServer::AiMcpServer(QObject* parent) : QObject(parent) {}

AiMcpServer::~AiMcpServer() {
    stop();
}

void AiMcpServer::classBegin() {
    m_complete = false;
}

void AiMcpServer::componentComplete() {
    m_complete = true;
    if (m_autoStart) start();
}

void AiMcpServer::setName(const QString& name) {
    if (m_name == name) return;
    m_name = name;
    emit nameChanged();
}

void AiMcpServer::setVersion(const QString& version) {
    if (m_version == version) return;
    m_version = version;
    emit versionChanged();
}

void AiMcpServer::setInstructions(const QString& instructions) {
    if (m_instructions == instructions) return;
    m_instructions = instructions;
    emit instructionsChanged();
}

void AiMcpServer::setContextSchema(const QVariantMap& schema) {
    if (m_contextSchema == schema) return;
    m_contextSchema = schema;
    emit contextSchemaChanged();
}

void AiMcpServer::setTransport(Transport transport) {
    if (m_transport == transport) return;
    m_transport = transport;
    emit transportChanged();
}

void AiMcpServer::setHost(const QString& host) {
    if (m_host == host) return;
    m_host = host;
    emit hostChanged();
}

void AiMcpServer::setPort(int port) {
    if (m_port == port) return;
    m_port = port;
    emit portChanged();
}

void AiMcpServer::setPath(const QString& path) {
    if (m_path == path) return;
    m_path = path;
    emit pathChanged();
}

QUrl AiMcpServer::endpointUrl() const {
    if (m_transport != Http || !m_running || m_actualPort <= 0) return {};
    QUrl url;
    url.setScheme(QStringLiteral("http"));
    url.setHost(m_host.isEmpty() ? QStringLiteral("127.0.0.1") : m_host);
    url.setPort(m_actualPort);
    url.setPath(m_path.startsWith(QLatin1Char('/')) ? m_path : (QLatin1Char('/') + m_path));
    return url;
}

void AiMcpServer::setAutoStart(bool autoStart) {
    if (m_autoStart == autoStart) return;
    m_autoStart = autoStart;
    emit autoStartChanged();
}

void AiMcpServer::setArtifactTarget(ArtifactView* target) {
    if (m_artifactTarget == target) return;
    unregisterArtifactTools();
    m_artifactTarget = target;
    if (m_server && m_artifactTarget) registerArtifactTools();
    emit artifactTargetChanged();
}

QQmlListProperty<QObject> AiMcpServer::resources() {
    return QQmlListProperty<QObject>(this, this, &AiMcpServer::appendResource,
                                     &AiMcpServer::resourceCount, &AiMcpServer::resourceAt,
                                     &AiMcpServer::clearResources);
}

void AiMcpServer::appendResource(QQmlListProperty<QObject>* list, QObject* obj) {
    auto* self = static_cast<AiMcpServer*>(list->data);
    if (!self || !obj) return;
    self->m_resources.append(obj);
    if (auto* tool = qobject_cast<AiTool*>(obj)) self->addTool(tool);
}

qsizetype AiMcpServer::resourceCount(QQmlListProperty<QObject>* list) {
    auto* self = static_cast<AiMcpServer*>(list->data);
    return self ? self->m_resources.size() : 0;
}

QObject* AiMcpServer::resourceAt(QQmlListProperty<QObject>* list, qsizetype index) {
    auto* self = static_cast<AiMcpServer*>(list->data);
    if (!self || index < 0 || index >= self->m_resources.size()) return nullptr;
    return self->m_resources.at(index);
}

void AiMcpServer::clearResources(QQmlListProperty<QObject>* list) {
    auto* self = static_cast<AiMcpServer*>(list->data);
    if (!self) return;
    self->m_resources.clear();
}

void AiMcpServer::addTool(AiTool* tool) {
    if (!tool) return;
    for (const QPointer<AiTool>& existing : m_tools) {
        if (existing == tool) return;
    }
    m_tools.append(tool);
    if (m_server && !tool->name().isEmpty()) m_server->addTool(tool->bridgeTool());
    connect(tool, &QObject::destroyed, this, [this, tool]() { m_tools.removeAll(tool); });
}

void AiMcpServer::removeTool(AiTool* tool) {
    if (!tool) return;
    if (m_tools.removeAll(tool) > 0 && m_server) m_server->removeTool(tool->name());
}

bool AiMcpServer::start() {
    if (m_running) return true;
    stop();
    setLastError({});

    LLMQore::Mcp::McpHttpServerTransport* httpTransport = nullptr;
    if (m_transport == Http) {
        LLMQore::Mcp::HttpServerConfig cfg;
        QHostAddress addr(m_host);
        if (addr.isNull()) addr = QHostAddress::LocalHost;
        cfg.address = addr;
        cfg.port = static_cast<quint16>(qBound(0, m_port, 65535));
        cfg.path = m_path.startsWith(QLatin1Char('/')) ? m_path : (QLatin1Char('/') + m_path);
        httpTransport = new LLMQore::Mcp::McpHttpServerTransport(std::move(cfg), this);
        m_rpcTransport = httpTransport;
    } else {
        m_rpcTransport = new LLMQore::Mcp::McpStdioServerTransport(this);
    }

    LLMQore::Mcp::McpServerConfig serverCfg;
    serverCfg.serverInfo = LLMQore::Mcp::Implementation{m_name, m_version};
    if (m_artifactTarget) {
        serverCfg.instructions = ArtifactCatalog::compactSystemPrompt(
            m_artifactTarget->allowedImports(), m_contextSchema, m_instructions);
    } else {
        serverCfg.instructions = m_instructions;
    }

    m_server = new LLMQore::Mcp::McpServer(m_rpcTransport, std::move(serverCfg), this);

    for (const QPointer<AiTool>& tool : m_tools) {
        if (tool && !tool->name().isEmpty()) m_server->addTool(tool->bridgeTool());
    }
    if (m_artifactTarget) registerArtifactTools();

    connect(m_server, &LLMQore::Mcp::McpServer::clientInitialized, this,
            [this](const LLMQore::Mcp::Implementation& info) {
                emit clientConnected(info.name, info.version);
            });
    connect(m_server, &LLMQore::Mcp::McpServer::toolCallReceived, this,
            &AiMcpServer::toolCallReceived);
    connect(m_server, &LLMQore::Mcp::McpServer::errorOccurred, this, [this](const QString& err) {
        setLastError(err);
        emit errorOccurred(err);
    });

    m_server->start();
    if (httpTransport) {
        m_actualPort = static_cast<int>(httpTransport->serverPort());
        if (m_actualPort == 0 || !httpTransport->isOpen()) {
            setLastError(QStringLiteral("McpServer failed to bind %1:%2").arg(m_host).arg(m_port));
            stop();
            emit errorOccurred(m_lastError);
            return false;
        }
    }

    m_running = true;
    emit runningChanged();
    return true;
}

void AiMcpServer::stop() {
    unregisterArtifactTools();
    if (m_server) {
        m_server->stop();
        delete m_server.data();
        m_server.clear();
    }
    if (m_rpcTransport) {
        delete m_rpcTransport.data();
        m_rpcTransport.clear();
    }
    const bool wasRunning = m_running || m_actualPort != 0;
    m_running = false;
    m_actualPort = 0;
    if (wasRunning) emit runningChanged();
}

void AiMcpServer::registerArtifactTools() {
    if (!m_server || !m_artifactTarget) return;
    unregisterArtifactTools();
    auto* renderTool = new McpRenderArtifactTool(m_artifactTarget, this, this);
    auto* lookupTool = new McpLookupApiTool(this);
    m_artifactTools = {renderTool, lookupTool};
    m_server->addTool(renderTool);
    m_server->addTool(lookupTool);
}

void AiMcpServer::unregisterArtifactTools() {
    for (LLMQore::BaseTool* tool : m_artifactTools) {
        if (!tool) continue;
        if (m_server) m_server->removeTool(tool->id());
        delete tool;
    }
    m_artifactTools.clear();
}

void AiMcpServer::setLastError(const QString& error) {
    if (m_lastError == error) return;
    m_lastError = error;
    emit lastErrorChanged();
}

} // namespace qmltui::ai
