#include "AiMcpClient.h"

#include <LLMQore/McpClient.hpp>
#include <LLMQore/McpHttpTransport.hpp>
#include <LLMQore/RpcStdioTransport.hpp>
#include <QFutureWatcher>
#include <QJsonObject>
#include <QProcessEnvironment>
#include <QPromise>
#include <QUuid>
#include <QmlPromise/QmlPromise>
#include <algorithm>
#include <chrono>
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

} // namespace

AiMcpListModel::AiMcpListModel(QObject* parent) : QAbstractListModel(parent) {}

int AiMcpListModel::rowCount(const QModelIndex& parent) const {
    if (parent.isValid()) return 0;
    return static_cast<int>(m_items.size());
}

QVariant AiMcpListModel::data(const QModelIndex& index, int role) const {
    if (!index.isValid() || index.row() < 0 || index.row() >= m_items.size()) return {};
    const Item& item = m_items.at(index.row());
    switch (role) {
    case Qt::DisplayRole:
    case NameRole:
        return item.name;
    case TitleRole:
        return item.title.isEmpty() ? item.name : item.title;
    case DescriptionRole:
        return item.description;
    case UriRole:
        return item.uri;
    case MimeTypeRole:
        return item.mimeType;
    case SchemaRole:
        return item.schema;
    default:
        return {};
    }
}

QHash<int, QByteArray> AiMcpListModel::roleNames() const {
    return {
        {NameRole, QByteArrayLiteral("name")},
        {TitleRole, QByteArrayLiteral("title")},
        {DescriptionRole, QByteArrayLiteral("description")},
        {UriRole, QByteArrayLiteral("uri")},
        {MimeTypeRole, QByteArrayLiteral("mimeType")},
        {SchemaRole, QByteArrayLiteral("schema")},
    };
}

void AiMcpListModel::setItems(QList<Item> items) {
    beginResetModel();
    m_items = std::move(items);
    endResetModel();
    emit countChanged();
}

void AiMcpListModel::clear() {
    if (m_items.isEmpty()) return;
    beginResetModel();
    m_items.clear();
    endResetModel();
    emit countChanged();
}

AiMcpClient::AiMcpClient(QObject* parent)
    : QObject(parent), m_toolsModel(new AiMcpListModel(this)),
      m_resourcesModel(new AiMcpListModel(this)), m_promptsModel(new AiMcpListModel(this)) {}

AiMcpClient::~AiMcpClient() {
    teardownClient();
}

void AiMcpClient::classBegin() {
    m_complete = false;
}

void AiMcpClient::componentComplete() {
    m_complete = true;
    if (m_autoConnect) connectToServer();
}

void AiMcpClient::setName(const QString& name) {
    if (m_name == name) return;
    m_name = name;
    emit nameChanged();
}

void AiMcpClient::setTransport(Transport transport) {
    if (m_transport == transport) return;
    m_transport = transport;
    emit transportChanged();
}

void AiMcpClient::setCommand(const QString& command) {
    if (m_command == command) return;
    m_command = command;
    emit commandChanged();
}

void AiMcpClient::setArgs(const QStringList& args) {
    if (m_args == args) return;
    m_args = args;
    emit argsChanged();
}

void AiMcpClient::setWorkingDirectory(const QString& dir) {
    if (m_workingDirectory == dir) return;
    m_workingDirectory = dir;
    emit workingDirectoryChanged();
}

void AiMcpClient::setEnv(const QVariantMap& env) {
    if (m_env == env) return;
    m_env = env;
    emit envChanged();
}

void AiMcpClient::setUrl(const QUrl& url) {
    if (m_url == url) return;
    m_url = url;
    emit urlChanged();
}

void AiMcpClient::setHeaders(const QVariantMap& headers) {
    if (m_headers == headers) return;
    m_headers = headers;
    emit headersChanged();
}

void AiMcpClient::setAutoConnect(bool autoConnect) {
    if (m_autoConnect == autoConnect) return;
    m_autoConnect = autoConnect;
    emit autoConnectChanged();
}

void AiMcpClient::setConnectTimeoutMs(int timeoutMs) {
    const int clamped = std::max(500, timeoutMs);
    if (m_connectTimeoutMs == clamped) return;
    m_connectTimeoutMs = clamped;
    emit connectTimeoutMsChanged();
}

