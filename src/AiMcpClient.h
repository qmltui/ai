#pragma once

#include "AiTypes.h"

#include <QAbstractListModel>
#include <QJSValue>
#include <QObject>
#include <QPointer>
#include <QQmlParserStatus>
#include <QString>
#include <QStringList>
#include <QUrl>
#include <QVariantList>
#include <QVariantMap>
#include <QtQml/qqmlregistration.h>
#include <cstdint>

namespace LLMQore::Mcp {
class McpClient;
}
namespace LLMQore::Rpc {
class Transport;
}

namespace qmltui::ai {

// Lightweight C++ list model backing McpClient's tools, resources, and prompts lists.
class AiMcpListModel : public QAbstractListModel {
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("AiMcpListModel is owned by McpClient")

    Q_PROPERTY(int count READ count NOTIFY countChanged)

public:
    enum Roles {
        NameRole = Qt::UserRole + 1,
        TitleRole,
        DescriptionRole,
        UriRole,
        MimeTypeRole,
        SchemaRole,
    };

    struct Item {
        QString name;
        QString title;
        QString description;
        QString uri;
        QString mimeType;
        QVariantMap schema;
    };

    explicit AiMcpListModel(QObject* parent = nullptr);

    int rowCount(const QModelIndex& parent = QModelIndex()) const override;
    QVariant data(const QModelIndex& index, int role = Qt::DisplayRole) const override;
    QHash<int, QByteArray> roleNames() const override;

    int count() const { return static_cast<int>(m_items.size()); }
    void setItems(QList<Item> items);
    void clear();

signals:
    void countChanged();

private:
    QList<Item> m_items;
};

// Declarative MCP client (stdio, Streamable HTTP, or legacy SSE) wrapping
// LLMQore::Mcp::McpClient. Attach to AiSession to expose remote tools to LLMs.
class AiMcpClient : public QObject, public QQmlParserStatus {
    Q_OBJECT
    QML_NAMED_ELEMENT(McpClient)
    Q_INTERFACES(QQmlParserStatus)

    Q_PROPERTY(QString name READ name WRITE setName NOTIFY nameChanged)
    Q_PROPERTY(Transport transport READ transport WRITE setTransport NOTIFY transportChanged)
    Q_PROPERTY(QString command READ command WRITE setCommand NOTIFY commandChanged)
    Q_PROPERTY(QStringList args READ args WRITE setArgs NOTIFY argsChanged)
    Q_PROPERTY(QString workingDirectory READ workingDirectory WRITE setWorkingDirectory NOTIFY
                   workingDirectoryChanged)
    Q_PROPERTY(QVariantMap env READ env WRITE setEnv NOTIFY envChanged)
    Q_PROPERTY(QUrl url READ url WRITE setUrl NOTIFY urlChanged)
    Q_PROPERTY(QVariantMap headers READ headers WRITE setHeaders NOTIFY headersChanged)
    Q_PROPERTY(bool autoConnect READ autoConnect WRITE setAutoConnect NOTIFY autoConnectChanged)
    Q_PROPERTY(int connectTimeoutMs READ connectTimeoutMs WRITE setConnectTimeoutMs NOTIFY
                   connectTimeoutMsChanged)
    Q_PROPERTY(qmltui::ai::Ai::ConnectionState state READ state NOTIFY stateChanged)
    Q_PROPERTY(bool connected READ isConnected NOTIFY connectedChanged)
    Q_PROPERTY(QString serverName READ serverName NOTIFY serverInfoChanged)
    Q_PROPERTY(QString serverVersion READ serverVersion NOTIFY serverInfoChanged)
    Q_PROPERTY(QString instructions READ instructions NOTIFY serverInfoChanged)
    Q_PROPERTY(QString lastError READ lastError NOTIFY lastErrorChanged)
    Q_PROPERTY(qmltui::ai::AiMcpListModel* toolsModel READ toolsModel CONSTANT)
    Q_PROPERTY(qmltui::ai::AiMcpListModel* resourcesModel READ resourcesModel CONSTANT)
    Q_PROPERTY(qmltui::ai::AiMcpListModel* promptsModel READ promptsModel CONSTANT)

public:
    enum Transport : uint8_t {
        Stdio = 0,
        StreamableHttp = 1,
        Sse = 2,
    };
    Q_ENUM(Transport)

