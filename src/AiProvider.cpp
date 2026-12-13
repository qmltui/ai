#include "AiProvider.h"
#include "MockClient.h"

#include <LLMQore/BaseClient.hpp>
#include <LLMQore/ClaudeClient.hpp>
#include <LLMQore/GoogleAIClient.hpp>
#include <LLMQore/LlamaCppClient.hpp>
#include <LLMQore/OllamaClient.hpp>
#include <LLMQore/OpenAIClient.hpp>
#include <LLMQore/OpenAIResponsesClient.hpp>
#include <QFutureWatcher>
#include <QJsonArray>
#include <QJsonObject>
#include <QPromise>
#include <QmlPromise/QmlPromise>
#include <algorithm>
#include <memory>
#include <stdexcept>

namespace qmltui::ai {

namespace {

template <typename T>
void rejectPromise(const std::shared_ptr<QPromise<T>>& promise, const QString& message) {
    if (!promise) return;
    promise->setException(std::make_exception_ptr(std::runtime_error(message.toStdString())));
    promise->finish();
}

// Workaround for upstream LLMQore 0.9.0 emitting role "function" on text-only
// Gemini tool-result turns, which Google's v1beta API rejects with HTTP 400
// ("Please use a valid role: user, model").
class GoogleCompatClient : public LLMQore::GoogleAIClient {
public:
    using LLMQore::GoogleAIClient::GoogleAIClient;

    static QJsonObject normalizeToolRoles(QJsonObject payload) {
        QJsonArray contents = payload.value(QStringLiteral("contents")).toArray();
        bool changed = false;
        for (int i = 0; i < contents.size(); ++i) {
            QJsonObject entry = contents.at(i).toObject();
            if (entry.value(QStringLiteral("role")).toString() == QLatin1String("function")) {
                entry.insert(QStringLiteral("role"), QStringLiteral("user"));
                contents[i] = entry;
                changed = true;
            }
        }
        if (changed) payload.insert(QStringLiteral("contents"), contents);
        return payload;
    }