QJSValue AiMcpClient::connectToServer() {
    teardownClient();
    setLastError({});

    LLMQore::Rpc::Transport* transport = nullptr;
    if (m_transport == Stdio) {
        if (m_command.trimmed().isEmpty()) {
            setLastError(QStringLiteral("McpClient: stdio transport requires a command"));
            setState(Ai::ConnectionError);
            emit errorOccurred(m_lastError);
            return QmlPromise::tryRejected(this, m_lastError);
        }
        LLMQore::Rpc::StdioLaunchConfig cfg;
        cfg.program = m_command;
        cfg.arguments = m_args;
        cfg.workingDirectory = m_workingDirectory;
        QProcessEnvironment procEnv = QProcessEnvironment::systemEnvironment();
        for (auto it = m_env.constBegin(); it != m_env.constEnd(); ++it) {
            procEnv.insert(it.key(), it.value().toString());
        }
        cfg.environment = procEnv;
        transport = new LLMQore::Rpc::StdioClientTransport(std::move(cfg), this);
    } else {
        if (!m_url.isValid() || m_url.isEmpty()) {
            setLastError(QStringLiteral("McpClient: HTTP transport requires a valid url"));
            setState(Ai::ConnectionError);
            emit errorOccurred(m_lastError);
            return QmlPromise::tryRejected(this, m_lastError);
        }
        LLMQore::Mcp::HttpTransportConfig cfg;
        cfg.endpoint = m_url;
        cfg.spec = (m_transport == Sse) ? LLMQore::Mcp::McpHttpSpec::V2024_11_05
                                        : LLMQore::Mcp::McpHttpSpec::V2025_03_26;
        for (auto it = m_headers.constBegin(); it != m_headers.constEnd(); ++it) {
            cfg.headers.insert(it.key(), it.value().toString());
        }
        transport = LLMQore::Mcp::makeHttpTransport(std::move(cfg), nullptr, this);
    }

    m_rpcTransport = transport;
    LLMQore::Mcp::Implementation clientInfo{QStringLiteral("QmlTui.AI"), QStringLiteral("0.6.0")};
    m_client = new LLMQore::Mcp::McpClient(transport, std::move(clientInfo), this);

    connect(m_client, &LLMQore::Mcp::McpClient::toolsChanged, this, [this]() { refreshTools(); });
    connect(m_client, &LLMQore::Mcp::McpClient::resourcesChanged, this,
            [this]() { refreshResources(); });
    connect(m_client, &LLMQore::Mcp::McpClient::promptsChanged, this,
            [this]() { refreshPrompts(); });
    connect(m_client, &LLMQore::Mcp::McpClient::logMessage, this,
            [this](const QString& level, const QString& logger, const QJsonValue&,
                   const QString& message) { emit logMessage(level, logger, message); });
    connect(m_client, &LLMQore::Mcp::McpClient::errorOccurred, this, [this](const QString& err) {
        setLastError(err);
        emit errorOccurred(err);
    });
    connect(m_client, &LLMQore::Mcp::McpClient::disconnected, this, [this]() {
        if (m_state != Ai::Disconnected) setState(Ai::Disconnected);
    });

    setState(Ai::Connecting);

    auto promise = std::make_shared<QPromise<QVariantMap>>();
    promise->start();
    QFuture<QVariantMap> resultFuture = promise->future();

    auto* watcher = new QFutureWatcher<LLMQore::Mcp::InitializeResult>(this);
    QPointer<AiMcpClient> self(this);
    connect(watcher, &QFutureWatcherBase::finished, this, [self, watcher, promise]() {
        watcher->deleteLater();
        if (!self) {
            rejectPromise(promise, QStringLiteral("McpClient was destroyed"));
            return;
        }
        try {
            const LLMQore::Mcp::InitializeResult res = watcher->result();
            self->m_serverName = res.serverInfo.name;
            self->m_serverVersion = res.serverInfo.version;
            self->m_instructions = res.instructions;
            emit self->serverInfoChanged();
            self->setState(Ai::Connected);
            emit self->initialized();
            if (res.capabilities.tools.has_value()) self->refreshTools();
            if (res.capabilities.resources.has_value()) self->refreshResources();
            if (res.capabilities.prompts.has_value()) self->refreshPrompts();
            promise->addResult(QVariantMap{
                {QStringLiteral("serverName"), self->m_serverName},
                {QStringLiteral("serverVersion"), self->m_serverVersion},
                {QStringLiteral("instructions"), self->m_instructions},
                {QStringLiteral("protocolVersion"), res.protocolVersion},
            });
            promise->finish();
        } catch (const std::exception& ex) {
            self->setLastError(QString::fromUtf8(ex.what()));
            self->setState(Ai::ConnectionError);
            emit self->errorOccurred(self->m_lastError);
            rejectPromise(promise, self->m_lastError);
        } catch (...) {
            self->setLastError(QStringLiteral("Failed to initialize MCP server"));
            self->setState(Ai::ConnectionError);
            emit self->errorOccurred(self->m_lastError);
            rejectPromise(promise, self->m_lastError);
        }
    });
    watcher->setFuture(
        m_client->connectAndInitialize(std::chrono::milliseconds(m_connectTimeoutMs)));
    return QmlPromise::tryFromFuture(this, std::move(resultFuture));
}

