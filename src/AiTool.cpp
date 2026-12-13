#include "AiTool.h"

#include <LLMQore/BaseTool.hpp>
#include <LLMQore/ToolResult.hpp>
#include <QJsonArray>
#include <QJsonDocument>
#include <QMetaObject>
#include <QPointer>
#include <QPromise>
#include <QThread>
#include <QUuid>

namespace qmltui::ai {

struct AiToolCall::Impl {
    std::shared_ptr<QPromise<LLMQore::ToolResult>> promise;
};

AiToolCall::AiToolCall(QString callId, QString toolName, QVariantMap arguments,
                       std::unique_ptr<Impl> impl, QObject* parent)
    : QObject(parent), m_callId(std::move(callId)), m_toolName(std::move(toolName)),
      m_arguments(std::move(arguments)), m_impl(std::move(impl)) {}

AiToolCall::~AiToolCall() {
    if (!m_settled && m_impl && m_impl->promise) {
        m_impl->promise->addResult(
            LLMQore::ToolResult::error(QStringLiteral("Tool call was destroyed before settling")));
        m_impl->promise->finish();
    }
}

void AiToolCall::resolve(const QString& text) {
    if (m_settled) return;
    m_settled = true;
    if (m_impl && m_impl->promise) {
        m_impl->promise->addResult(LLMQore::ToolResult::text(text));
        m_impl->promise->finish();
    }
    emit settledChanged();
    deleteLater();
}

void AiToolCall::resolveJson(const QVariant& value) {
    if (m_settled) return;
    m_settled = true;
    if (m_impl && m_impl->promise) {
        const QJsonValue jsonVal = QJsonValue::fromVariant(value);
        QString text;
        LLMQore::ToolResult result;
        if (jsonVal.isObject()) {
            result.structuredContent = jsonVal.toObject();
            text = QString::fromUtf8(
                QJsonDocument(result.structuredContent).toJson(QJsonDocument::Compact));
        } else if (jsonVal.isArray()) {
            text =
                QString::fromUtf8(QJsonDocument(jsonVal.toArray()).toJson(QJsonDocument::Compact));
        } else {
            text = value.toString();
        }
        result.content.append(LLMQore::TextContent{text});
        m_impl->promise->addResult(std::move(result));
        m_impl->promise->finish();
    }
    emit settledChanged();
    deleteLater();
}

void AiToolCall::reject(const QString& errorMessage) {
    if (m_settled) return;
    m_settled = true;
    if (m_impl && m_impl->promise) {
        m_impl->promise->addResult(LLMQore::ToolResult::error(
            errorMessage.isEmpty() ? QStringLiteral("Tool execution rejected") : errorMessage));
        m_impl->promise->finish();
    }
    emit settledChanged();
    deleteLater();
}

class AiTool::Bridge : public LLMQore::BaseTool {
public:
    explicit Bridge(AiTool* owner) : LLMQore::BaseTool(owner), m_owner(owner) {}

    QString id() const override { return m_owner ? m_owner->name() : QString(); }

    QString displayName() const override {
        if (!m_owner) return {};
        return m_owner->displayName().isEmpty() ? m_owner->name() : m_owner->displayName();
    }

    QString description() const override { return m_owner ? m_owner->description() : QString(); }

    QJsonObject parametersSchema() const override {
        return m_owner ? m_owner->normalizedSchema() : QJsonObject{};
    }

    LLMQore::ToolSafety safety() const override {
        if (!m_owner) return LLMQore::ToolSafety::Mutating;
        return m_owner->safety() == Ai::ReadOnly ? LLMQore::ToolSafety::ReadOnly
                                                 : LLMQore::ToolSafety::Mutating;
    }

