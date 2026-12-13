#pragma once

#include <LLMQore/HttpTransport.hpp>
#include <QByteArray>
#include <QList>
#include <QStringList>
#include <QVariantList>

namespace qmltui {
class ClockTimer;
}

namespace qmltui::ai {

// Deterministic HttpStreamHandle stepped on qmltui::ClockTimer so mock streams
// advance cleanly under both real time and Runner virtual-clock scenarios.
class MockHttpStreamHandle : public LLMQore::HttpStreamHandle {
    Q_OBJECT

public:
    MockHttpStreamHandle(QList<QByteArray> chunks, int chunkDelayMs, int statusCode = 200,
                         QObject* parent = nullptr);
    ~MockHttpStreamHandle() override;

    int statusCode() const override { return m_statusCode; }
    QList<QPair<QByteArray, QByteArray>> rawHeaders() const override;

    void abort() override;

private:
    void step();

    QList<QByteArray> m_chunks;
    int m_chunkDelayMs = 10;
    int m_statusCode = 200;
    int m_index = 0;
    bool m_headersEmitted = false;
    bool m_aborted = false;
    qmltui::ClockTimer* m_timer = nullptr;
};

// Virtual-clock HttpTransport driving LLMQore::OllamaClient offline with scripted
// streaming chunks, thinking blocks, tool calls, continuations, and error injection.
class MockHttpTransport : public LLMQore::HttpTransport {
    Q_OBJECT

public:
    explicit MockHttpTransport(QObject* parent = nullptr);
    ~MockHttpTransport() override = default;

    void setScript(const QVariantList& script);
    QVariantList script() const { return m_script; }

    void setMockModels(const QStringList& models);
    QStringList mockModels() const { return m_mockModels; }

    void setChunkDelayMs(int delayMs);
    int chunkDelayMs() const { return m_chunkDelayMs; }

    void resetCursor() { m_cursor = 0; }

    QFuture<LLMQore::HttpResponse> send(const QNetworkRequest& request, QByteArrayView verb,
                                        const QByteArray& body = {}) override;

    LLMQore::HttpStreamHandle* openStream(const QNetworkRequest& request, QByteArrayView verb,
                                          const QByteArray& body = {}) override;

private:
    QVariantMap selectTurn(const QJsonObject& payload);
    QList<QByteArray> encodeOllamaLines(const QVariantMap& turn, const QJsonObject& payload) const;

    QVariantList m_script;
    QStringList m_mockModels{QStringLiteral("mock-coder-v1"), QStringLiteral("mock-reasoner-v1")};
    int m_chunkDelayMs = 15;
    int m_cursor = 0;
};

} // namespace qmltui::ai