    QJsonObject buildConversationPayload(const LLMQore::Conversation& conversation) const override {
        return normalizeToolRoles(LLMQore::GoogleAIClient::buildConversationPayload(conversation));
    }

protected:
    QJsonObject
    buildContinuationPayload(const QJsonObject& originalPayload, LLMQore::BaseMessage* message,
                             const QHash<QString, LLMQore::ToolResult>& toolResults) override {
        return normalizeToolRoles(LLMQore::GoogleAIClient::buildContinuationPayload(
            originalPayload, message, toolResults));
    }
};

} // namespace

AiProvider::AiProvider(QObject* parent) : QObject(parent) {}

AiProvider::~AiProvider() {
    if (m_ownsClient && m_client) {
        delete m_client.data();
        m_client.clear();
    }
}

void AiProvider::setKind(Kind kind) {
    if (m_kind == kind) return;
    m_kind = kind;
    emit kindChanged();
    emit urlChanged();
    if (m_client) rebuildClient();
}

void AiProvider::setUrl(const QString& url) {
    if (m_url == url) return;
    m_url = url;
    emit urlChanged();
    applyConfigToClient();
}

QString AiProvider::effectiveUrl() const {
    if (!m_url.trimmed().isEmpty()) return m_url.trimmed();
    return defaultUrlForKind(m_kind);
}

void AiProvider::setApiKey(const QString& apiKey) {
    if (m_apiKey == apiKey) return;
    m_apiKey = apiKey;
    emit apiKeyChanged();
    applyConfigToClient();
}

void AiProvider::setApiKeyEnvVar(const QString& envVar) {
    if (m_apiKeyEnvVar == envVar) return;
    m_apiKeyEnvVar = envVar;
    emit apiKeyEnvVarChanged();
    applyConfigToClient();
}

QString AiProvider::effectiveApiKey() const {
    if (!m_apiKey.isEmpty()) return m_apiKey;
    if (!m_apiKeyEnvVar.isEmpty()) return qEnvironmentVariable(m_apiKeyEnvVar.toUtf8().constData());
    return {};
}

void AiProvider::setModel(const QString& model) {
    if (m_model == model) return;
    m_model = model;
    emit modelChanged();
    applyConfigToClient();
}

void AiProvider::setHeaders(const QVariantMap& headers) {
    if (m_headers == headers) return;
    m_headers = headers;
    emit headersChanged();
    applyConfigToClient();
}

void AiProvider::setExtraParams(const QVariantMap& params) {
    if (m_extraParams == params) return;
    m_extraParams = params;
    emit extraParamsChanged();
}

void AiProvider::setTransferTimeoutMs(int timeoutMs) {
    const int clamped = std::max(1000, timeoutMs);
    if (m_transferTimeoutMs == clamped) return;
    m_transferTimeoutMs = clamped;
    emit transferTimeoutMsChanged();
    applyConfigToClient();
}

void AiProvider::setMaxToolContinuations(int limit) {
    const int clamped = std::max(0, limit);
    if (m_maxToolContinuations == clamped) return;
    m_maxToolContinuations = clamped;
    emit maxToolContinuationsChanged();
    applyConfigToClient();
}

void AiProvider::setMockScript(const QVariantList& script) {
    if (m_mockScript == script) return;
    m_mockScript = script;
    if (m_mockTransport) m_mockTransport->setScript(m_mockScript);
    emit mockScriptChanged();
}

void AiProvider::setMockChunkDelayMs(int delayMs) {
    const int clamped = std::max(1, delayMs);
    if (m_mockChunkDelayMs == clamped) return;
    m_mockChunkDelayMs = clamped;
    if (m_mockTransport) m_mockTransport->setChunkDelayMs(m_mockChunkDelayMs);
    emit mockChunkDelayMsChanged();
}

void AiProvider::resetMockScript() {
    if (m_mockTransport) m_mockTransport->resetCursor();
}

QString AiProvider::defaultUrlForKind(Kind kind) {
    switch (kind) {
    case Mock:
        return QStringLiteral("http://mock.local");
    case Ollama:
        return QStringLiteral("http://localhost:11434");
    case LlamaCpp:
        return QStringLiteral("http://localhost:8080");
    case OpenAI:
    case OpenAIResponses:
        return QStringLiteral("https://api.openai.com/v1");
    case Claude:
        return QStringLiteral("https://api.anthropic.com");
    case Google:
        return QStringLiteral("https://generativelanguage.googleapis.com/v1beta");
    case Mistral:
        return QStringLiteral("https://api.mistral.ai");
    case Custom:
        return {};
    }
    return {};
}

QString AiProvider::kindName(Kind kind) {
    switch (kind) {
    case Mock:
        return QStringLiteral("Mock");
    case Ollama:
        return QStringLiteral("Ollama");
    case LlamaCpp:
        return QStringLiteral("llama.cpp");
    case OpenAI:
        return QStringLiteral("OpenAI");
    case OpenAIResponses:
        return QStringLiteral("OpenAI Responses");
    case Claude:
        return QStringLiteral("Claude");
    case Google:
        return QStringLiteral("Google AI");
    case Mistral:
        return QStringLiteral("Mistral");
    case Custom:
        return QStringLiteral("Custom");
    }
    return QStringLiteral("Unknown");
}

void AiProvider::setCustomClient(LLMQore::BaseClient* client) {
    if (m_customClient == client && m_kind == Custom) return;
    m_customClient = client;
    m_kind = Custom;
    emit kindChanged();
    rebuildClient();
}

LLMQore::BaseClient* AiProvider::ensureClient() {
    if (!m_client) rebuildClient();
    return m_client.data();
}

LLMQore::BaseClient* AiProvider::rawClient() const {
    return m_client.data();
}

QJSValue AiProvider::refreshModels() {
    LLMQore::BaseClient* client = ensureClient();
    if (!client) {
        setLastError(QStringLiteral("No LLM client configured"));
        emit modelListFailed(m_lastError);
        return QmlPromise::tryRejected(this, m_lastError);
    }

    if (!m_loadingModels) {
        m_loadingModels = true;
        emit loadingModelsChanged();
    }
    setLastError({});

    auto promise = std::make_shared<QPromise<QStringList>>();
    promise->start();
    QFuture<QStringList> resultFuture = promise->future();

    auto* watcher = new QFutureWatcher<QList<LLMQore::ModelInfo>>(this);
    QPointer<AiProvider> self(this);
    connect(watcher, &QFutureWatcherBase::finished, this, [self, watcher, promise]() {
        watcher->deleteLater();
        if (!self) {
            rejectPromise(promise, QStringLiteral("AiProvider was destroyed"));
            return;
        }

        self->m_loadingModels = false;
        emit self->loadingModelsChanged();

        try {
            const QList<LLMQore::ModelInfo> infos = watcher->result();
            QStringList ids;
            ids.reserve(infos.size());
            for (const LLMQore::ModelInfo& info : infos) {
                ids.append(info.id);
            }
            if (self->m_models != ids) {
                self->m_models = ids;
                emit self->modelsChanged();
            }
            emit self->modelsRefreshed();
            promise->addResult(ids);
            promise->finish();
        } catch (const std::exception& ex) {
            self->setLastError(QString::fromUtf8(ex.what()));
            emit self->modelListFailed(self->m_lastError);
            rejectPromise(promise, self->m_lastError);
        } catch (...) {
            self->setLastError(QStringLiteral("Failed to list models"));
            emit self->modelListFailed(self->m_lastError);
            rejectPromise(promise, self->m_lastError);
        }
    });
    watcher->setFuture(client->listModels());
    return QmlPromise::tryFromFuture(this, std::move(resultFuture));
}

void AiProvider::rebuildClient() {
    if (m_ownsClient && m_client) {
        delete m_client.data();
    }
    m_client.clear();
    m_mockTransport.clear();
    m_ownsClient = false;

    const QString url = effectiveUrl();
    const QString key = effectiveApiKey();
    const QString model =
        m_model.isEmpty() && m_kind == Mock ? QStringLiteral("mock-coder-v1") : m_model;

    switch (m_kind) {
    case Mock: {
        auto* transport = new MockHttpTransport(this);
        transport->setScript(m_mockScript);
        transport->setChunkDelayMs(m_mockChunkDelayMs);
        m_mockTransport = transport;
        m_client = new LLMQore::OllamaClient(url, key, model, transport, this);
        transport->setParent(m_client);
        m_ownsClient = true;
        break;
    }
    case Ollama:
        m_client = new LLMQore::OllamaClient(url, key, model, this);
        m_ownsClient = true;
        break;
    case LlamaCpp:
        m_client = new LLMQore::LlamaCppClient(url, key, model, this);
        m_ownsClient = true;
        break;
    case OpenAI:
        m_client = new LLMQore::OpenAIClient(url, key, model, this);
        m_ownsClient = true;
        break;
    case OpenAIResponses:
        m_client = new LLMQore::OpenAIResponsesClient(url, key, model, this);
        m_ownsClient = true;
        break;
    case Claude:
        m_client = new LLMQore::ClaudeClient(url, key, model, this);
        m_ownsClient = true;
        break;
    case Google:
        m_client = new GoogleCompatClient(url, key, model, this);
        m_ownsClient = true;
        break;
    case Mistral: {
        auto* client = new LLMQore::OpenAIClient(url, key, model, this);
        client->setProfile(LLMQore::mistralProfile());
        m_client = client;
        m_ownsClient = true;
        break;
    }
    case Custom:
        m_client = m_customClient;
        m_ownsClient = false;
        break;
    }

    applyConfigToClient();
    emit clientChanged();
}

void AiProvider::applyConfigToClient() {
    if (!m_client) return;
    if (m_kind != Custom) {
        m_client->setUrl(effectiveUrl());
        m_client->setApiKey(effectiveApiKey());
        if (!m_model.isEmpty()) m_client->setModel(m_model);
    }
    m_client->setTransferTimeout(m_transferTimeoutMs);
    m_client->setMaxToolContinuations(m_maxToolContinuations);
    for (auto it = m_headers.constBegin(); it != m_headers.constEnd(); ++it) {
        m_client->setHeader(it.key(), it.value().toString());
    }
}

void AiProvider::setLastError(const QString& error) {
    if (m_lastError == error) return;
    m_lastError = error;
    emit lastErrorChanged();
}

} // namespace qmltui::ai
