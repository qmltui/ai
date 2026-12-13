#pragma once

#include "AiApprovalRequest.h"
#include "AiMcpClient.h"
#include "AiMessageModel.h"
#include "AiProvider.h"
#include "AiTool.h"
#include "AiTypes.h"

#include <QElapsedTimer>
#include <QJSValue>
#include <QList>
#include <QMap>
#include <QMetaObject>
#include <QObject>
#include <QPointer>
#include <QQmlListProperty>
#include <QQueue>
#include <QSet>
#include <QString>
#include <QVariantList>
#include <QVariantMap>
#include <QtQml/qqmlregistration.h>
#include <memory>

namespace LLMQore {
class BaseClient;
class BaseTool;
} // namespace LLMQore

namespace qmltui::ai {

class AiMcpClient;

// Orchestrates streaming multi-turn LLMQore conversations, declarative AiTools,
// attached MCP clients, and interactive ExecutionGate approval workflows.
class AiSession : public QObject {
    Q_OBJECT
    QML_ELEMENT

    Q_PROPERTY(
        qmltui::ai::AiProvider* provider READ provider WRITE setProvider NOTIFY providerChanged)
    Q_PROPERTY(
        QString systemPrompt READ systemPrompt WRITE setSystemPrompt NOTIFY systemPromptChanged)
    Q_PROPERTY(bool approveMcpTools READ approveMcpTools WRITE setApproveMcpTools NOTIFY
                   approveMcpToolsChanged)
    Q_PROPERTY(qmltui::ai::AiMessageModel* messages READ messages CONSTANT)
    Q_PROPERTY(bool busy READ isBusy NOTIFY busyChanged)
    Q_PROPERTY(QString streamingText READ streamingText NOTIFY streamingTextChanged)
    Q_PROPERTY(QString streamingThinking READ streamingThinking NOTIFY streamingThinkingChanged)
    Q_PROPERTY(qmltui::ai::AiApprovalRequest* pendingApproval READ pendingApproval NOTIFY
                   pendingApprovalChanged)
    Q_PROPERTY(QString lastError READ lastError NOTIFY lastErrorChanged)
    Q_PROPERTY(QString lastStopReason READ lastStopReason NOTIFY lastStopReasonChanged)
    Q_PROPERTY(int promptTokens READ promptTokens NOTIFY usageChanged)
    Q_PROPERTY(int completionTokens READ completionTokens NOTIFY usageChanged)
    Q_PROPERTY(int reasoningTokens READ reasoningTokens NOTIFY usageChanged)
    Q_PROPERTY(int totalTokens READ totalTokens NOTIFY usageChanged)
    Q_PROPERTY(qreal tokensPerSecond READ tokensPerSecond NOTIFY tokensPerSecondChanged)
    Q_PROPERTY(QQmlListProperty<QObject> resources READ resources)
    Q_PROPERTY(QVariantList mcpClients READ mcpClients WRITE setMcpClients NOTIFY mcpClientsChanged)
    Q_CLASSINFO("DefaultProperty", "resources")

public:
    explicit AiSession(QObject* parent = nullptr);
    ~AiSession() override;

    AiProvider* provider() const { return m_provider.data(); }
    void setProvider(AiProvider* provider);

    QString systemPrompt() const { return m_systemPrompt; }
    void setSystemPrompt(const QString& prompt);

    bool approveMcpTools() const { return m_approveMcpTools; }
    void setApproveMcpTools(bool approve);

    AiMessageModel* messages() const { return m_messages; }
    bool isBusy() const { return m_busy; }
    QString streamingText() const { return m_streamingText; }
    QString streamingThinking() const { return m_streamingThinking; }
    AiApprovalRequest* pendingApproval() const;
    QString lastError() const { return m_lastError; }
    QString lastStopReason() const { return m_lastStopReason; }

    int promptTokens() const { return m_promptTokens; }
    int completionTokens() const { return m_completionTokens; }
    int reasoningTokens() const { return m_reasoningTokens; }
    int totalTokens() const { return m_promptTokens + m_completionTokens; }
    qreal tokensPerSecond() const { return m_tokensPerSecond; }

    QQmlListProperty<QObject> resources();