void AiMcpClient::disconnectFromServer() {
    teardownClient();
    setState(Ai::Disconnected);
}

QJSValue AiMcpClient::ping(int timeoutMs) {
    if (!m_client || !m_client->isInitialized()) {
        return QmlPromise::tryRejected(this, QStringLiteral("McpClient is not connected"));
    }
    return QmlPromise::tryFromFuture(
        this, m_client->ping(std::chrono::milliseconds(std::max(100, timeoutMs))));
}

QJSValue AiMcpClient::refreshTools() {
    if (!m_client || !m_client->isInitialized()) {
        return QmlPromise::tryRejected(this, QStringLiteral("McpClient is not connected"));
    }
    auto promise = std::make_shared<QPromise<QVariantList>>();
    promise->start();
    QFuture<QVariantList> resultFuture = promise->future();

    auto* watcher = new QFutureWatcher<QList<LLMQore::Mcp::ToolInfo>>(this);
    QPointer<AiMcpClient> self(this);
    connect(watcher, &QFutureWatcherBase::finished, this, [self, watcher, promise]() {
        watcher->deleteLater();
        if (!self) {
            rejectPromise(promise, QStringLiteral("McpClient was destroyed"));
            return;
        }
        try {
            const QList<LLMQore::Mcp::ToolInfo> tools = watcher->result();
            QList<AiMcpListModel::Item> items;
            QVariantList jsList;
            items.reserve(tools.size());
            jsList.reserve(tools.size());
            for (const LLMQore::Mcp::ToolInfo& t : tools) {
                const QVariantMap schema = t.inputSchema.toVariantMap();
                items.append(AiMcpListModel::Item{
                    .name = t.name,
                    .title = t.title,
                    .description = t.description,
                    .uri = {},
                    .mimeType = {},
                    .schema = schema,
                });
                jsList.append(QVariantMap{
                    {QStringLiteral("name"), t.name},
                    {QStringLiteral("title"), t.title.isEmpty() ? t.name : t.title},
                    {QStringLiteral("description"), t.description},
                    {QStringLiteral("schema"), schema},
                });
            }
            self->m_toolsModel->setItems(std::move(items));
            emit self->toolsUpdated();
            promise->addResult(std::move(jsList));
            promise->finish();
        } catch (const std::exception& ex) {
            self->setLastError(QString::fromUtf8(ex.what()));
            emit self->errorOccurred(self->m_lastError);
            rejectPromise(promise, self->m_lastError);
        } catch (...) {
            rejectPromise(promise, QStringLiteral("Failed to list MCP tools"));
        }
    });
    watcher->setFuture(m_client->listTools());
    return QmlPromise::tryFromFuture(this, std::move(resultFuture));
}

