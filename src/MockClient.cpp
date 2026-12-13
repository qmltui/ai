#include "MockClient.h"

#include <LLMQore/FutureUtils.hpp>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkRequest>
#include <QUrl>
#include <QmlTui/Core/Engine/ClockTimer.h>
#include <algorithm>

namespace qmltui::ai {

MockHttpStreamHandle::MockHttpStreamHandle(QList<QByteArray> chunks, int chunkDelayMs,
                                           int statusCode, QObject* parent)
    : LLMQore::HttpStreamHandle(parent), m_chunks(std::move(chunks)),
      m_chunkDelayMs(std::max(1, chunkDelayMs)), m_statusCode(statusCode),
      m_timer(new qmltui::ClockTimer(this)) {
    m_timer->setSingleShot(false);
    connect(m_timer, &qmltui::ClockTimer::timeout, this, &MockHttpStreamHandle::step);
    m_timer->start(m_chunkDelayMs);
}

MockHttpStreamHandle::~MockHttpStreamHandle() {
    if (m_timer) m_timer->stop();
}

QList<QPair<QByteArray, QByteArray>> MockHttpStreamHandle::rawHeaders() const {
    return {{QByteArrayLiteral("Content-Type"), QByteArrayLiteral("application/x-ndjson")}};
}

void MockHttpStreamHandle::abort() {
    if (m_aborted) return;
    m_aborted = true;
    if (m_timer) m_timer->stop();
}

void MockHttpStreamHandle::step() {
    if (m_aborted) {
        m_timer->stop();
        return;
    }

    if (!m_headersEmitted) {
        m_headersEmitted = true;
        emit headersReceived();
        if (m_aborted) return;
    }

    if (m_index < m_chunks.size()) {
        const QByteArray payload = m_chunks.at(m_index++);
        emit chunkReceived(payload);
        return;
    }

    m_timer->stop();
    emit finished();
}

MockHttpTransport::MockHttpTransport(QObject* parent) : LLMQore::HttpTransport(parent) {}

void MockHttpTransport::setScript(const QVariantList& script) {
    m_script = script;
    m_cursor = 0;
}

void MockHttpTransport::setMockModels(const QStringList& models) {
    m_mockModels = models;
}

void MockHttpTransport::setChunkDelayMs(int delayMs) {
    m_chunkDelayMs = std::max(1, delayMs);
}

QFuture<LLMQore::HttpResponse> MockHttpTransport::send(const QNetworkRequest& request,
                                                       QByteArrayView verb,
                                                       const QByteArray& body) {
    Q_UNUSED(verb);
    Q_UNUSED(body);

    const QString path = request.url().path();
    if (path.endsWith(QStringLiteral("/api/tags"))) {
        QJsonArray models;
        for (const QString& name : m_mockModels) {
            models.append(QJsonObject{{QStringLiteral("name"), name}});
        }
        LLMQore::HttpResponse response;
        response.statusCode = 200;
        response.body = QJsonDocument(QJsonObject{{QStringLiteral("models"), models}})
                            .toJson(QJsonDocument::Compact);
        return LLMQore::readyFuture(std::move(response));
    }

    LLMQore::HttpResponse response;
    response.statusCode = 200;
    response.body = QByteArrayLiteral("{}");
    return LLMQore::readyFuture(std::move(response));
}

LLMQore::HttpStreamHandle* MockHttpTransport::openStream(const QNetworkRequest& request,
                                                         QByteArrayView verb,
                                                         const QByteArray& body) {
    Q_UNUSED(request);
    Q_UNUSED(verb);

    const QJsonObject payload = QJsonDocument::fromJson(body).object();
    const QVariantMap turn = selectTurn(payload);
    const QList<QByteArray> lines = encodeOllamaLines(turn, payload);
    const int statusCode = turn.value(QStringLiteral("httpStatus"), 200).toInt();
    return new MockHttpStreamHandle(lines, m_chunkDelayMs, statusCode, this);
}

QVariantMap MockHttpTransport::selectTurn(const QJsonObject& payload) {
    if (m_script.isEmpty()) return {};

    const QJsonArray messages = payload.value(QStringLiteral("messages")).toArray();
    QString lastRole;
    QString lastContent;
    QString lastUserContent;
    for (const QJsonValue& val : messages) {
        const QJsonObject msg = val.toObject();
        const QString role = msg.value(QStringLiteral("role")).toString();
        const QString content = msg.value(QStringLiteral("content")).toString();
        lastRole = role;
        lastContent = content;
        if (role == QLatin1String("user")) lastUserContent = content;
    }

    const bool isToolFollowup = (lastRole == QLatin1String("tool"));
    const bool toolErrored =
        isToolFollowup && !lastContent.startsWith(QStringLiteral("OK:"), Qt::CaseInsensitive) &&
        (lastContent.startsWith(QStringLiteral("Error"), Qt::CaseInsensitive) ||
         lastContent.contains(QStringLiteral("error compiling"), Qt::CaseInsensitive) ||
         lastContent.contains(QStringLiteral("failed"), Qt::CaseInsensitive) ||
         lastContent.contains(QStringLiteral("disallowed"), Qt::CaseInsensitive) ||
         lastContent.contains(QStringLiteral("rejected"), Qt::CaseInsensitive) ||
         lastContent.contains(QStringLiteral("denied"), Qt::CaseInsensitive));

    auto matchesEntry = [&](const QVariantMap& entry) -> bool {
        const bool isToolRule = entry.contains(QStringLiteral("onToolError")) ||
                                entry.contains(QStringLiteral("onToolSuccess"));
        if (isToolRule != isToolFollowup) return false;

        if (entry.contains(QStringLiteral("onToolError")) &&
            entry.value(QStringLiteral("onToolError")).toBool() != toolErrored) {
            return false;
        }
        if (entry.contains(QStringLiteral("onToolSuccess")) &&
            entry.value(QStringLiteral("onToolSuccess")).toBool() == toolErrored) {
            return false;
        }
        if (entry.contains(QStringLiteral("match"))) {
            const QString needle = entry.value(QStringLiteral("match")).toString();
            const QString haystack = isToolFollowup ? lastContent : lastUserContent;
            if (!needle.isEmpty() && !haystack.contains(needle, Qt::CaseInsensitive)) return false;
        }
        return true;
    };

    // First pass: check turns starting from cursor that carry explicit match predicates.
    for (int i = m_cursor; i < m_script.size(); ++i) {
        const QVariantMap entry = m_script.at(i).toMap();
        const bool hasPredicate = entry.contains(QStringLiteral("match")) ||
                                  entry.contains(QStringLiteral("onToolError")) ||
                                  entry.contains(QStringLiteral("onToolSuccess"));
        if (!hasPredicate || !matchesEntry(entry)) continue;

        if (!entry.value(QStringLiteral("reusable"), false).toBool()) {
            m_cursor = i + 1;
        }
        return entry;
    }

    // Second pass: wrap-around search for reusable keyed entries (useful in interactive demos).
    for (int i = 0; i < m_script.size(); ++i) {
        const QVariantMap entry = m_script.at(i).toMap();
        if (!entry.value(QStringLiteral("reusable"), false).toBool()) continue;
        if (!matchesEntry(entry)) continue;
        return entry;
    }

    // Fallback: sequential unpredicated consumption from m_cursor.
    if (m_cursor < m_script.size()) {
        return m_script.at(m_cursor++).toMap();
    }
    return m_script.last().toMap();
}

QList<QByteArray> MockHttpTransport::encodeOllamaLines(const QVariantMap& turn,
                                                       const QJsonObject& payload) const {
    QList<QByteArray> lines;
    auto pushLine = [&lines](const QJsonObject& obj) {
        lines.append(QJsonDocument(obj).toJson(QJsonDocument::Compact) + '\n');
    };

    if (turn.contains(QStringLiteral("error"))) {
        pushLine(
            QJsonObject{{QStringLiteral("error"), turn.value(QStringLiteral("error")).toString()}});
        return lines;
    }

    // Optional thinking blocks.
    const QVariant thinkingVar = turn.value(QStringLiteral("thinking"));
    if (thinkingVar.typeId() == QMetaType::QStringList ||
        thinkingVar.typeId() == QMetaType::QVariantList) {
        for (const QVariant& item : thinkingVar.toList()) {
            const QString chunk = item.toString();
            if (!chunk.isEmpty()) {
                pushLine(QJsonObject{
                    {QStringLiteral("message"),
                     QJsonObject{{QStringLiteral("role"), QStringLiteral("assistant")},
                                 {QStringLiteral("thinking"), chunk}}},
                    {QStringLiteral("done"), false},
                });
            }
        }
    } else if (!thinkingVar.toString().isEmpty()) {
        pushLine(QJsonObject{
            {QStringLiteral("message"),
             QJsonObject{{QStringLiteral("role"), QStringLiteral("assistant")},
                         {QStringLiteral("thinking"), thinkingVar.toString()}}},
            {QStringLiteral("done"), false},
        });
    }

    // Text chunks or default echo.
    QStringList chunks;
    if (turn.contains(QStringLiteral("chunks"))) {
        for (const QVariant& item : turn.value(QStringLiteral("chunks")).toList()) {
            chunks.append(item.toString());
        }
    } else if (turn.contains(QStringLiteral("text"))) {
        chunks.append(turn.value(QStringLiteral("text")).toString());
    } else if (!turn.contains(QStringLiteral("toolCalls"))) {
        QString lastUser;
        const QJsonArray messages = payload.value(QStringLiteral("messages")).toArray();
        for (const QJsonValue& v : messages) {
            const QJsonObject m = v.toObject();
            if (m.value(QStringLiteral("role")).toString() == QLatin1String("user"))
                lastUser = m.value(QStringLiteral("content")).toString();
        }
        chunks.append(QStringLiteral("Mock response to: "));
        chunks.append(lastUser.isEmpty() ? QStringLiteral("(empty prompt)") : lastUser);
    }

    for (const QString& chunk : chunks) {
        if (chunk.isEmpty()) continue;
        pushLine(QJsonObject{
            {QStringLiteral("message"),
             QJsonObject{{QStringLiteral("role"), QStringLiteral("assistant")},
                         {QStringLiteral("content"), chunk}}},
            {QStringLiteral("done"), false},
        });
    }

    // Tool calls.
    const QVariantList toolCalls = turn.value(QStringLiteral("toolCalls")).toList();
    if (!toolCalls.isEmpty()) {
        QJsonArray encodedCalls;
        for (const QVariant& item : toolCalls) {
            const QVariantMap call = item.toMap();
            const QString name = call.value(QStringLiteral("name")).toString();
            const QJsonObject args =
                QJsonObject::fromVariantMap(call.value(QStringLiteral("arguments")).toMap());
            encodedCalls.append(QJsonObject{
                {QStringLiteral("type"), QStringLiteral("function")},
                {QStringLiteral("function"),
                 QJsonObject{{QStringLiteral("name"), name}, {QStringLiteral("arguments"), args}}},
            });
        }
        pushLine(QJsonObject{
            {QStringLiteral("message"),
             QJsonObject{{QStringLiteral("role"), QStringLiteral("assistant")},
                         {QStringLiteral("tool_calls"), encodedCalls}}},
            {QStringLiteral("done"), false},
        });
    }

    const int promptTokens = turn.value(QStringLiteral("promptTokens"), 24).toInt();
    const int completionTokens = turn.value(QStringLiteral("completionTokens"), 16).toInt();
    const QString stopReason =
        turn.value(QStringLiteral("stopReason"), QStringLiteral("stop")).toString();

    pushLine(QJsonObject{
        {QStringLiteral("message"),
         QJsonObject{{QStringLiteral("role"), QStringLiteral("assistant")},
                     {QStringLiteral("content"), QString()}}},
        {QStringLiteral("done"), true},
        {QStringLiteral("done_reason"), stopReason},
        {QStringLiteral("prompt_eval_count"), promptTokens},
        {QStringLiteral("eval_count"), completionTokens},
    });

    return lines;
}

} // namespace qmltui::ai