    QVariantList mcpClients() const;
    void setMcpClients(const QVariantList& clients);

    Q_INVOKABLE void addTool(qmltui::ai::AiTool* tool);
    Q_INVOKABLE void removeTool(qmltui::ai::AiTool* tool);
    Q_INVOKABLE void addMcpClient(qmltui::ai::AiMcpClient* client);
    Q_INVOKABLE void removeMcpClient(qmltui::ai::AiMcpClient* client);

    Q_INVOKABLE void send(const QString& prompt);
    Q_INVOKABLE QJSValue askOnce(const QString& prompt);
    Q_INVOKABLE void cancel();
    Q_INVOKABLE void clear();
    Q_INVOKABLE void resetSessionApprovals();
    Q_INVOKABLE QString exportConversationJson() const;
    Q_INVOKABLE bool importConversationJson(const QString& json);

    // C++ extension hooks (used by ArtifactGenerator and custom host C++ bridges).
    void registerCppTool(LLMQore::BaseTool* tool);
    void unregisterCppTool(const QString& toolId);
    void setSystemPromptSection(const QString& key, const QString& text);
    void removeSystemPromptSection(const QString& key);
    QString composedSystemPrompt() const;

signals:
    void providerChanged();
    void systemPromptChanged();
    void approveMcpToolsChanged();
    void busyChanged();
    void streamingTextChanged();
    void streamingThinkingChanged();
    void pendingApprovalChanged();
    void lastErrorChanged();
    void lastStopReasonChanged();
    void usageChanged();
    void tokensPerSecondChanged();
    void mcpClientsChanged();

    void chunkReceived(const QString& chunk);
    void thinkingReceived(const QString& thinking);
    void toolCallStarted(const QString& toolId, const QString& toolName,
                         const QVariantMap& arguments);
    void toolCallFinished(const QString& toolId, const QString& toolName, const QString& result);
    void approvalRequested(qmltui::ai::AiApprovalRequest* request);
    void turnCompleted(const QString& fullText);
    void errorOccurred(const QString& error);

private:
    struct Impl;

    static void appendResource(QQmlListProperty<QObject>* list, QObject* obj);
    static qsizetype resourceCount(QQmlListProperty<QObject>* list);
    static QObject* resourceAt(QQmlListProperty<QObject>* list, qsizetype index);
    static void clearResources(QQmlListProperty<QObject>* list);

    void attachToClient();
    void disconnectClientSignals();
    void syncToolsToClient();
    void syncMcpClient(AiMcpClient* mcpClient);
    void setBusy(bool busy);
    void setLastError(const QString& error);
    void setStreamingText(const QString& text);
    void setStreamingThinking(const QString& thinking);
    void clearPendingApprovals();
    void advanceApprovalQueue();

    QPointer<AiProvider> m_provider;
    QPointer<LLMQore::BaseClient> m_connectedClient;
    QList<QMetaObject::Connection> m_clientConnections;
    QList<QMetaObject::Connection> m_providerConnections;

    QString m_systemPrompt;
    QMap<QString, QString> m_promptSections;
    bool m_approveMcpTools = true;

    AiMessageModel* m_messages = nullptr;
    QList<QObject*> m_resources;
    QList<QPointer<AiTool>> m_tools;
    QList<QPointer<AiMcpClient>> m_mcpClients;
    QList<QPointer<QObject>> m_cppToolGuards;
    QList<LLMQore::BaseTool*> m_cppTools;

    QSet<QString> m_sessionApprovedTools;
    QQueue<QPointer<AiApprovalRequest>> m_approvalQueue;

    bool m_busy = false;
    QString m_activeRequestId;
    int m_activeAssistantRow = -1;
    QString m_streamingText;
    QString m_streamingThinking;
    QString m_lastError;
    QString m_lastStopReason;
    int m_promptTokens = 0;
    int m_completionTokens = 0;
    int m_reasoningTokens = 0;
    qreal m_tokensPerSecond = 0.0;
    int m_streamedCharCount = 0;
    QElapsedTimer m_turnTimer;

    std::unique_ptr<Impl> m_impl;
};

} // namespace qmltui::ai