QJSValue AiMcpClient::refreshResources() {
    if (!m_client || !m_client->isInitialized()) {
        return QmlPromise::tryRejected(this, QStringLiteral("McpClient is not connected"));
    }
    auto promise = std::make_shared<QPromise<QVariantList>>();
    promise->start();
    QFuture<QVariantList> resultFuture = promise->future();

    auto* watcher = new QFutureWatcher<QList<LLMQore::Mcp::ResourceInfo>>(this);
    QPointer<AiMcpClient> self(this);
    connect(watcher, &QFutureWatcherBase::finished, this, [self, watcher, promise]() {
        watcher->deleteLater();
        if (!self) {
            rejectPromise(promise, QStringLiteral("McpClient was destroyed"));
            return;
        }
        try {
            const QList<LLMQore::Mcp::ResourceInfo> resources = watcher->result();
            QList<AiMcpListModel::Item> items;
            QVariantList jsList;
            items.reserve(resources.size());
            jsList.reserve(resources.size());
            for (const LLMQore::Mcp::ResourceInfo& r : resources) {
                items.append(AiMcpListModel::Item{
                    .name = r.name,
                    .title = r.title,
                    .description = r.description,
                    .uri = r.uri,
                    .mimeType = r.mimeType,
                    .schema = {},
                });
                jsList.append(QVariantMap{
                    {QStringLiteral("uri"), r.uri},
                    {QStringLiteral("name"), r.name},
                    {QStringLiteral("title"), r.title.isEmpty() ? r.name : r.title},
                    {QStringLiteral("description"), r.description},
                    {QStringLiteral("mimeType"), r.mimeType},
                });
            }
            self->m_resourcesModel->setItems(std::move(items));
            emit self->resourcesUpdated();
            promise->addResult(std::move(jsList));
            promise->finish();
        } catch (const std::exception& ex) {
            self->setLastError(QString::fromUtf8(ex.what()));
            emit self->errorOccurred(self->m_lastError);
            rejectPromise(promise, self->m_lastError);
        } catch (...) {
            rejectPromise(promise, QStringLiteral("Failed to list MCP resources"));
        }
    });
    watcher->setFuture(m_client->listResources());
    return QmlPromise::tryFromFuture(this, std::move(resultFuture));
}

QJSValue AiMcpClient::refreshPrompts() {
    if (!m_client || !m_client->isInitialized()) {
        return QmlPromise::tryRejected(this, QStringLiteral("McpClient is not connected"));
    }
    auto promise = std::make_shared<QPromise<QVariantList>>();
    promise->start();
    QFuture<QVariantList> resultFuture = promise->future();

    auto* watcher = new QFutureWatcher<QList<LLMQore::Mcp::PromptInfo>>(this);
    QPointer<AiMcpClient> self(this);
    connect(watcher, &QFutureWatcherBase::finished, this, [self, watcher, promise]() {
        watcher->deleteLater();
        if (!self) {
            rejectPromise(promise, QStringLiteral("McpClient was destroyed"));
            return;
        }
        try {
            const QList<LLMQore::Mcp::PromptInfo> prompts = watcher->result();
            QList<AiMcpListModel::Item> items;
            QVariantList jsList;
            items.reserve(prompts.size());
            jsList.reserve(prompts.size());
            for (const LLMQore::Mcp::PromptInfo& p : prompts) {
                items.append(AiMcpListModel::Item{
                    .name = p.name,
                    .title = p.title,
                    .description = p.description,
                    .uri = {},
                    .mimeType = {},
                    .schema = {},
                });
                jsList.append(QVariantMap{
                    {QStringLiteral("name"), p.name},
                    {QStringLiteral("title"), p.title.isEmpty() ? p.name : p.title},
                    {QStringLiteral("description"), p.description},
                });
            }
            self->m_promptsModel->setItems(std::move(items));
            emit self->promptsUpdated();
            promise->addResult(std::move(jsList));
            promise->finish();
        } catch (const std::exception& ex) {
            self->setLastError(QString::fromUtf8(ex.what()));
            emit self->errorOccurred(self->m_lastError);
            rejectPromise(promise, self->m_lastError);
        } catch (...) {
            rejectPromise(promise, QStringLiteral("Failed to list MCP prompts"));
        }
    });
    watcher->setFuture(m_client->listPrompts());
    return QmlPromise::tryFromFuture(this, std::move(resultFuture));
}

