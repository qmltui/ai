#pragma once

#include "AiMessageModel.h"
#include "AiTypes.h"

#include <QJSValue>
#include <QObject>
#include <QPointer>
#include <QQueue>
#include <QString>
#include <QStringList>
#include <QVariantList>
#include <QVariantMap>
#include <QtQml/qqmlregistration.h>
#include <memory>

namespace LLMQore::Acp {
class AcpClient;
class DefaultFileSystemProvider;
class TerminalManager;
} // namespace LLMQore::Acp
namespace LLMQore::Rpc {
class StdioClientTransport;
}

namespace qmltui::ai {

// Async permission prompt forwarded from an external ACP coding agent to QML.
class AcpPermissionRequest : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("AcpPermissionRequest instances are created by AcpAgent")

    Q_PROPERTY(QString sessionId READ sessionId CONSTANT)
    Q_PROPERTY(QString toolCallId READ toolCallId CONSTANT)
    Q_PROPERTY(QString toolTitle READ toolTitle CONSTANT)
    Q_PROPERTY(QString toolKind READ toolKind CONSTANT)
    Q_PROPERTY(QVariantList options READ options CONSTANT)
    Q_PROPERTY(bool resolved READ isResolved NOTIFY resolvedChanged)

public:
    struct Impl;
    AcpPermissionRequest(QString sessionId, QString toolCallId, QString toolTitle, QString toolKind,
                         QVariantList options, std::unique_ptr<Impl> impl,
                         QObject* parent = nullptr);
    ~AcpPermissionRequest() override;

    QString sessionId() const { return m_sessionId; }
    QString toolCallId() const { return m_toolCallId; }
    QString toolTitle() const { return m_toolTitle; }
    QString toolKind() const { return m_toolKind; }
    QVariantList options() const { return m_options; }
    bool isResolved() const { return m_resolved; }

    Q_INVOKABLE void selectOption(const QString& optionId);
    Q_INVOKABLE void allowFirst();
    Q_INVOKABLE void cancel();

signals:
    void resolvedChanged();
    void decided();

private:
    QString m_sessionId;
    QString m_toolCallId;
    QString m_toolTitle;
    QString m_toolKind;
    QVariantList m_options;
    bool m_resolved = false;
    std::unique_ptr<Impl> m_impl;
};

// Declarative ACP (Agent Client Protocol) host wrapping LLMQore::Acp::AcpClient
// for driving external coding agents over stdio with permission, filesystem, and
// terminal capability controls.
class AiAcpAgent : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(AcpAgent)

    Q_PROPERTY(QString command READ command WRITE setCommand NOTIFY commandChanged)
    Q_PROPERTY(QStringList args READ args WRITE setArgs NOTIFY argsChanged)
    Q_PROPERTY(QString cwd READ cwd WRITE setCwd NOTIFY cwdChanged)
    Q_PROPERTY(QVariantMap env READ env WRITE setEnv NOTIFY envChanged)
    Q_PROPERTY(bool allowFileSystem READ allowFileSystem WRITE setAllowFileSystem NOTIFY
                   allowFileSystemChanged)
    Q_PROPERTY(
        bool allowTerminal READ allowTerminal WRITE setAllowTerminal NOTIFY allowTerminalChanged)
    Q_PROPERTY(QVariantList mcpServers READ mcpServers WRITE setMcpServers NOTIFY mcpServersChanged)
    Q_PROPERTY(qmltui::ai::Ai::ConnectionState state READ state NOTIFY stateChanged)
    Q_PROPERTY(bool connected READ isConnected NOTIFY connectedChanged)
    Q_PROPERTY(bool busy READ isBusy NOTIFY busyChanged)
    Q_PROPERTY(QString agentName READ agentName NOTIFY agentInfoChanged)
    Q_PROPERTY(QString agentVersion READ agentVersion NOTIFY agentInfoChanged)
    Q_PROPERTY(bool supportsHttpMcp READ supportsHttpMcp NOTIFY agentInfoChanged)
    Q_PROPERTY(QString sessionId READ sessionId NOTIFY sessionIdChanged)
    Q_PROPERTY(QString currentMode READ currentMode NOTIFY currentModeChanged)
    Q_PROPERTY(QVariantList availableModes READ availableModes NOTIFY availableModesChanged)
    Q_PROPERTY(QVariantList configOptions READ configOptions NOTIFY configOptionsChanged)
    Q_PROPERTY(QVariantList plan READ plan NOTIFY planChanged)
    Q_PROPERTY(
        QVariantList availableCommands READ availableCommands NOTIFY availableCommandsChanged)
    Q_PROPERTY(QString streamingText READ streamingText NOTIFY streamingTextChanged)
    Q_PROPERTY(QString streamingThinking READ streamingThinking NOTIFY streamingThinkingChanged)
    Q_PROPERTY(qmltui::ai::AiMessageModel* messages READ messages CONSTANT)
    Q_PROPERTY(qmltui::ai::AcpPermissionRequest* pendingPermission READ pendingPermission NOTIFY
                   pendingPermissionChanged)
    Q_PROPERTY(QString lastError READ lastError NOTIFY lastErrorChanged)

