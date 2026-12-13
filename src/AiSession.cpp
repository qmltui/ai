#include "AiSession.h"
#include "AiMcpClient.h"

#include <LLMQore/BaseClient.hpp>
#include <LLMQore/BaseTool.hpp>
#include <LLMQore/Conversation.hpp>
#include <LLMQore/FutureUtils.hpp>
#include <LLMQore/McpClient.hpp>
#include <LLMQore/ToolsManager.hpp>
#include <QJsonDocument>
#include <QJsonObject>
#include <QmlPromise/QmlPromise>
#include <algorithm>

namespace qmltui::ai {

struct AiSession::Impl {
    LLMQore::Conversation conversation;
};

AiSession::AiSession(QObject* parent)
    : QObject(parent), m_messages(new AiMessageModel(this)), m_impl(std::make_unique<Impl>()) {}

AiSession::~AiSession() {
    clearPendingApprovals();
    disconnectClientSignals();
}

void AiSession::setProvider(AiProvider* provider) {
    if (m_provider == provider) return;

    for (const QMetaObject::Connection& conn : std::as_const(m_providerConnections))
        disconnect(conn);
    m_providerConnections.clear();
    disconnectClientSignals();

    m_provider = provider;
    if (m_provider) {
        m_providerConnections.append(
            connect(m_provider, &AiProvider::clientChanged, this, [this]() { attachToClient(); }));
    }
    emit providerChanged();
    if (m_provider && m_provider->rawClient()) attachToClient();
}

void AiSession::setSystemPrompt(const QString& prompt) {
    if (m_systemPrompt == prompt) return;
    m_systemPrompt = prompt;
    emit systemPromptChanged();
}

void AiSession::setApproveMcpTools(bool approve) {
    if (m_approveMcpTools == approve) return;
    m_approveMcpTools = approve;
    emit approveMcpToolsChanged();
}

AiApprovalRequest* AiSession::pendingApproval() const {
    return m_approvalQueue.isEmpty() ? nullptr : m_approvalQueue.head().data();
}

QQmlListProperty<QObject> AiSession::resources() {
    return QQmlListProperty<QObject>(this, this, &AiSession::appendResource,
                                     &AiSession::resourceCount, &AiSession::resourceAt,
                                     &AiSession::clearResources);
}

void AiSession::appendResource(QQmlListProperty<QObject>* list, QObject* obj) {
    auto* self = static_cast<AiSession*>(list->data);
    if (!self || !obj) return;
    self->m_resources.append(obj);
    if (auto* tool = qobject_cast<AiTool*>(obj)) {
        self->addTool(tool);
    } else if (auto* mcp = qobject_cast<AiMcpClient*>(obj)) {
        self->addMcpClient(mcp);
    }
}

qsizetype AiSession::resourceCount(QQmlListProperty<QObject>* list) {
    auto* self = static_cast<AiSession*>(list->data);
    return self ? self->m_resources.size() : 0;
}

QObject* AiSession::resourceAt(QQmlListProperty<QObject>* list, qsizetype index) {
    auto* self = static_cast<AiSession*>(list->data);
    if (!self || index < 0 || index >= self->m_resources.size()) return nullptr;
    return self->m_resources.at(index);
}

void AiSession::clearResources(QQmlListProperty<QObject>* list) {
    auto* self = static_cast<AiSession*>(list->data);
    if (!self) return;
    self->m_resources.clear();
}

QVariantList AiSession::mcpClients() const {
    QVariantList result;
    for (const QPointer<AiMcpClient>& client : m_mcpClients) {
        if (client) result.append(QVariant::fromValue(client.data()));
    }
    return result;
}

void AiSession::setMcpClients(const QVariantList& clients) {
    m_mcpClients.clear();
    for (const QVariant& item : clients) {
        if (auto* mcp = qobject_cast<AiMcpClient*>(item.value<QObject*>())) {
            addMcpClient(mcp);
        }
    }
    emit mcpClientsChanged();
}

void AiSession::addTool(AiTool* tool) {
    if (!tool) return;
    for (const QPointer<AiTool>& existing : m_tools) {
        if (existing == tool) return;
    }
    m_tools.append(tool);
    connect(tool, &QObject::destroyed, this, [this, tool]() {
        m_tools.removeAll(tool);
        if (m_connectedClient && m_connectedClient->hasTools()) syncToolsToClient();
    });
    if (m_connectedClient) syncToolsToClient();
}

void AiSession::removeTool(AiTool* tool) {
    if (!tool) return;
    if (m_tools.removeAll(tool) > 0 && m_connectedClient && m_connectedClient->hasTools()) {
        m_connectedClient->tools()->removeTool(tool->name());
    }
}

void AiSession::addMcpClient(AiMcpClient* client) {
    if (!client) return;
    for (const QPointer<AiMcpClient>& existing : m_mcpClients) {
        if (existing == client) return;
    }
    m_mcpClients.append(client);
    connect(client, &AiMcpClient::connectedChanged, this, [this, client]() {
        if (m_connectedClient) syncMcpClient(client);
    });
    connect(client, &QObject::destroyed, this, [this, client]() {
        m_mcpClients.removeAll(client);
        emit mcpClientsChanged();
    });
    if (m_connectedClient) syncMcpClient(client);
    emit mcpClientsChanged();
}

void AiSession::removeMcpClient(AiMcpClient* client) {
    if (!client) return;
    if (m_mcpClients.removeAll(client) > 0) {
        if (m_connectedClient && m_connectedClient->hasTools() && client->rawClient()) {
            m_connectedClient->tools()->removeMcpClient(client->rawClient());
        }
        emit mcpClientsChanged();
    }
}

void AiSession::registerCppTool(LLMQore::BaseTool* tool) {
    if (!tool) return;
    if (m_cppTools.contains(tool)) return;
    m_cppTools.append(tool);
    m_cppToolGuards.append(tool);
    connect(tool, &QObject::destroyed, this, [this, tool]() {
        m_cppTools.removeAll(tool);
        m_cppToolGuards.removeAll(tool);
    });
    if (m_connectedClient) syncToolsToClient();
}

void AiSession::unregisterCppTool(const QString& toolId) {
    for (int i = m_cppTools.size() - 1; i >= 0; --i) {
        if (m_cppTools.at(i) && m_cppTools.at(i)->id() == toolId) {
            m_cppTools.removeAt(i);
            m_cppToolGuards.removeAt(i);
        }
    }
    if (m_connectedClient && m_connectedClient->hasTools()) {
        m_connectedClient->tools()->removeTool(toolId);
    }
}

void AiSession::setSystemPromptSection(const QString& key, const QString& text) {
    if (text.isEmpty()) {
        m_promptSections.remove(key);
    } else {
        m_promptSections.insert(key, text);
    }
}

void AiSession::removeSystemPromptSection(const QString& key) {
    m_promptSections.remove(key);
}

QString AiSession::composedSystemPrompt() const {
    QStringList parts;
    if (!m_systemPrompt.trimmed().isEmpty()) parts.append(m_systemPrompt.trimmed());
    for (auto it = m_promptSections.constBegin(); it != m_promptSections.constEnd(); ++it) {
        if (!it.value().trimmed().isEmpty()) parts.append(it.value().trimmed());
    }
    return parts.join(QStringLiteral("\n\n"));
}

void AiSession::send(const QString& prompt) {
    const QString trimmed = prompt.trimmed();
    if (trimmed.isEmpty()) return;

    if (m_busy) {
        setLastError(QStringLiteral("Session is already processing a request"));
        emit errorOccurred(m_lastError);
        return;
    }

    if (!m_provider) {
        setLastError(QStringLiteral("No AiProvider assigned to AiSession"));
        emit errorOccurred(m_lastError);
        return;
    }

    LLMQore::BaseClient* client = m_provider->ensureClient();
    if (!client) {
        setLastError(QStringLiteral("AiProvider failed to initialize an LLM client"));
        emit errorOccurred(m_lastError);
        return;
    }

    if (m_connectedClient != client) attachToClient();
    syncToolsToClient();

    setLastError({});
    setStreamingText({});
    setStreamingThinking({});
    m_streamedCharCount = 0;
    m_turnTimer.restart();

    m_impl->conversation.setSystem(composedSystemPrompt());
    m_impl->conversation.addUser(trimmed);

    m_messages->appendMessage(Ai::User, trimmed, Ai::Complete);
    m_activeAssistantRow = m_messages->appendMessage(Ai::Assistant, {}, Ai::Streaming);
    setBusy(true);

    const QJsonObject extra = QJsonObject::fromVariantMap(m_provider->extraParams());
    m_activeRequestId = client->ask(m_impl->conversation, extra, LLMQore::RequestMode::Streaming);
}

QJSValue AiSession::askOnce(const QString& prompt) {
    const QString trimmed = prompt.trimmed();
    if (trimmed.isEmpty()) {
        return QmlPromise::tryRejected(this, QStringLiteral("Prompt must not be empty"));
    }
    if (!m_provider) {
        return QmlPromise::tryRejected(this, QStringLiteral("No AiProvider assigned to AiSession"));
    }
    LLMQore::BaseClient* client = m_provider->ensureClient();
    if (!client) {
        return QmlPromise::tryRejected(
            this, QStringLiteral("AiProvider failed to initialize an LLM client"));
    }

    if (m_connectedClient != client) attachToClient();
    syncToolsToClient();

    LLMQore::Conversation conv;
    conv.setSystem(composedSystemPrompt());
    conv.addUser(trimmed);
    const QJsonObject extra = QJsonObject::fromVariantMap(m_provider->extraParams());

    return QmlPromise::tryFromFuture(
        this, client->askOnce(conv, extra, LLMQore::RequestMode::Streaming),
        [](const LLMQore::CompletionInfo& info) {
            QVariantMap out;
            out.insert(QStringLiteral("text"), info.fullText);
            out.insert(QStringLiteral("model"), info.model);
            out.insert(QStringLiteral("stopReason"), info.stopReason);
            if (info.usage.has_value() && info.usage->isValid()) {
                out.insert(QStringLiteral("promptTokens"), info.usage->promptTokens);
                out.insert(QStringLiteral("completionTokens"), info.usage->completionTokens);
                out.insert(QStringLiteral("reasoningTokens"), info.usage->reasoningTokens);
                out.insert(QStringLiteral("totalTokens"), info.usage->totalTokens());
            }
            return out;
        });
}

void AiSession::cancel() {
    if (!m_busy) return;
    clearPendingApprovals();
    if (m_connectedClient && !m_activeRequestId.isEmpty()) {
        m_connectedClient->cancelRequest(m_activeRequestId);
    }
    if (m_activeAssistantRow >= 0) {
        m_messages->finalizeMessage(m_activeAssistantRow, Ai::Cancelled);
    }
    m_activeRequestId.clear();
    m_activeAssistantRow = -1;
    setBusy(false);
}

void AiSession::clear() {
    if (m_busy) cancel();
    clearPendingApprovals();
    m_impl->conversation.clear();
    m_messages->clear();
    m_sessionApprovedTools.clear();
    setStreamingText({});
    setStreamingThinking({});
    setLastError({});
    if (!m_lastStopReason.isEmpty()) {
        m_lastStopReason.clear();
        emit lastStopReasonChanged();
    }
    if (m_promptTokens != 0 || m_completionTokens != 0 || m_reasoningTokens != 0) {
        m_promptTokens = 0;
        m_completionTokens = 0;
        m_reasoningTokens = 0;
        emit usageChanged();
    }
    if (!qFuzzyIsNull(m_tokensPerSecond)) {
        m_tokensPerSecond = 0.0;
        emit tokensPerSecondChanged();
    }
}

void AiSession::resetSessionApprovals() {
    m_sessionApprovedTools.clear();
}

QString AiSession::exportConversationJson() const {
    return QString::fromUtf8(
        QJsonDocument(m_impl->conversation.toJson()).toJson(QJsonDocument::Indented));
}

bool AiSession::importConversationJson(const QString& json) {
    QJsonParseError err;
    const QJsonDocument doc = QJsonDocument::fromJson(json.toUtf8(), &err);
    if (err.error != QJsonParseError::NoError || !doc.isObject()) return false;

    clear();
    m_impl->conversation = LLMQore::Conversation::fromJson(doc.object());
    if (!m_impl->conversation.system().isEmpty()) {
        setSystemPrompt(m_impl->conversation.system());
    }
    for (const LLMQore::Turn& turn : m_impl->conversation.turns()) {
        Ai::MessageRole role = Ai::User;
        if (turn.role == LLMQore::TurnRole::Assistant)
            role = Ai::Assistant;
        else if (turn.role == LLMQore::TurnRole::Tool)
            role = Ai::Tool;

        const QString text = turn.text();
        if (!text.isEmpty() || role != Ai::Tool) {
            m_messages->appendMessage(role, text, Ai::Complete);
        }
    }
    return true;
}

void AiSession::attachToClient() {
    disconnectClientSignals();
    if (!m_provider) return;

    LLMQore::BaseClient* client = m_provider->rawClient();
    if (!client) return;
    m_connectedClient = client;

    m_clientConnections.append(
        connect(client, &LLMQore::BaseClient::chunkReceived, this,
                [this](const LLMQore::RequestID& id, const QString& chunk) {
                    if (id != m_activeRequestId || chunk.isEmpty()) return;
                    if (m_activeAssistantRow >= 0)
                        m_messages->appendText(m_activeAssistantRow, chunk);
                    setStreamingText(m_streamingText + chunk);
                    m_streamedCharCount += static_cast<int>(chunk.size());
                    const qint64 elapsedMs = std::max<qint64>(1, m_turnTimer.elapsed());
                    const qreal approxTokens = static_cast<qreal>(m_streamedCharCount) / 4.0;
                    m_tokensPerSecond = (approxTokens * 1000.0) / static_cast<qreal>(elapsedMs);
                    emit tokensPerSecondChanged();
                    emit chunkReceived(chunk);
                }));

    m_clientConnections.append(connect(
        client, &LLMQore::BaseClient::thinkingBlockReceived, this,
        [this](const LLMQore::RequestID& id, const QString& thinking, const QString&) {
            if (id != m_activeRequestId || thinking.isEmpty()) return;
            if (m_activeAssistantRow >= 0)
                m_messages->appendThinking(m_activeAssistantRow, thinking);
            const QString combined = m_streamingThinking.isEmpty()
                                         ? thinking
                                         : (m_streamingThinking + QLatin1Char('\n') + thinking);
            setStreamingThinking(combined);
            emit thinkingReceived(thinking);
        }));

    m_clientConnections.append(connect(
        client, &LLMQore::BaseClient::toolStarted, this,
        [this](const LLMQore::RequestID& id, const QString& toolId, const QString& toolName,
               const QJsonObject& arguments) {
            if (id != m_activeRequestId) return;
            const QVariantMap argMap = arguments.toVariantMap();
            if (m_activeAssistantRow >= 0) {
                m_messages->upsertToolCall(m_activeAssistantRow, toolId, toolName, argMap, true);
            }
            emit toolCallStarted(toolId, toolName, argMap);
        }));

    m_clientConnections.append(connect(
        client, &LLMQore::BaseClient::toolResultReady, this,
        [this](const LLMQore::RequestID& id, const QString& toolId, const QString& toolName,
               const QString& result) {
            if (id != m_activeRequestId) return;
            const bool isError = result.startsWith(QStringLiteral("Error"), Qt::CaseInsensitive);
            if (m_activeAssistantRow >= 0) {
                m_messages->upsertToolCall(m_activeAssistantRow, toolId, toolName, {}, false,
                                           result, isError);
            }
            emit toolCallFinished(toolId, toolName, result);
        }));

    m_clientConnections.append(connect(
        client, &LLMQore::BaseClient::requestFinalized, this,
        [this](const LLMQore::RequestID& id, const LLMQore::CompletionInfo& info) {
            if (id != m_activeRequestId) return;

            m_impl->conversation = info.conversation;

            int promptTok = 0;
            int compTok = 0;
            int reasonTok = 0;
            if (info.usage.has_value() && info.usage->isValid()) {
                promptTok = info.usage->promptTokens;
                compTok = info.usage->completionTokens;
                reasonTok = info.usage->reasoningTokens;
                m_promptTokens += promptTok;
                m_completionTokens += compTok;
                m_reasoningTokens += reasonTok;
                emit usageChanged();

                const qint64 elapsedMs = std::max<qint64>(1, m_turnTimer.elapsed());
                if (compTok > 0) {
                    m_tokensPerSecond =
                        (static_cast<qreal>(compTok) * 1000.0) / static_cast<qreal>(elapsedMs);
                    emit tokensPerSecondChanged();
                }
            }

            if (m_lastStopReason != info.stopReason) {
                m_lastStopReason = info.stopReason;
                emit lastStopReasonChanged();
            }

            if (m_activeAssistantRow >= 0) {
                if (!info.fullText.isEmpty() && m_streamingText.isEmpty()) {
                    m_messages->setText(m_activeAssistantRow, info.fullText);
                    setStreamingText(info.fullText);
                }
                m_messages->finalizeMessage(m_activeAssistantRow, Ai::Complete, {}, promptTok,
                                            compTok, reasonTok);
            }

            const QString finalText = !info.fullText.isEmpty() ? info.fullText : m_streamingText;
            m_activeRequestId.clear();
            m_activeAssistantRow = -1;
            setBusy(false);
            emit turnCompleted(finalText);
        }));

    m_clientConnections.append(connect(client, &LLMQore::BaseClient::requestFailed, this,
                                       [this](const LLMQore::RequestID& id, const QString& error) {
                                           if (id != m_activeRequestId) return;
                                           if (m_activeAssistantRow >= 0) {
                                               m_messages->finalizeMessage(m_activeAssistantRow,
                                                                           Ai::Failed, error);
                                           }
                                           m_activeRequestId.clear();
                                           m_activeAssistantRow = -1;
                                           clearPendingApprovals();
                                           setLastError(error);
                                           setBusy(false);
                                           emit errorOccurred(error);
                                       }));

    syncToolsToClient();
}

void AiSession::disconnectClientSignals() {
    for (const QMetaObject::Connection& conn : std::as_const(m_clientConnections))
        disconnect(conn);
    m_clientConnections.clear();
    m_connectedClient.clear();
}

void AiSession::syncToolsToClient() {
    if (!m_connectedClient) return;

    const bool anyTools = !m_tools.isEmpty() || !m_cppTools.isEmpty() || !m_mcpClients.isEmpty();
    if (!anyTools && !m_connectedClient->hasTools()) return;

    LLMQore::ToolsManager* manager = m_connectedClient->tools();

    for (const QPointer<AiTool>& tool : m_tools) {
        if (!tool || tool->name().isEmpty()) continue;
        LLMQore::BaseTool* bridge = tool->bridgeTool();
        if (manager->tool(bridge->id()) != bridge) manager->addTool(bridge);
    }

    for (int i = 0; i < m_cppTools.size(); ++i) {
        if (!m_cppToolGuards.at(i) || !m_cppTools.at(i)) continue;
        LLMQore::BaseTool* cppTool = m_cppTools.at(i);
        if (manager->tool(cppTool->id()) != cppTool) manager->addTool(cppTool);
    }

    for (const QPointer<AiMcpClient>& mcp : m_mcpClients) {
        if (mcp) syncMcpClient(mcp.data());
    }

    QPointer<AiSession> self(this);
    manager->setExecutionGate([self](const QString& requestId, const QString& toolId,
                                     const QString& toolName,
                                     const QJsonObject& input) -> QFuture<bool> {
        if (!self) return LLMQore::readyFuture(false);
        if (self->m_sessionApprovedTools.contains(toolName)) return LLMQore::readyFuture(true);

        // Check declarative AiTools.
        for (const QPointer<AiTool>& tool : self->m_tools) {
            if (tool && tool->name() == toolName) {
                if (!tool->requiresApproval()) return LLMQore::readyFuture(true);
                const QString display =
                    tool->displayName().isEmpty() ? toolName : tool->displayName();
                auto* req = new AiApprovalRequest(requestId, toolId, toolName, display,
                                                  input.toVariantMap(), tool->safety(), self);
                const QFuture<bool> fut = req->future();
                const bool wasEmpty = self->m_approvalQueue.isEmpty();
                self->m_approvalQueue.enqueue(req);
                QObject::connect(req, &AiApprovalRequest::sessionApprovalRequested, self,
                                 [self](const QString& name) {
                                     if (self) self->m_sessionApprovedTools.insert(name);
                                 });
                QObject::connect(req, &AiApprovalRequest::decided, self, [self, req]() {
                    if (!self) return;
                    self->m_approvalQueue.removeAll(req);
                    req->deleteLater();
                    self->advanceApprovalQueue();
                });
                if (wasEmpty) {
                    emit self->pendingApprovalChanged();
                    emit self->approvalRequested(req);
                }
                return fut;
            }
        }

        // Check C++ tools (e.g. ArtifactGenerator's ReadOnly tools).
        for (int i = 0; i < self->m_cppTools.size(); ++i) {
            if (self->m_cppToolGuards.at(i) && self->m_cppTools.at(i) &&
                self->m_cppTools.at(i)->id() == toolName) {
                if (self->m_cppTools.at(i)->safety() == LLMQore::ToolSafety::ReadOnly) {
                    return LLMQore::readyFuture(true);
                }
                auto* req = new AiApprovalRequest(requestId, toolId, toolName,
                                                  self->m_cppTools.at(i)->displayName(),
                                                  input.toVariantMap(), Ai::Mutating, self);
                const QFuture<bool> fut = req->future();
                const bool wasEmpty = self->m_approvalQueue.isEmpty();
                self->m_approvalQueue.enqueue(req);
                QObject::connect(req, &AiApprovalRequest::sessionApprovalRequested, self,
                                 [self](const QString& name) {
                                     if (self) self->m_sessionApprovedTools.insert(name);
                                 });
                QObject::connect(req, &AiApprovalRequest::decided, self, [self, req]() {
                    if (!self) return;
                    self->m_approvalQueue.removeAll(req);
                    req->deleteLater();
                    self->advanceApprovalQueue();
                });
                if (wasEmpty) {
                    emit self->pendingApprovalChanged();
                    emit self->approvalRequested(req);
                }
                return fut;
            }
        }

        // Remote MCP tool fallback.
        if (!self->m_approveMcpTools) return LLMQore::readyFuture(true);
        auto* req = new AiApprovalRequest(requestId, toolId, toolName, toolName,
                                          input.toVariantMap(), Ai::Mutating, self);
        const QFuture<bool> fut = req->future();
        const bool wasEmpty = self->m_approvalQueue.isEmpty();
        self->m_approvalQueue.enqueue(req);
        QObject::connect(req, &AiApprovalRequest::sessionApprovalRequested, self,
                         [self](const QString& name) {
                             if (self) self->m_sessionApprovedTools.insert(name);
                         });
        QObject::connect(req, &AiApprovalRequest::decided, self, [self, req]() {
            if (!self) return;
            self->m_approvalQueue.removeAll(req);
            req->deleteLater();
            self->advanceApprovalQueue();
        });
        if (wasEmpty) {
            emit self->pendingApprovalChanged();
            emit self->approvalRequested(req);
        }
        return fut;
    });
}

void AiSession::syncMcpClient(AiMcpClient* mcpClient) {
    if (!m_connectedClient || !mcpClient) return;
    LLMQore::Mcp::McpClient* raw = mcpClient->rawClient();
    if (!raw) return;
    m_connectedClient->tools()->addMcpClient(raw, mcpClient->name(), false);
}

void AiSession::setBusy(bool busy) {
    if (m_busy == busy) return;
    m_busy = busy;
    emit busyChanged();
}

void AiSession::setLastError(const QString& error) {
    if (m_lastError == error) return;
    m_lastError = error;
    emit lastErrorChanged();
}

void AiSession::setStreamingText(const QString& text) {
    if (m_streamingText == text) return;
    m_streamingText = text;
    emit streamingTextChanged();
}

void AiSession::setStreamingThinking(const QString& thinking) {
    if (m_streamingThinking == thinking) return;
    m_streamingThinking = thinking;
    emit streamingThinkingChanged();
}

void AiSession::clearPendingApprovals() {
    if (m_approvalQueue.isEmpty()) return;
    const auto pending = std::exchange(m_approvalQueue, {});
    for (const QPointer<AiApprovalRequest>& req : pending) {
        if (req && !req->isResolved()) req->deny(QStringLiteral("Cancelled"));
        if (req) req->deleteLater();
    }
    emit pendingApprovalChanged();
}

void AiSession::advanceApprovalQueue() {
    while (!m_approvalQueue.isEmpty() && !m_approvalQueue.head())
        m_approvalQueue.dequeue();
    emit pendingApprovalChanged();
    if (!m_approvalQueue.isEmpty() && m_approvalQueue.head()) {
        emit approvalRequested(m_approvalQueue.head().data());
    }
}

} // namespace qmltui::ai