QJSValue AiMcpClient::callTool(const QString& name, const QVariantMap& arguments) {
    const QString callId = QUuid::createUuid().toString(QUuid::WithoutBraces);
    if (!m_client || !m_client->isInitialized()) {
        const QString err = QStringLiteral("McpClient is not connected");
        setLastError(err);
        emit toolCallCompleted(callId, err, true, {});
        return QmlPromise::tryRejected(this, err);
    }

    auto promise = std::make_shared<QPromise<QVariantMap>>();
    promise->start();
    QFuture<QVariantMap> resultFuture = promise->future();

    auto* watcher = new QFutureWatcher<LLMQore::ToolResult>(this);
    QPointer<AiMcpClient> self(this);
    connect(watcher, &QFutureWatcherBase::finished, this, [self, watcher, callId, promise]() {
        watcher->deleteLater();
        if (!self) {
            rejectPromise(promise, QStringLiteral("McpClient was destroyed"));
            return;
        }
        try {
            const LLMQore::ToolResult result = watcher->result();
            const QString text = result.asText();
            const QVariantMap structured = result.structuredContent.toVariantMap();
            emit self->toolCallCompleted(callId, text, result.isError, structured);
            promise->addResult(QVariantMap{
                {QStringLiteral("callId"), callId},
                {QStringLiteral("text"), text},
                {QStringLiteral("isError"), result.isError},
                {QStringLiteral("structured"), structured},
            });
            promise->finish();
        } catch (const std::exception& ex) {
            const QString err = QString::fromUtf8(ex.what());
            self->setLastError(err);
            emit self->toolCallCompleted(callId, err, true, {});
            rejectPromise(promise, err);
        } catch (...) {
            const QString err = QStringLiteral("MCP tool call failed");
            self->setLastError(err);
            emit self->toolCallCompleted(callId, err, true, {});
            rejectPromise(promise, err);
        }
    });
    watcher->setFuture(m_client->callTool(name, QJsonObject::fromVariantMap(arguments)));
    return QmlPromise::tryFromFuture(this, std::move(resultFuture));
}

QJSValue AiMcpClient::readResource(const QString& uri) {
    if (!m_client || !m_client->isInitialized()) {
        return QmlPromise::tryRejected(this, QStringLiteral("McpClient is not connected"));
    }

    auto promise = std::make_shared<QPromise<QVariantMap>>();
    promise->start();
    QFuture<QVariantMap> resultFuture = promise->future();

    auto* watcher = new QFutureWatcher<LLMQore::Mcp::ResourceContents>(this);
    QPointer<AiMcpClient> self(this);
    connect(watcher, &QFutureWatcherBase::finished, this, [self, watcher, uri, promise]() {
        watcher->deleteLater();
        if (!self) {
            rejectPromise(promise, QStringLiteral("McpClient was destroyed"));
            return;
        }
        try {
            const LLMQore::Mcp::ResourceContents contents = watcher->result();
            const QString resolvedUri = contents.uri.isEmpty() ? uri : contents.uri;
            emit self->resourceRead(resolvedUri, contents.text, contents.mimeType);
            promise->addResult(QVariantMap{
                {QStringLiteral("uri"), resolvedUri},
                {QStringLiteral("text"), contents.text},
                {QStringLiteral("mimeType"), contents.mimeType},
            });
            promise->finish();
        } catch (const std::exception& ex) {
            self->setLastError(QString::fromUtf8(ex.what()));
            emit self->errorOccurred(self->m_lastError);
            rejectPromise(promise, self->m_lastError);
        } catch (...) {
            rejectPromise(promise, QStringLiteral("Failed to read MCP resource"));
        }
    });
    watcher->setFuture(m_client->readResource(uri));
    return QmlPromise::tryFromFuture(this, std::move(resultFuture));
}

LLMQore::Mcp::McpClient* AiMcpClient::rawClient() const {
    return m_client.data();
}

void AiMcpClient::setState(Ai::ConnectionState state) {
    if (m_state == state) return;
    const bool wasConnected = isConnected();
    m_state = state;
    emit stateChanged();
    if (wasConnected != isConnected()) emit connectedChanged();
}

void AiMcpClient::setLastError(const QString& error) {
    if (m_lastError == error) return;
    m_lastError = error;
    emit lastErrorChanged();
}

void AiMcpClient::teardownClient() {
    if (m_client) {
        m_client->shutdown();
        delete m_client.data();
        m_client.clear();
    }
    if (m_rpcTransport) {
        delete m_rpcTransport.data();
        m_rpcTransport.clear();
    }
    m_toolsModel->clear();
    m_resourcesModel->clear();
    m_promptsModel->clear();
}

} // namespace qmltui::ai