public:
    explicit AiAcpAgent(QObject* parent = nullptr);
    ~AiAcpAgent() override;

    QString command() const { return m_command; }
    void setCommand(const QString& command);

    QStringList args() const { return m_args; }
    void setArgs(const QStringList& args);

    QString cwd() const { return m_cwd; }
    void setCwd(const QString& cwd);

    QVariantMap env() const { return m_env; }
    void setEnv(const QVariantMap& env);

    bool allowFileSystem() const { return m_allowFileSystem; }
    void setAllowFileSystem(bool allow);

    bool allowTerminal() const { return m_allowTerminal; }
    void setAllowTerminal(bool allow);

    QVariantList mcpServers() const { return m_mcpServers; }
    void setMcpServers(const QVariantList& servers);

    Ai::ConnectionState state() const { return m_state; }
    bool isConnected() const { return m_state == Ai::Connected; }
    bool isBusy() const { return m_busy; }
    QString agentName() const { return m_agentName; }
    QString agentVersion() const { return m_agentVersion; }
    bool supportsHttpMcp() const { return m_supportsHttpMcp; }
    QString sessionId() const { return m_sessionId; }
    QString currentMode() const { return m_currentMode; }
    QVariantList availableModes() const { return m_availableModes; }
    QVariantList configOptions() const { return m_configOptions; }
    QVariantList plan() const { return m_plan; }
    QVariantList availableCommands() const { return m_availableCommands; }
    QString streamingText() const { return m_streamingText; }
    QString streamingThinking() const { return m_streamingThinking; }
    AiMessageModel* messages() const { return m_messages; }
    AcpPermissionRequest* pendingPermission() const;
    QString lastError() const { return m_lastError; }

    Q_INVOKABLE QJSValue connectToAgent();
    Q_INVOKABLE void disconnectFromAgent();
    Q_INVOKABLE QJSValue startSession();
    Q_INVOKABLE QJSValue prompt(const QString& text);
    Q_INVOKABLE void cancel();
    Q_INVOKABLE QJSValue setMode(const QString& modeId);
    Q_INVOKABLE QJSValue setConfigOption(const QString& configId, const QString& valueId);

signals:
    void commandChanged();
    void argsChanged();
    void cwdChanged();
    void envChanged();
    void allowFileSystemChanged();
    void allowTerminalChanged();
    void mcpServersChanged();
    void stateChanged();
    void connectedChanged();
    void busyChanged();
    void agentInfoChanged();
    void sessionIdChanged();
    void currentModeChanged();
    void availableModesChanged();
    void configOptionsChanged();
    void planChanged();
    void availableCommandsChanged();
    void streamingTextChanged();
    void streamingThinkingChanged();
    void pendingPermissionChanged();
    void lastErrorChanged();

    void initialized();
    void sessionStarted(const QString& sessionId);
    void permissionRequested(qmltui::ai::AcpPermissionRequest* request);
    void toolCallStarted(const QString& toolCallId, const QString& title, const QString& kind);
    void toolCallUpdated(const QString& toolCallId, const QString& title, const QString& status);
    void turnCompleted(const QString& fullText);
    void promptFinished(const QString& stopReason);
    void stderrLine(const QString& line);
    void errorOccurred(const QString& error);

private:
    class PermissionBridge;

    void setState(Ai::ConnectionState state);
    void setBusy(bool busy);
    void setLastError(const QString& error);
    void setStreamingText(const QString& text);
    void setStreamingThinking(const QString& thinking);
    void teardown();
    void clearPendingPermissions();
    void advancePermissionQueue();

    QString m_command;
    QStringList m_args;
    QString m_cwd;
    QVariantMap m_env;
    bool m_allowFileSystem = false;
    bool m_allowTerminal = false;
    QVariantList m_mcpServers;

    Ai::ConnectionState m_state = Ai::Disconnected;
    bool m_busy = false;
    QString m_agentName;
    QString m_agentVersion;
    bool m_supportsHttpMcp = false;
    bool m_supportsSseMcp = false;
    QString m_sessionId;
    QString m_currentMode;
    QVariantList m_availableModes;
    QVariantList m_configOptions;
    QVariantList m_plan;
    QVariantList m_availableCommands;
    QString m_streamingText;
    QString m_streamingThinking;
    QString m_lastError;
    int m_activeAssistantRow = -1;

    AiMessageModel* m_messages = nullptr;
    QQueue<QPointer<AcpPermissionRequest>> m_permissionQueue;

    PermissionBridge* m_permissionBridge = nullptr;
    QPointer<LLMQore::Acp::DefaultFileSystemProvider> m_fsProvider;
    QPointer<LLMQore::Acp::TerminalManager> m_terminalManager;
    QPointer<LLMQore::Rpc::StdioClientTransport> m_transport;
    QPointer<LLMQore::Acp::AcpClient> m_client;
};

} // namespace qmltui::ai
