#pragma once

#include "AiTool.h"
#include "ArtifactView.h"

#include <QList>
#include <QObject>
#include <QPointer>
#include <QQmlListProperty>
#include <QQmlParserStatus>
#include <QString>
#include <QUrl>
#include <QVariantMap>
#include <QtQml/qqmlregistration.h>
#include <cstdint>

namespace LLMQore {
class BaseTool;
}
namespace LLMQore::Mcp {
class McpServer;
}
namespace LLMQore::Rpc {
class Transport;
}

namespace qmltui::ai {

class ArtifactView;

// Declarative MCP server exposing AiTools and (optionally) a live ArtifactView
// so external agents (Claude Code, Codex, MCP clients) can query host tools or
// push live interactive QmlTui widgets straight into the running terminal.
class AiMcpServer : public QObject, public QQmlParserStatus {
    Q_OBJECT
    QML_NAMED_ELEMENT(McpServer)
    Q_INTERFACES(QQmlParserStatus)

    Q_PROPERTY(QString name READ name WRITE setName NOTIFY nameChanged)
    Q_PROPERTY(QString version READ version WRITE setVersion NOTIFY versionChanged)
    Q_PROPERTY(
        QString instructions READ instructions WRITE setInstructions NOTIFY instructionsChanged)
    Q_PROPERTY(QVariantMap contextSchema READ contextSchema WRITE setContextSchema NOTIFY
                   contextSchemaChanged)
    Q_PROPERTY(Transport transport READ transport WRITE setTransport NOTIFY transportChanged)
    Q_PROPERTY(QString host READ host WRITE setHost NOTIFY hostChanged)
    Q_PROPERTY(int port READ port WRITE setPort NOTIFY portChanged)
    Q_PROPERTY(int actualPort READ actualPort NOTIFY runningChanged)
    Q_PROPERTY(QString path READ path WRITE setPath NOTIFY pathChanged)
    Q_PROPERTY(QUrl endpointUrl READ endpointUrl NOTIFY runningChanged)
    Q_PROPERTY(bool autoStart READ autoStart WRITE setAutoStart NOTIFY autoStartChanged)
    Q_PROPERTY(bool running READ isRunning NOTIFY runningChanged)
    Q_PROPERTY(qmltui::ai::ArtifactView* artifactTarget READ artifactTarget WRITE setArtifactTarget
                   NOTIFY artifactTargetChanged)
    Q_PROPERTY(QString lastError READ lastError NOTIFY lastErrorChanged)
    Q_PROPERTY(QQmlListProperty<QObject> resources READ resources)
    Q_CLASSINFO("DefaultProperty", "resources")

public:
    enum Transport : uint8_t {
        Http = 0,
        Stdio = 1,
    };
    Q_ENUM(Transport)

    explicit AiMcpServer(QObject* parent = nullptr);
    ~AiMcpServer() override;

    void classBegin() override;
    void componentComplete() override;

    QString name() const { return m_name; }
    void setName(const QString& name);

    QString version() const { return m_version; }
    void setVersion(const QString& version);

    QString instructions() const { return m_instructions; }
    void setInstructions(const QString& instructions);

    QVariantMap contextSchema() const { return m_contextSchema; }
    void setContextSchema(const QVariantMap& schema);

    Transport transport() const { return m_transport; }
    void setTransport(Transport transport);

    QString host() const { return m_host; }
    void setHost(const QString& host);

    int port() const { return m_port; }
    void setPort(int port);

    int actualPort() const { return m_actualPort; }

    QString path() const { return m_path; }
    void setPath(const QString& path);

    QUrl endpointUrl() const;

    bool autoStart() const { return m_autoStart; }
    void setAutoStart(bool autoStart);

    bool isRunning() const { return m_running; }

    ArtifactView* artifactTarget() const { return m_artifactTarget.data(); }
    void setArtifactTarget(ArtifactView* target);

    QString lastError() const { return m_lastError; }

    QQmlListProperty<QObject> resources();

    Q_INVOKABLE void addTool(qmltui::ai::AiTool* tool);
    Q_INVOKABLE void removeTool(qmltui::ai::AiTool* tool);
    Q_INVOKABLE bool start();
    Q_INVOKABLE void stop();

signals:
    void nameChanged();
    void versionChanged();
    void instructionsChanged();
    void contextSchemaChanged();
    void transportChanged();
    void hostChanged();
    void portChanged();
    void pathChanged();
    void autoStartChanged();
    void runningChanged();
    void artifactTargetChanged();
    void lastErrorChanged();

    void clientConnected(const QString& clientName, const QString& clientVersion);
    void toolCallReceived(const QString& toolName);
    void artifactRendered(const QString& title, const QString& source, bool interactive,
                          int compileTimeMs);
    void errorOccurred(const QString& error);

private:
    static void appendResource(QQmlListProperty<QObject>* list, QObject* obj);
    static qsizetype resourceCount(QQmlListProperty<QObject>* list);
    static QObject* resourceAt(QQmlListProperty<QObject>* list, qsizetype index);
    static void clearResources(QQmlListProperty<QObject>* list);

    void registerArtifactTools();
    void unregisterArtifactTools();
    void setLastError(const QString& error);

    QString m_name = QStringLiteral("qmltui-mcp");
    QString m_version = QStringLiteral("0.6.0");
    QString m_instructions;
    QVariantMap m_contextSchema;
    Transport m_transport = Http;
    QString m_host = QStringLiteral("127.0.0.1");
    int m_port = 0;
    int m_actualPort = 0;
    QString m_path = QStringLiteral("/mcp");
    bool m_autoStart = false;
    bool m_running = false;
    bool m_complete = true;
    QString m_lastError;

    QPointer<ArtifactView> m_artifactTarget;
    QList<QObject*> m_resources;
    QList<QPointer<AiTool>> m_tools;
    QList<LLMQore::BaseTool*> m_artifactTools;

    QPointer<LLMQore::Rpc::Transport> m_rpcTransport;
    QPointer<LLMQore::Mcp::McpServer> m_server;
};

} // namespace qmltui::ai
