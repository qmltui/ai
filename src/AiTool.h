#pragma once

#include "AiTypes.h"

#include <QJsonObject>
#include <QObject>
#include <QString>
#include <QVariant>
#include <QVariantMap>
#include <QtQml/qqmlregistration.h>
#include <memory>

namespace LLMQore {
class BaseTool;
struct ToolResult;
} // namespace LLMQore

namespace qmltui::ai {

// Represents a single live invocation of an AiTool; QML handlers settle it
// synchronously or asynchronously with resolve(), resolveJson(), or reject().
class AiToolCall : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("AiToolCall instances are created during AiTool invocation")

    Q_PROPERTY(QString callId READ callId CONSTANT)
    Q_PROPERTY(QString toolName READ toolName CONSTANT)
    Q_PROPERTY(QVariantMap arguments READ arguments CONSTANT)
    Q_PROPERTY(bool settled READ isSettled NOTIFY settledChanged)

public:
    struct Impl;
    AiToolCall(QString callId, QString toolName, QVariantMap arguments, std::unique_ptr<Impl> impl,
               QObject* parent = nullptr);
    ~AiToolCall() override;

    QString callId() const { return m_callId; }
    QString toolName() const { return m_toolName; }
    QVariantMap arguments() const { return m_arguments; }
    bool isSettled() const { return m_settled; }

    Q_INVOKABLE void resolve(const QString& text);
    Q_INVOKABLE void resolveJson(const QVariant& value);
    Q_INVOKABLE void reject(const QString& errorMessage);

signals:
    void settledChanged();

private:
    QString m_callId;
    QString m_toolName;
    QVariantMap m_arguments;
    bool m_settled = false;
    std::unique_ptr<Impl> m_impl;
};

// Declarative QML tool exposed to LLMQore via AiSession or McpServer.
class AiTool : public QObject {
    Q_OBJECT
    QML_ELEMENT

    Q_PROPERTY(QString name READ name WRITE setName NOTIFY nameChanged)
    Q_PROPERTY(QString displayName READ displayName WRITE setDisplayName NOTIFY displayNameChanged)
    Q_PROPERTY(QString description READ description WRITE setDescription NOTIFY descriptionChanged)
    Q_PROPERTY(QVariantMap parametersSchema READ parametersSchema WRITE setParametersSchema NOTIFY
                   parametersSchemaChanged)
    Q_PROPERTY(qmltui::ai::Ai::ToolSafety safety READ safety WRITE setSafety NOTIFY safetyChanged)
    Q_PROPERTY(bool requiresApproval READ requiresApproval WRITE setRequiresApproval RESET
                   resetRequiresApproval NOTIFY requiresApprovalChanged)
    Q_PROPERTY(bool enabled READ isEnabled WRITE setEnabled NOTIFY enabledChanged)

public:
    explicit AiTool(QObject* parent = nullptr);
    ~AiTool() override;

    QString name() const { return m_name; }
    void setName(const QString& name);

    QString displayName() const { return m_displayName; }
    void setDisplayName(const QString& displayName);

    QString description() const { return m_description; }
    void setDescription(const QString& description);

    QVariantMap parametersSchema() const { return m_parametersSchema; }
    void setParametersSchema(const QVariantMap& schema);
    QJsonObject normalizedSchema() const;

    Ai::ToolSafety safety() const { return m_safety; }
    void setSafety(Ai::ToolSafety safety);

    bool requiresApproval() const;
    void setRequiresApproval(bool requiresApproval);
    void resetRequiresApproval();

    bool isEnabled() const { return m_enabled; }
    void setEnabled(bool enabled);

    // Returns the internal LLMQore::BaseTool adapter owned by this AiTool.
    LLMQore::BaseTool* bridgeTool();

signals:
    void nameChanged();
    void displayNameChanged();
    void descriptionChanged();
    void parametersSchemaChanged();
    void safetyChanged();
    void requiresApprovalChanged();
    void enabledChanged();
    void invoked(qmltui::ai::AiToolCall* call);

private:
    class Bridge;

    QString m_name;
    QString m_displayName;
    QString m_description;
    QVariantMap m_parametersSchema;
    Ai::ToolSafety m_safety = Ai::ReadOnly;
    bool m_hasExplicitApproval = false;
    bool m_requiresApproval = false;
    bool m_enabled = true;
    Bridge* m_bridge = nullptr;
};

} // namespace qmltui::ai