    QFuture<LLMQore::ToolResult> executeAsync(const QJsonObject& input) override {
        auto promise = std::make_shared<QPromise<LLMQore::ToolResult>>();
        promise->start();
        QFuture<LLMQore::ToolResult> future = promise->future();

        if (!m_owner) {
            promise->addResult(LLMQore::ToolResult::error(QStringLiteral("Tool was destroyed")));
            promise->finish();
            return future;
        }

        const QString callId = QUuid::createUuid().toString(QUuid::WithoutBraces);
        const QString toolName = m_owner->name();
        const QVariantMap args = input.toVariantMap();
        QPointer<AiTool> owner = m_owner;

        auto dispatch = [owner, callId, toolName, args, promise]() {
            if (!owner) {
                promise->addResult(
                    LLMQore::ToolResult::error(QStringLiteral("Tool was destroyed")));
                promise->finish();
                return;
            }
            auto impl = std::make_unique<AiToolCall::Impl>();
            impl->promise = promise;
            auto* call = new AiToolCall(callId, toolName, args, std::move(impl), owner);
            emit owner->invoked(call);
        };

        if (QThread::currentThread() == m_owner->thread()) {
            dispatch();
        } else {
            QMetaObject::invokeMethod(m_owner, std::move(dispatch), Qt::QueuedConnection);
        }

        return future;
    }

private:
    QPointer<AiTool> m_owner;
};

AiTool::AiTool(QObject* parent) : QObject(parent) {}

AiTool::~AiTool() = default;

void AiTool::setName(const QString& name) {
    if (m_name == name) return;
    m_name = name;
    emit nameChanged();
}

void AiTool::setDisplayName(const QString& displayName) {
    if (m_displayName == displayName) return;
    m_displayName = displayName;
    emit displayNameChanged();
}

void AiTool::setDescription(const QString& description) {
    if (m_description == description) return;
    m_description = description;
    emit descriptionChanged();
}

void AiTool::setParametersSchema(const QVariantMap& schema) {
    if (m_parametersSchema == schema) return;
    m_parametersSchema = schema;
    emit parametersSchemaChanged();
}

QJsonObject AiTool::normalizedSchema() const {
    if (m_parametersSchema.isEmpty()) {
        return QJsonObject{
            {QStringLiteral("type"), QStringLiteral("object")},
            {QStringLiteral("properties"), QJsonObject{}},
        };
    }

    const QJsonObject raw = QJsonObject::fromVariantMap(m_parametersSchema);
    if (raw.value(QStringLiteral("type")).toString() == QLatin1String("object") &&
        raw.contains(QStringLiteral("properties"))) {
        return raw;
    }

    // Concise shorthand normalization: { field: { type, description, required: true } }.
    QJsonObject properties;
    QJsonArray required;
    for (auto it = raw.constBegin(); it != raw.constEnd(); ++it) {
        if (it.value().isObject()) {
            QJsonObject propObj = it.value().toObject();
            if (propObj.value(QStringLiteral("required")).toBool()) {
                required.append(it.key());
                propObj.remove(QStringLiteral("required"));
            }
            if (!propObj.contains(QStringLiteral("type"))) {
                propObj.insert(QStringLiteral("type"), QStringLiteral("string"));
            }
            properties.insert(it.key(), propObj);
        } else if (it.value().isString()) {
            properties.insert(it.key(),
                              QJsonObject{{QStringLiteral("type"), it.value().toString()}});
        }
    }

    QJsonObject schema{
        {QStringLiteral("type"), QStringLiteral("object")},
        {QStringLiteral("properties"), properties},
    };
    if (!required.isEmpty()) schema.insert(QStringLiteral("required"), required);
    return schema;
}

void AiTool::setSafety(Ai::ToolSafety safety) {
    if (m_safety == safety) return;
    const bool oldApproval = requiresApproval();
    m_safety = safety;
    emit safetyChanged();
    if (!m_hasExplicitApproval && requiresApproval() != oldApproval) emit requiresApprovalChanged();
}

bool AiTool::requiresApproval() const {
    return m_hasExplicitApproval ? m_requiresApproval : (m_safety == Ai::Mutating);
}

void AiTool::setRequiresApproval(bool requiresApproval) {
    if (m_hasExplicitApproval && m_requiresApproval == requiresApproval) return;
    const bool oldEffective = this->requiresApproval();
    m_hasExplicitApproval = true;
    m_requiresApproval = requiresApproval;
    if (oldEffective != this->requiresApproval()) emit requiresApprovalChanged();
}

void AiTool::resetRequiresApproval() {
    if (!m_hasExplicitApproval) return;
    const bool oldEffective = requiresApproval();
    m_hasExplicitApproval = false;
    m_requiresApproval = false;
    if (oldEffective != requiresApproval()) emit requiresApprovalChanged();
}

void AiTool::setEnabled(bool enabled) {
    if (m_enabled == enabled) return;
    m_enabled = enabled;
    if (m_bridge) m_bridge->setEnabled(enabled);
    emit enabledChanged();
}

LLMQore::BaseTool* AiTool::bridgeTool() {
    if (!m_bridge) {
        m_bridge = new Bridge(this);
        m_bridge->setEnabled(m_enabled);
    }
    return m_bridge;
}

} // namespace qmltui::ai
