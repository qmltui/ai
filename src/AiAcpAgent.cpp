#include "AiAcpAgent.h"
#include "AiMcpServer.h"

#include <LLMQore/AcpAgentConfig.hpp>
#include <LLMQore/AcpClient.hpp>
#include <LLMQore/AcpPermissionProvider.hpp>
#include <LLMQore/DefaultFileSystemProvider.hpp>
#include <LLMQore/TerminalManager.hpp>
#include <QDir>
#include <QFutureWatcher>
#include <QPromise>
#include <QmlPromise/QmlPromise>
#include <memory>
#include <stdexcept>

namespace qmltui::ai {

namespace {

template <typename T>
void rejectPromise(const std::shared_ptr<QPromise<T>>& promise, const QString& message) {
    if (!promise) return;
    promise->setException(std::make_exception_ptr(std::runtime_error(message.toStdString())));
    promise->finish();
}

QVariantList encodeConfigOptions(const QList<LLMQore::Acp::SessionConfigOption>& options) {
    QVariantList list;
    list.reserve(options.size());
    for (const LLMQore::Acp::SessionConfigOption& opt : options) {
        QVariantList choices;
        choices.reserve(opt.options.size());
        for (const LLMQore::Acp::SessionConfigSelectOption& ch : opt.options) {
            choices.append(QVariantMap{
                {QStringLiteral("value"), ch.value},
                {QStringLiteral("name"), ch.name},
                {QStringLiteral("description"), ch.description},
            });
        }
        for (const LLMQore::Acp::SessionConfigSelectGroup& grp : opt.groups) {
            for (const LLMQore::Acp::SessionConfigSelectOption& ch : grp.options) {
                choices.append(QVariantMap{
                    {QStringLiteral("value"), ch.value},
                    {QStringLiteral("name"), ch.name},
                    {QStringLiteral("description"), ch.description},
                    {QStringLiteral("group"), grp.name},
                });
            }
        }
        list.append(QVariantMap{
            {QStringLiteral("id"), opt.id},
            {QStringLiteral("name"), opt.name},
            {QStringLiteral("description"), opt.description},
            {QStringLiteral("category"), opt.category},
            {QStringLiteral("type"), opt.type},
            {QStringLiteral("value"), opt.value},
            {QStringLiteral("enabled"), opt.enabled},
            {QStringLiteral("options"), choices},
        });
    }
    return list;
}

} // namespace

struct AcpPermissionRequest::Impl {
    std::shared_ptr<QPromise<LLMQore::Acp::RequestPermissionResult>> promise;
};

AcpPermissionRequest::AcpPermissionRequest(QString sessionId, QString toolCallId, QString toolTitle,
                                           QString toolKind, QVariantList options,
                                           std::unique_ptr<Impl> impl, QObject* parent)
    : QObject(parent), m_sessionId(std::move(sessionId)), m_toolCallId(std::move(toolCallId)),
      m_toolTitle(std::move(toolTitle)), m_toolKind(std::move(toolKind)),
      m_options(std::move(options)), m_impl(std::move(impl)) {}

AcpPermissionRequest::~AcpPermissionRequest() {
    if (!m_resolved && m_impl && m_impl->promise) {
        m_impl->promise->addResult(LLMQore::Acp::RequestPermissionResult::cancelled());
        m_impl->promise->finish();
    }
}

void AcpPermissionRequest::selectOption(const QString& optionId) {
    if (m_resolved) return;
    m_resolved = true;
    if (m_impl && m_impl->promise) {
        m_impl->promise->addResult(LLMQore::Acp::RequestPermissionResult::selected(optionId));
        m_impl->promise->finish();
    }
    emit resolvedChanged();
    emit decided();
}

void AcpPermissionRequest::allowFirst() {
    for (const QVariant& optVar : m_options) {
        const QVariantMap opt = optVar.toMap();
        const QString kind = opt.value(QStringLiteral("kind")).toString();
        if (kind == QLatin1String(LLMQore::Acp::PermissionOptionKind::AllowOnce) ||
            kind == QLatin1String(LLMQore::Acp::PermissionOptionKind::AllowAlways)) {
            selectOption(opt.value(QStringLiteral("optionId")).toString());
            return;
        }
    }
    if (!m_options.isEmpty()) {
        selectOption(m_options.first().toMap().value(QStringLiteral("optionId")).toString());
        return;
    }
    cancel();
}

void AcpPermissionRequest::cancel() {
    if (m_resolved) return;
    m_resolved = true;
    if (m_impl && m_impl->promise) {
        m_impl->promise->addResult(LLMQore::Acp::RequestPermissionResult::cancelled());
        m_impl->promise->finish();
    }
    emit resolvedChanged();
    emit decided();
}

class AiAcpAgent::PermissionBridge : public LLMQore::Acp::AcpPermissionProvider {
public:
    explicit PermissionBridge(AiAcpAgent* owner)
        : LLMQore::Acp::AcpPermissionProvider(owner), m_owner(owner) {}

