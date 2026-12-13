#include "AiApprovalRequest.h"

namespace qmltui::ai {

AiApprovalRequest::AiApprovalRequest(QString requestId, QString toolId, QString toolName,
                                     QString displayName, QVariantMap arguments,
                                     Ai::ToolSafety safety, QObject* parent)
    : QObject(parent), m_requestId(std::move(requestId)), m_toolId(std::move(toolId)),
      m_toolName(std::move(toolName)), m_displayName(std::move(displayName)),
      m_arguments(std::move(arguments)), m_safety(safety),
      m_promise(std::make_shared<QPromise<bool>>()) {
    m_promise->start();
}

AiApprovalRequest::~AiApprovalRequest() {
    if (!m_resolved && m_promise) {
        m_promise->addResult(false);
        m_promise->finish();
    }
}

void AiApprovalRequest::approve() {
    settle(true, {});
}

void AiApprovalRequest::approveForSession() {
    if (m_resolved) return;
    emit sessionApprovalRequested(m_toolName);
    settle(true, {});
}

void AiApprovalRequest::deny(const QString& reason) {
    settle(false, reason);
}

void AiApprovalRequest::settle(bool allow, const QString& reason) {
    if (m_resolved) return;
    m_resolved = true;
    m_approved = allow;
    m_denialReason = reason;
    if (m_promise) {
        m_promise->addResult(allow);
        m_promise->finish();
    }
    emit resolvedChanged();
    emit decided(allow);
}

} // namespace qmltui::ai
