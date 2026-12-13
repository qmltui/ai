#pragma once

#include "AiTypes.h"

#include <QFuture>
#include <QObject>
#include <QPromise>
#include <QString>
#include <QVariantMap>
#include <QtQml/qqmlregistration.h>
#include <memory>

namespace qmltui::ai {

// Async approval handle emitted by AiSession when an ExecutionGate pauses a
// mutating or approval-required tool call.
class AiApprovalRequest : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("AiApprovalRequest instances are created by AiSession")

    Q_PROPERTY(QString requestId READ requestId CONSTANT)
    Q_PROPERTY(QString toolId READ toolId CONSTANT)
    Q_PROPERTY(QString toolName READ toolName CONSTANT)
    Q_PROPERTY(QString displayName READ displayName CONSTANT)
    Q_PROPERTY(QVariantMap arguments READ arguments CONSTANT)
    Q_PROPERTY(qmltui::ai::Ai::ToolSafety safety READ safety CONSTANT)
    Q_PROPERTY(bool resolved READ isResolved NOTIFY resolvedChanged)
    Q_PROPERTY(bool approved READ isApproved NOTIFY resolvedChanged)
    Q_PROPERTY(QString denialReason READ denialReason NOTIFY resolvedChanged)

public:
    AiApprovalRequest(QString requestId, QString toolId, QString toolName, QString displayName,
                      QVariantMap arguments, Ai::ToolSafety safety, QObject* parent = nullptr);
    ~AiApprovalRequest() override;

    QString requestId() const { return m_requestId; }
    QString toolId() const { return m_toolId; }
    QString toolName() const { return m_toolName; }
    QString displayName() const { return m_displayName; }
    QVariantMap arguments() const { return m_arguments; }
    Ai::ToolSafety safety() const { return m_safety; }
    bool isResolved() const { return m_resolved; }
    bool isApproved() const { return m_approved; }
    QString denialReason() const { return m_denialReason; }

    QFuture<bool> future() const { return m_promise->future(); }

    Q_INVOKABLE void approve();
    Q_INVOKABLE void approveForSession();
    Q_INVOKABLE void deny(const QString& reason = {});

signals:
    void resolvedChanged();
    void sessionApprovalRequested(const QString& toolName);
    void decided(bool approved);

private:
    void settle(bool allow, const QString& reason);

    QString m_requestId;
    QString m_toolId;
    QString m_toolName;
    QString m_displayName;
    QVariantMap m_arguments;
    Ai::ToolSafety m_safety = Ai::Mutating;
    bool m_resolved = false;
    bool m_approved = false;
    QString m_denialReason;
    std::shared_ptr<QPromise<bool>> m_promise;
};

} // namespace qmltui::ai
