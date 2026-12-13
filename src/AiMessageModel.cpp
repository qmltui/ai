#include "AiMessageModel.h"

namespace qmltui::ai {

AiMessageModel::AiMessageModel(QObject* parent) : QAbstractListModel(parent) {}

int AiMessageModel::rowCount(const QModelIndex& parent) const {
    if (parent.isValid()) return 0;
    return static_cast<int>(m_entries.size());
}

QVariant AiMessageModel::data(const QModelIndex& index, int role) const {
    if (!index.isValid() || index.row() < 0 || index.row() >= m_entries.size()) return {};
    const Entry& e = m_entries.at(index.row());
    switch (role) {
    case Qt::DisplayRole:
    case TextRole:
        return e.text;
    case MessageIdRole:
        return e.messageId;
    case RoleRole:
        return static_cast<int>(e.role);
    case RoleNameRole:
        return roleToString(e.role);
    case ThinkingRole:
        return e.thinking;
    case StatusRole:
        return static_cast<int>(e.status);
    case IsStreamingRole:
        return e.status == Ai::Streaming;
    case ErrorRole:
        return e.error;
    case ToolCallsRole:
        return e.toolCalls;
    case PromptTokensRole:
        return e.promptTokens;
    case CompletionTokensRole:
        return e.completionTokens;
    case ReasoningTokensRole:
        return e.reasoningTokens;
    default:
        return {};
    }
}

QHash<int, QByteArray> AiMessageModel::roleNames() const {
    return {
        {MessageIdRole, QByteArrayLiteral("messageId")},
        {RoleRole, QByteArrayLiteral("role")},
        {RoleNameRole, QByteArrayLiteral("roleName")},
        {TextRole, QByteArrayLiteral("text")},
        {ThinkingRole, QByteArrayLiteral("thinking")},
        {StatusRole, QByteArrayLiteral("status")},
        {IsStreamingRole, QByteArrayLiteral("isStreaming")},
        {ErrorRole, QByteArrayLiteral("error")},
        {ToolCallsRole, QByteArrayLiteral("toolCalls")},
        {PromptTokensRole, QByteArrayLiteral("promptTokens")},
        {CompletionTokensRole, QByteArrayLiteral("completionTokens")},
        {ReasoningTokensRole, QByteArrayLiteral("reasoningTokens")},
    };
}

int AiMessageModel::appendMessage(Ai::MessageRole role, const QString& text,
                                  Ai::MessageStatus status, const QString& messageId) {
    const int row = static_cast<int>(m_entries.size());
    beginInsertRows(QModelIndex(), row, row);
    Entry e;
    e.messageId = messageId.isEmpty() ? QStringLiteral("msg_%1").arg(m_nextId++) : messageId;
    e.role = role;
    e.text = text;
    e.status = status;
    m_entries.append(std::move(e));
    endInsertRows();
    emit countChanged();
    return row;
}

void AiMessageModel::appendText(int row, const QString& chunk) {
    if (row < 0 || row >= m_entries.size() || chunk.isEmpty()) return;
    m_entries[row].text += chunk;
    const QModelIndex idx = index(row);
    emit dataChanged(idx, idx, {Qt::DisplayRole, TextRole});
}

void AiMessageModel::setText(int row, const QString& text) {
    if (row < 0 || row >= m_entries.size() || m_entries[row].text == text) return;
    m_entries[row].text = text;
    const QModelIndex idx = index(row);
    emit dataChanged(idx, idx, {Qt::DisplayRole, TextRole});
}

void AiMessageModel::appendThinking(int row, const QString& chunk) {
    if (row < 0 || row >= m_entries.size() || chunk.isEmpty()) return;
    if (!m_entries[row].thinking.isEmpty() && !m_entries[row].thinking.endsWith(QLatin1Char('\n')))
        m_entries[row].thinking += QLatin1Char('\n');
    m_entries[row].thinking += chunk;
    const QModelIndex idx = index(row);
    emit dataChanged(idx, idx, {ThinkingRole});
}

void AiMessageModel::upsertToolCall(int row, const QString& toolId, const QString& toolName,
                                    const QVariantMap& arguments, bool running,
                                    const QString& result, bool isError) {
    if (row < 0 || row >= m_entries.size()) return;

    QVariantList& calls = m_entries[row].toolCalls;
    for (int i = 0; i < calls.size(); ++i) {
        QVariantMap item = calls.at(i).toMap();
        if (item.value(QStringLiteral("toolId")).toString() == toolId) {
            if (!toolName.isEmpty()) item.insert(QStringLiteral("toolName"), toolName);
            if (!arguments.isEmpty()) item.insert(QStringLiteral("arguments"), arguments);
            item.insert(QStringLiteral("running"), running);
            if (!result.isEmpty() || !running) item.insert(QStringLiteral("result"), result);
            item.insert(QStringLiteral("isError"), isError);
            calls[i] = item;
            const QModelIndex idx = index(row);
            emit dataChanged(idx, idx, {ToolCallsRole});
            return;
        }
    }

    QVariantMap item;
    item.insert(QStringLiteral("toolId"), toolId);
    item.insert(QStringLiteral("toolName"), toolName);
    item.insert(QStringLiteral("arguments"), arguments);
    item.insert(QStringLiteral("running"), running);
    item.insert(QStringLiteral("result"), result);
    item.insert(QStringLiteral("isError"), isError);
    calls.append(item);
    const QModelIndex idx = index(row);
    emit dataChanged(idx, idx, {ToolCallsRole});
}

void AiMessageModel::finalizeMessage(int row, Ai::MessageStatus status, const QString& error,
                                     int promptTokens, int completionTokens, int reasoningTokens) {
    if (row < 0 || row >= m_entries.size()) return;
    Entry& e = m_entries[row];
    e.status = status;
    e.error = error;
    if (promptTokens > 0) e.promptTokens = promptTokens;
    if (completionTokens > 0) e.completionTokens = completionTokens;
    if (reasoningTokens > 0) e.reasoningTokens = reasoningTokens;
    const QModelIndex idx = index(row);
    emit dataChanged(idx, idx,
                     {StatusRole, IsStreamingRole, ErrorRole, PromptTokensRole,
                      CompletionTokensRole, ReasoningTokensRole});
}

void AiMessageModel::clear() {
    if (m_entries.isEmpty()) return;
    beginResetModel();
    m_entries.clear();
    endResetModel();
    emit countChanged();
}

const AiMessageModel::Entry* AiMessageModel::entryAt(int row) const {
    if (row < 0 || row >= m_entries.size()) return nullptr;
    return &m_entries.at(row);
}

QString AiMessageModel::roleToString(Ai::MessageRole role) {
    switch (role) {
    case Ai::User:
        return QStringLiteral("user");
    case Ai::Assistant:
        return QStringLiteral("assistant");
    case Ai::Tool:
        return QStringLiteral("tool");
    case Ai::System:
        return QStringLiteral("system");
    }
    return QStringLiteral("user");
}

} // namespace qmltui::ai