    QFuture<LLMQore::Acp::RequestPermissionResult>
    requestPermission(const QString& sessionId, const LLMQore::Acp::ToolCall& toolCall,
                      const QList<LLMQore::Acp::PermissionOption>& options) override {
        auto promise = std::make_shared<QPromise<LLMQore::Acp::RequestPermissionResult>>();
        promise->start();
        QFuture<LLMQore::Acp::RequestPermissionResult> future = promise->future();

        if (!m_owner) {
            promise->addResult(LLMQore::Acp::RequestPermissionResult::cancelled());
            promise->finish();
            return future;
        }

        QVariantList encodedOptions;
        encodedOptions.reserve(options.size());
        for (const LLMQore::Acp::PermissionOption& opt : options) {
            encodedOptions.append(QVariantMap{
                {QStringLiteral("optionId"), opt.optionId},
                {QStringLiteral("name"), opt.name},
                {QStringLiteral("kind"), opt.kind},
            });
        }

        auto impl = std::make_unique<AcpPermissionRequest::Impl>();
        impl->promise = promise;
        auto* req =
            new AcpPermissionRequest(sessionId, toolCall.toolCallId, toolCall.title, toolCall.kind,
                                     std::move(encodedOptions), std::move(impl), m_owner);
        const bool wasEmpty = m_owner->m_permissionQueue.isEmpty();
        m_owner->m_permissionQueue.enqueue(req);
        QPointer<AiAcpAgent> owner = m_owner;
        QObject::connect(req, &AcpPermissionRequest::decided, owner, [owner, req]() {
            if (!owner) return;
            owner->m_permissionQueue.removeAll(req);
            req->deleteLater();
            owner->advancePermissionQueue();
        });
        if (wasEmpty) {
            emit m_owner->pendingPermissionChanged();
            emit m_owner->permissionRequested(req);
        }
        return future;
    }

private:
    QPointer<AiAcpAgent> m_owner;
};

AiAcpAgent::AiAcpAgent(QObject* parent)
    : QObject(parent), m_messages(new AiMessageModel(this)),
      m_permissionBridge(new PermissionBridge(this)) {}

AiAcpAgent::~AiAcpAgent() {
    teardown();
}

void AiAcpAgent::setCommand(const QString& command) {
    if (m_command == command) return;
    m_command = command;
    emit commandChanged();
}

void AiAcpAgent::setArgs(const QStringList& args) {
    if (m_args == args) return;
    m_args = args;
    emit argsChanged();
}

void AiAcpAgent::setCwd(const QString& cwd) {
    if (m_cwd == cwd) return;
    m_cwd = cwd;
    emit cwdChanged();
}

void AiAcpAgent::setEnv(const QVariantMap& env) {
    if (m_env == env) return;
    m_env = env;
    emit envChanged();
}

void AiAcpAgent::setAllowFileSystem(bool allow) {
    if (m_allowFileSystem == allow) return;
    m_allowFileSystem = allow;
    emit allowFileSystemChanged();
}

void AiAcpAgent::setAllowTerminal(bool allow) {
    if (m_allowTerminal == allow) return;
    m_allowTerminal = allow;
    emit allowTerminalChanged();
}

void AiAcpAgent::setMcpServers(const QVariantList& servers) {
    if (m_mcpServers == servers) return;
    m_mcpServers = servers;
    emit mcpServersChanged();
}

AcpPermissionRequest* AiAcpAgent::pendingPermission() const {
    return m_permissionQueue.isEmpty() ? nullptr : m_permissionQueue.head().data();
}

QJSValue AiAcpAgent::connectToAgent() {
    teardown();
    setLastError({});

    if (m_command.trimmed().isEmpty()) {
        setLastError(QStringLiteral("AcpAgent requires a command to launch"));
        setState(Ai::ConnectionError);
        emit errorOccurred(m_lastError);
        return QmlPromise::tryRejected(this, m_lastError);
    }

    LLMQore::Acp::AcpAgentConfig cfg;
    cfg.command = m_command;
    cfg.args = m_args;
    cfg.cwd = m_cwd.isEmpty() ? QDir::currentPath() : m_cwd;
    for (auto it = m_env.constBegin(); it != m_env.constEnd(); ++it) {
        cfg.env.append(LLMQore::Acp::EnvVariable{it.key(), it.value().toString()});
    }

    m_transport = cfg.createTransport(this);
    LLMQore::Acp::Implementation info{QStringLiteral("QmlTui.AI"), QStringLiteral("0.6.0"),
                                      QStringLiteral("QmlTui.AI ACP Host")};
    m_client = new LLMQore::Acp::AcpClient(m_transport, std::move(info), this);
    m_client->setPermissionProvider(m_permissionBridge);

    if (m_allowFileSystem) {
        m_fsProvider = new LLMQore::Acp::DefaultFileSystemProvider(m_client);
        m_client->setFileSystemProvider(m_fsProvider);
    }
    if (m_allowTerminal) {
        m_terminalManager = new LLMQore::Acp::TerminalManager(m_client);
        m_client->setTerminalProvider(m_terminalManager);
    }

    connect(m_client, &LLMQore::Acp::AcpClient::agentMessageChunk, this,
            [this](const QString&, const LLMQore::Acp::ContentBlock& block) {
                if (m_activeAssistantRow < 0)
                    m_activeAssistantRow =
                        m_messages->appendMessage(Ai::Assistant, {}, Ai::Streaming);
                if (!block.text.isEmpty()) {
                    m_messages->appendText(m_activeAssistantRow, block.text);
                    setStreamingText(m_streamingText + block.text);
                }
            });
    connect(m_client, &LLMQore::Acp::AcpClient::agentThoughtChunk, this,
            [this](const QString&, const LLMQore::Acp::ContentBlock& block) {
                if (m_activeAssistantRow < 0)
                    m_activeAssistantRow =
                        m_messages->appendMessage(Ai::Assistant, {}, Ai::Streaming);
                if (!block.text.isEmpty()) {
                    m_messages->appendThinking(m_activeAssistantRow, block.text);
                    setStreamingThinking(m_streamingThinking + block.text);
                }
            });
    connect(m_client, &LLMQore::Acp::AcpClient::toolCallStarted, this,
            [this](const QString&, const LLMQore::Acp::ToolCall& tc) {
                if (m_activeAssistantRow < 0)
                    m_activeAssistantRow =
                        m_messages->appendMessage(Ai::Assistant, {}, Ai::Streaming);
                const QString label = tc.title.isEmpty() ? tc.kind : tc.title;
                m_messages->upsertToolCall(m_activeAssistantRow, tc.toolCallId, label,
                                           tc.rawInput.toVariantMap(), true);
                emit toolCallStarted(tc.toolCallId, label, tc.kind);
            });
    connect(m_client, &LLMQore::Acp::AcpClient::toolCallUpdated, this,
            [this](const QString&, const LLMQore::Acp::ToolCall& tc) {
                if (m_activeAssistantRow < 0) return;
                const QString label = tc.title.isEmpty() ? tc.kind : tc.title;
                const bool running =
                    tc.status == QLatin1String(LLMQore::Acp::ToolCallStatus::Pending) ||
                    tc.status == QLatin1String(LLMQore::Acp::ToolCallStatus::InProgress);
                const bool failed =
                    tc.status == QLatin1String(LLMQore::Acp::ToolCallStatus::Failed);
                m_messages->upsertToolCall(m_activeAssistantRow, tc.toolCallId, label,
                                           tc.rawInput.toVariantMap(), running, tc.status, failed);
                emit toolCallUpdated(tc.toolCallId, label, tc.status);
            });
    connect(m_client, &LLMQore::Acp::AcpClient::planUpdated, this,
            [this](const QString&, const LLMQore::Acp::Plan& plan) {
                QVariantList list;
                list.reserve(plan.entries.size());
                for (const LLMQore::Acp::PlanEntry& entry : plan.entries) {
                    list.append(QVariantMap{
                        {QStringLiteral("content"), entry.content},
                        {QStringLiteral("priority"), entry.priority},
                        {QStringLiteral("status"), entry.status},
                    });
                }
                m_plan = std::move(list);
                emit planChanged();
            });
    connect(m_client, &LLMQore::Acp::AcpClient::availableCommandsUpdated, this,
            [this](const QString&, const QList<LLMQore::Acp::AvailableCommand>& commands) {
                QVariantList list;
                list.reserve(commands.size());
                for (const LLMQore::Acp::AvailableCommand& cmd : commands) {
                    list.append(QVariantMap{
                        {QStringLiteral("name"), cmd.name},
                        {QStringLiteral("description"), cmd.description},
                        {QStringLiteral("inputHint"), cmd.inputHint},
                    });
                }
                m_availableCommands = std::move(list);
                emit availableCommandsChanged();
            });
    connect(m_client, &LLMQore::Acp::AcpClient::modeChanged, this,
            [this](const QString&, const QString& modeId) {
                if (m_currentMode == modeId) return;
                m_currentMode = modeId;
                emit currentModeChanged();
            });
    connect(m_client, &LLMQore::Acp::AcpClient::configOptionsUpdated, this,
            [this](const QString&, const QList<LLMQore::Acp::SessionConfigOption>& options) {
                m_configOptions = encodeConfigOptions(options);
                emit configOptionsChanged();
            });
    connect(m_client, &LLMQore::Acp::AcpClient::agentStderr, this, &AiAcpAgent::stderrLine);
    connect(m_client, &LLMQore::Acp::AcpClient::errorOccurred, this, [this](const QString& err) {
        setLastError(err);
        emit errorOccurred(err);
    });
    connect(m_client, &LLMQore::Acp::AcpClient::disconnected, this, [this]() {
        setBusy(false);
        setState(Ai::Disconnected);
    });

    setState(Ai::Connecting);

    auto promise = std::make_shared<QPromise<QVariantMap>>();
    promise->start();
    QFuture<QVariantMap> resultFuture = promise->future();

    auto* watcher = new QFutureWatcher<LLMQore::Acp::InitializeResult>(this);
    QPointer<AiAcpAgent> self(this);
    connect(watcher, &QFutureWatcherBase::finished, this, [self, watcher, promise]() {
        watcher->deleteLater();
        if (!self) {
            rejectPromise(promise, QStringLiteral("AcpAgent was destroyed"));
            return;
        }
        try {
            const LLMQore::Acp::InitializeResult res = watcher->result();
            if (res.agentInfo.has_value()) {
                self->m_agentName = res.agentInfo->name;
                self->m_agentVersion = res.agentInfo->version;
            }
            self->m_supportsHttpMcp = res.agentCapabilities.mcpCapabilities.http;
            self->m_supportsSseMcp = res.agentCapabilities.mcpCapabilities.sse;
            emit self->agentInfoChanged();
            self->setState(Ai::Connected);
            emit self->initialized();
            promise->addResult(QVariantMap{
                {QStringLiteral("agentName"), self->m_agentName},
                {QStringLiteral("agentVersion"), self->m_agentVersion},
                {QStringLiteral("supportsHttpMcp"), self->m_supportsHttpMcp},
            });
            promise->finish();
        } catch (const std::exception& ex) {
            self->setLastError(QString::fromUtf8(ex.what()));
            self->setState(Ai::ConnectionError);
            emit self->errorOccurred(self->m_lastError);
            rejectPromise(promise, self->m_lastError);
        } catch (...) {
            self->setLastError(QStringLiteral("Failed to initialize ACP agent"));
            self->setState(Ai::ConnectionError);
            emit self->errorOccurred(self->m_lastError);
            rejectPromise(promise, self->m_lastError);
        }
    });
    watcher->setFuture(m_client->connectAndInitialize());
    return QmlPromise::tryFromFuture(this, std::move(resultFuture));
}

void AiAcpAgent::disconnectFromAgent() {
    teardown();
    setState(Ai::Disconnected);
}

QJSValue AiAcpAgent::startSession() {
    if (!m_client || !m_client->isInitialized()) {
        setLastError(QStringLiteral("AcpAgent is not connected"));
        emit errorOccurred(m_lastError);
        return QmlPromise::tryRejected(this, m_lastError);
    }

    LLMQore::Acp::NewSessionParams params;
    params.cwd = m_cwd.isEmpty() ? QDir::currentPath() : m_cwd;

    for (const QVariant& entry : m_mcpServers) {
        if (QObject* obj = entry.value<QObject*>()) {
            if (auto* srv = qobject_cast<AiMcpServer*>(obj)) {
                const QUrl endpoint = srv->endpointUrl();
                if (m_supportsHttpMcp && srv->isRunning() && endpoint.isValid()) {
                    params.mcpServers.append(
                        LLMQore::Acp::McpServer::http(srv->name(), endpoint.toString()));
                }
                continue;
            }
        }
        const QVariantMap map = entry.toMap();
        if (map.isEmpty()) continue;
        const QString name = map.value(QStringLiteral("name")).toString();
        const QString type = map.value(QStringLiteral("type")).toString().toLower();
        if (name.isEmpty()) continue;

        QList<LLMQore::Acp::EnvVariable> headers;
        const QVariantMap hdrMap = map.value(QStringLiteral("headers")).toMap();
        for (auto it = hdrMap.constBegin(); it != hdrMap.constEnd(); ++it) {
            headers.append(LLMQore::Acp::EnvVariable{it.key(), it.value().toString()});
        }
        if (type == QLatin1String("http")) {
            const QString url = map.value(QStringLiteral("url")).toString();
            if (m_supportsHttpMcp && !url.isEmpty()) {
                params.mcpServers.append(LLMQore::Acp::McpServer::http(name, url, headers));
            }
        } else if (type == QLatin1String("sse")) {
            const QString url = map.value(QStringLiteral("url")).toString();
            if (m_supportsSseMcp && !url.isEmpty()) {
                params.mcpServers.append(LLMQore::Acp::McpServer::sse(name, url, headers));
            }
        } else {
            const QString cmd = map.value(QStringLiteral("command")).toString();
            if (!cmd.isEmpty()) {
                QList<LLMQore::Acp::EnvVariable> envVars;
                const QVariantMap envMap = map.value(QStringLiteral("env")).toMap();
                for (auto it = envMap.constBegin(); it != envMap.constEnd(); ++it) {
                    envVars.append(LLMQore::Acp::EnvVariable{it.key(), it.value().toString()});
                }
                params.mcpServers.append(LLMQore::Acp::McpServer::stdio(
                    name, cmd, map.value(QStringLiteral("args")).toStringList(), envVars));
            }
        }
    }

    auto promise = std::make_shared<QPromise<QVariantMap>>();
    promise->start();
    QFuture<QVariantMap> resultFuture = promise->future();

    auto* watcher = new QFutureWatcher<LLMQore::Acp::NewSessionResult>(this);
    QPointer<AiAcpAgent> self(this);
    connect(watcher, &QFutureWatcherBase::finished, this, [self, watcher, promise]() {
        watcher->deleteLater();
        if (!self) {
            rejectPromise(promise, QStringLiteral("AcpAgent was destroyed"));
            return;
        }
        try {
            const LLMQore::Acp::NewSessionResult res = watcher->result();
            self->m_sessionId = res.sessionId;
            emit self->sessionIdChanged();
            QVariantList modesList;
            if (res.modes.has_value()) {
                self->m_currentMode = res.modes->currentModeId;
                emit self->currentModeChanged();
                modesList.reserve(res.modes->availableModes.size());
                for (const LLMQore::Acp::SessionMode& m : res.modes->availableModes) {
                    modesList.append(QVariantMap{
                        {QStringLiteral("id"), m.id},
                        {QStringLiteral("name"), m.name},
                        {QStringLiteral("description"), m.description},
                    });
                }
            }
            self->m_availableModes = std::move(modesList);
            emit self->availableModesChanged();
            self->m_configOptions = encodeConfigOptions(res.configOptions);
            emit self->configOptionsChanged();
            emit self->sessionStarted(self->m_sessionId);
            promise->addResult(QVariantMap{
                {QStringLiteral("sessionId"), self->m_sessionId},
                {QStringLiteral("currentMode"), self->m_currentMode},
            });
            promise->finish();
        } catch (const std::exception& ex) {
            self->setLastError(QString::fromUtf8(ex.what()));
            emit self->errorOccurred(self->m_lastError);
            rejectPromise(promise, self->m_lastError);
        } catch (...) {
            self->setLastError(QStringLiteral("Failed to start ACP session"));
            emit self->errorOccurred(self->m_lastError);
            rejectPromise(promise, self->m_lastError);
        }
    });
    watcher->setFuture(m_client->newSession(params));
    return QmlPromise::tryFromFuture(this, std::move(resultFuture));
}

QJSValue AiAcpAgent::prompt(const QString& text) {
    const QString trimmed = text.trimmed();
    if (trimmed.isEmpty()) {
        return QmlPromise::tryRejected(this, QStringLiteral("Prompt must not be empty"));
    }

    if (!m_client || !m_client->isInitialized() || m_sessionId.isEmpty()) {
        setLastError(QStringLiteral("AcpAgent has no active session"));
        emit errorOccurred(m_lastError);
        return QmlPromise::tryRejected(this, m_lastError);
    }
    if (m_busy) {
        return QmlPromise::tryRejected(this,
                                       QStringLiteral("AcpAgent is already processing a prompt"));
    }

    setStreamingText({});
    setStreamingThinking({});
    setLastError({});
    m_messages->appendMessage(Ai::User, trimmed, Ai::Complete);
    m_activeAssistantRow = m_messages->appendMessage(Ai::Assistant, {}, Ai::Streaming);
    setBusy(true);

    auto promise = std::make_shared<QPromise<QVariantMap>>();
    promise->start();
    QFuture<QVariantMap> resultFuture = promise->future();

    auto* watcher = new QFutureWatcher<LLMQore::Acp::PromptResult>(this);
    QPointer<AiAcpAgent> self(this);
    connect(watcher, &QFutureWatcherBase::finished, this, [self, watcher, promise]() {
        watcher->deleteLater();
        if (!self) {
            rejectPromise(promise, QStringLiteral("AcpAgent was destroyed"));
            return;
        }
        try {
            const LLMQore::Acp::PromptResult res = watcher->result();
            if (self->m_activeAssistantRow >= 0) {
                self->m_messages->finalizeMessage(self->m_activeAssistantRow, Ai::Complete);
            }
            self->m_activeAssistantRow = -1;
            const QString finalText = self->m_streamingText;
            self->setBusy(false);
            emit self->turnCompleted(finalText);
            emit self->promptFinished(res.stopReason);
            promise->addResult(QVariantMap{
                {QStringLiteral("stopReason"), res.stopReason},
                {QStringLiteral("text"), finalText},
            });
            promise->finish();
        } catch (const std::exception& ex) {
            const QString err = QString::fromUtf8(ex.what());
            if (self->m_activeAssistantRow >= 0) {
                self->m_messages->finalizeMessage(self->m_activeAssistantRow, Ai::Failed, err);
            }
            self->m_activeAssistantRow = -1;
            self->setLastError(err);
            self->setBusy(false);
            emit self->errorOccurred(err);
            rejectPromise(promise, err);
        } catch (...) {
            self->m_activeAssistantRow = -1;
            self->setBusy(false);
            rejectPromise(promise, QStringLiteral("ACP prompt failed"));
        }
    });
    watcher->setFuture(
        m_client->prompt(m_sessionId, {LLMQore::Acp::ContentBlock::makeText(trimmed)}));
    return QmlPromise::tryFromFuture(this, std::move(resultFuture));
}

void AiAcpAgent::cancel() {
    clearPendingPermissions();
    if (m_client && !m_sessionId.isEmpty()) m_client->cancel(m_sessionId);
    if (m_activeAssistantRow >= 0) {
        m_messages->finalizeMessage(m_activeAssistantRow, Ai::Cancelled);
        m_activeAssistantRow = -1;
    }
    setBusy(false);
}

QJSValue AiAcpAgent::setMode(const QString& modeId) {
    if (!m_client || m_sessionId.isEmpty()) {
        return QmlPromise::tryRejected(this, QStringLiteral("AcpAgent has no active session"));
    }
    return QmlPromise::tryFromFuture(this, m_client->setMode(m_sessionId, modeId));
}

QJSValue AiAcpAgent::setConfigOption(const QString& configId, const QString& valueId) {
    if (!m_client || m_sessionId.isEmpty()) {
        return QmlPromise::tryRejected(this, QStringLiteral("AcpAgent has no active session"));
    }
    QPointer<AiAcpAgent> self(this);
    return QmlPromise::tryFromFuture(
        this, m_client->setConfigOption(m_sessionId, configId, valueId),
        [self](const QList<LLMQore::Acp::SessionConfigOption>& updated) {
            const QVariantList encoded = encodeConfigOptions(updated);
            if (self) {
                self->m_configOptions = encoded;
                emit self->configOptionsChanged();
            }
            return encoded;
        });
}

void AiAcpAgent::setState(Ai::ConnectionState state) {
    if (m_state == state) return;
    const bool wasConnected = isConnected();
    m_state = state;
    emit stateChanged();
    if (wasConnected != isConnected()) emit connectedChanged();
}

void AiAcpAgent::setBusy(bool busy) {
    if (m_busy == busy) return;
    m_busy = busy;
    emit busyChanged();
}

void AiAcpAgent::setLastError(const QString& error) {
    if (m_lastError == error) return;
    m_lastError = error;
    emit lastErrorChanged();
}

void AiAcpAgent::setStreamingText(const QString& text) {
    if (m_streamingText == text) return;
    m_streamingText = text;
    emit streamingTextChanged();
}

void AiAcpAgent::setStreamingThinking(const QString& thinking) {
    if (m_streamingThinking == thinking) return;
    m_streamingThinking = thinking;
    emit streamingThinkingChanged();
}

void AiAcpAgent::teardown() {
    clearPendingPermissions();
    if (m_client) {
        m_client->shutdown();
        delete m_client.data();
        m_client.clear();
    }
    m_fsProvider.clear();
    m_terminalManager.clear();
    if (m_transport) {
        delete m_transport.data();
        m_transport.clear();
    }
    if (!m_sessionId.isEmpty()) {
        m_sessionId.clear();
        emit sessionIdChanged();
    }
    if (!m_availableModes.isEmpty()) {
        m_availableModes.clear();
        emit availableModesChanged();
    }
    if (!m_configOptions.isEmpty()) {
        m_configOptions.clear();
        emit configOptionsChanged();
    }
    if (m_supportsHttpMcp || m_supportsSseMcp) {
        m_supportsHttpMcp = false;
        m_supportsSseMcp = false;
        emit agentInfoChanged();
    }
    m_activeAssistantRow = -1;
    setStreamingText({});
    setStreamingThinking({});
    setBusy(false);
}

void AiAcpAgent::clearPendingPermissions() {
    if (m_permissionQueue.isEmpty()) return;
    const auto queue = std::exchange(m_permissionQueue, {});
    for (const QPointer<AcpPermissionRequest>& req : queue) {
        if (req && !req->isResolved()) req->cancel();
        if (req) req->deleteLater();
    }
    emit pendingPermissionChanged();
}

void AiAcpAgent::advancePermissionQueue() {
    while (!m_permissionQueue.isEmpty() && !m_permissionQueue.head())
        m_permissionQueue.dequeue();
    emit pendingPermissionChanged();
    if (!m_permissionQueue.isEmpty() && m_permissionQueue.head()) {
        emit permissionRequested(m_permissionQueue.head().data());
    }
}

} // namespace qmltui::ai