    explicit AiMcpClient(QObject* parent = nullptr);
    ~AiMcpClient() override;

    void classBegin() override;
    void componentComplete() override;

    QString name() const { return m_name; }
    void setName(const QString& name);

    Transport transport() const { return m_transport; }
    void setTransport(Transport transport);

    QString command() const { return m_command; }
    void setCommand(const QString& command);

    QStringList args() const { return m_args; }
    void setArgs(const QStringList& args);

    QString workingDirectory() const { return m_workingDirectory; }
    void setWorkingDirectory(const QString& dir);

    QVariantMap env() const { return m_env; }
    void setEnv(const QVariantMap& env);

    QUrl url() const { return m_url; }
    void setUrl(const QUrl& url);

    QVariantMap headers() const { return m_headers; }
    void setHeaders(const QVariantMap& headers);

    bool autoConnect() const { return m_autoConnect; }
    void setAutoConnect(bool autoConnect);

    int connectTimeoutMs() const { return m_connectTimeoutMs; }
    void setConnectTimeoutMs(int timeoutMs);

    Ai::ConnectionState state() const { return m_state; }
    bool isConnected() const { return m_state == Ai::Connected; }
    QString serverName() const { return m_serverName; }
    QString serverVersion() const { return m_serverVersion; }
    QString instructions() const { return m_instructions; }
    QString lastError() const { return m_lastError; }

    AiMcpListModel* toolsModel() const { return m_toolsModel; }
    AiMcpListModel* resourcesModel() const { return m_resourcesModel; }
    AiMcpListModel* promptsModel() const { return m_promptsModel; }

    Q_INVOKABLE QJSValue connectToServer();
    Q_INVOKABLE void disconnectFromServer();
    Q_INVOKABLE QJSValue ping(int timeoutMs = 5000);
    Q_INVOKABLE QJSValue refreshTools();
    Q_INVOKABLE QJSValue refreshResources();
    Q_INVOKABLE QJSValue refreshPrompts();
    Q_INVOKABLE QJSValue callTool(const QString& name, const QVariantMap& arguments = {});
    Q_INVOKABLE QJSValue readResource(const QString& uri);

    LLMQore::Mcp::McpClient* rawClient() const;

signals:
    void nameChanged();
    void transportChanged();
    void commandChanged();
    void argsChanged();
    void workingDirectoryChanged();
    void envChanged();
    void urlChanged();
    void headersChanged();
    void autoConnectChanged();
    void connectTimeoutMsChanged();
    void stateChanged();
    void connectedChanged();
    void serverInfoChanged();
    void lastErrorChanged();

    void initialized();
    void toolsUpdated();
    void resourcesUpdated();
    void promptsUpdated();
    void toolCallCompleted(const QString& callId, const QString& text, bool isError,
                           const QVariantMap& structured);
    void resourceRead(const QString& uri, const QString& text, const QString& mimeType);
    void logMessage(const QString& level, const QString& logger, const QString& message);
    void errorOccurred(const QString& error);

private:
    void setState(Ai::ConnectionState state);
    void setLastError(const QString& error);
    void teardownClient();

    QString m_name;
    Transport m_transport = Stdio;
    QString m_command;
    QStringList m_args;
    QString m_workingDirectory;
    QVariantMap m_env;
    QUrl m_url;
    QVariantMap m_headers;
    bool m_autoConnect = false;
    int m_connectTimeoutMs = 15000;
    bool m_complete = true;

    Ai::ConnectionState m_state = Ai::Disconnected;
    QString m_serverName;
    QString m_serverVersion;
    QString m_instructions;
    QString m_lastError;

    AiMcpListModel* m_toolsModel = nullptr;
    AiMcpListModel* m_resourcesModel = nullptr;
    AiMcpListModel* m_promptsModel = nullptr;

    QPointer<LLMQore::Rpc::Transport> m_rpcTransport;
    QPointer<LLMQore::Mcp::McpClient> m_client;
};

} // namespace qmltui::ai
