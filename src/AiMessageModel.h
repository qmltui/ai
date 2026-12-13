#pragma once

#include "AiTypes.h"

#include <QAbstractListModel>
#include <QList>
#include <QString>
#include <QVariantList>
#include <QVariantMap>
#include <QtQml/qqmlregistration.h>

namespace qmltui::ai {

// C++ conversation list model for AiSession and AcpAgent, designed for
// QmlTui ListView / Scrollback delegates using `required property`.
class AiMessageModel : public QAbstractListModel {
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("AiMessageModel is owned by AiSession or AcpAgent")

    Q_PROPERTY(int count READ count NOTIFY countChanged)

public:
    enum Roles {
        MessageIdRole = Qt::UserRole + 1,
        RoleRole,
        RoleNameRole,
        TextRole,
        ThinkingRole,
        StatusRole,
        IsStreamingRole,
        ErrorRole,
        ToolCallsRole,
        PromptTokensRole,
        CompletionTokensRole,
        ReasoningTokensRole,
    };

    struct Entry {
        QString messageId;
        Ai::MessageRole role = Ai::User;
        QString text;
        QString thinking;
        Ai::MessageStatus status = Ai::Complete;
        QString error;
        QVariantList toolCalls;
        int promptTokens = 0;
        int completionTokens = 0;
        int reasoningTokens = 0;
    };

    explicit AiMessageModel(QObject* parent = nullptr);
    ~AiMessageModel() override = default;

    int rowCount(const QModelIndex& parent = QModelIndex()) const override;
    QVariant data(const QModelIndex& index, int role = Qt::DisplayRole) const override;
    QHash<int, QByteArray> roleNames() const override;

    int count() const { return static_cast<int>(m_entries.size()); }

    int appendMessage(Ai::MessageRole role, const QString& text,
                      Ai::MessageStatus status = Ai::Complete, const QString& messageId = {});
    void appendText(int row, const QString& chunk);
    void setText(int row, const QString& text);
    void appendThinking(int row, const QString& chunk);
    void upsertToolCall(int row, const QString& toolId, const QString& toolName,
                        const QVariantMap& arguments, bool running, const QString& result = {},
                        bool isError = false);
    void finalizeMessage(int row, Ai::MessageStatus status, const QString& error = {},
                         int promptTokens = 0, int completionTokens = 0, int reasoningTokens = 0);
    void clear();

    const Entry* entryAt(int row) const;
    static QString roleToString(Ai::MessageRole role);

signals:
    void countChanged();

private:
    QList<Entry> m_entries;
    int m_nextId = 1;
};

} // namespace qmltui::ai
