#pragma once

#include <QJSValue>
#include <QObject>
#include <QPointer>
#include <QString>
#include <QStringList>
#include <QVariantList>
#include <QVariantMap>
#include <QtQml/qqmlregistration.h>
#include <cstdint>

namespace LLMQore {
class BaseClient;
}

namespace qmltui::ai {

class MockHttpTransport;

// Declarative LLMQore provider configuration supporting local (Ollama, llama.cpp),
// cloud (OpenAI, OpenAI Responses, Claude, Google AI, Mistral), and deterministic
// virtual-clock Mock backends.
class AiProvider : public QObject {
    Q_OBJECT
    QML_ELEMENT

    Q_PROPERTY(Kind kind READ kind WRITE setKind NOTIFY kindChanged)
    Q_PROPERTY(QString kindName READ currentKindName NOTIFY kindChanged)
    Q_PROPERTY(QString url READ url WRITE setUrl NOTIFY urlChanged)
    Q_PROPERTY(QString effectiveUrl READ effectiveUrl NOTIFY urlChanged)
    Q_PROPERTY(QString apiKey READ apiKey WRITE setApiKey NOTIFY apiKeyChanged)
    Q_PROPERTY(
        QString apiKeyEnvVar READ apiKeyEnvVar WRITE setApiKeyEnvVar NOTIFY apiKeyEnvVarChanged)
    Q_PROPERTY(QString model READ model WRITE setModel NOTIFY modelChanged)
    Q_PROPERTY(QVariantMap headers READ headers WRITE setHeaders NOTIFY headersChanged)
    Q_PROPERTY(
        QVariantMap extraParams READ extraParams WRITE setExtraParams NOTIFY extraParamsChanged)
    Q_PROPERTY(int transferTimeoutMs READ transferTimeoutMs WRITE setTransferTimeoutMs NOTIFY
                   transferTimeoutMsChanged)
    Q_PROPERTY(int maxToolContinuations READ maxToolContinuations WRITE setMaxToolContinuations
                   NOTIFY maxToolContinuationsChanged)
    Q_PROPERTY(QStringList models READ models NOTIFY modelsChanged)
    Q_PROPERTY(bool loadingModels READ isLoadingModels NOTIFY loadingModelsChanged)
    Q_PROPERTY(QVariantList mockScript READ mockScript WRITE setMockScript NOTIFY mockScriptChanged)
    Q_PROPERTY(int mockChunkDelayMs READ mockChunkDelayMs WRITE setMockChunkDelayMs NOTIFY
                   mockChunkDelayMsChanged)
    Q_PROPERTY(QString lastError READ lastError NOTIFY lastErrorChanged)

public:
    enum Kind : uint8_t {
        Mock = 0,
        Ollama = 1,
        LlamaCpp = 2,
        OpenAI = 3,
        OpenAIResponses = 4,
        Claude = 5,
        Google = 6,
        Mistral = 7,
        Custom = 8,
    };
    Q_ENUM(Kind)

    explicit AiProvider(QObject* parent = nullptr);
    ~AiProvider() override;

    Kind kind() const { return m_kind; }
    void setKind(Kind kind);
    QString currentKindName() const { return kindName(m_kind); }

    QString url() const { return m_url; }
    void setUrl(const QString& url);
    QString effectiveUrl() const;

    QString apiKey() const { return m_apiKey; }
    void setApiKey(const QString& apiKey);

    QString apiKeyEnvVar() const { return m_apiKeyEnvVar; }
    void setApiKeyEnvVar(const QString& envVar);
    QString effectiveApiKey() const;

    QString model() const { return m_model; }
    void setModel(const QString& model);

    QVariantMap headers() const { return m_headers; }
    void setHeaders(const QVariantMap& headers);

    QVariantMap extraParams() const { return m_extraParams; }
    void setExtraParams(const QVariantMap& params);

    int transferTimeoutMs() const { return m_transferTimeoutMs; }
    void setTransferTimeoutMs(int timeoutMs);

    int maxToolContinuations() const { return m_maxToolContinuations; }
    void setMaxToolContinuations(int limit);

    QStringList models() const { return m_models; }
    bool isLoadingModels() const { return m_loadingModels; }

    QVariantList mockScript() const { return m_mockScript; }
    void setMockScript(const QVariantList& script);

    int mockChunkDelayMs() const { return m_mockChunkDelayMs; }
    void setMockChunkDelayMs(int delayMs);

    QString lastError() const { return m_lastError; }

    Q_INVOKABLE QJSValue refreshModels();
    Q_INVOKABLE void resetMockScript();
    Q_INVOKABLE static QString defaultUrlForKind(Kind kind);
    Q_INVOKABLE static QString kindName(Kind kind);

    // C++ hooks for custom clients or direct access.
    void setCustomClient(LLMQore::BaseClient* client);
    LLMQore::BaseClient* ensureClient();
    LLMQore::BaseClient* rawClient() const;

signals:
    void kindChanged();
    void urlChanged();
    void apiKeyChanged();
    void apiKeyEnvVarChanged();
    void modelChanged();
    void headersChanged();
    void extraParamsChanged();
    void transferTimeoutMsChanged();
    void maxToolContinuationsChanged();
    void modelsChanged();
    void loadingModelsChanged();
    void mockScriptChanged();
    void mockChunkDelayMsChanged();
    void lastErrorChanged();
    void clientChanged();
    void modelsRefreshed();
    void modelListFailed(const QString& error);

private:
    void rebuildClient();
    void applyConfigToClient();
    void setLastError(const QString& error);

    Kind m_kind = Ollama;
    QString m_url;
    QString m_apiKey;
    QString m_apiKeyEnvVar;
    QString m_model;
    QVariantMap m_headers;
    QVariantMap m_extraParams;
    int m_transferTimeoutMs = 120000;
    int m_maxToolContinuations = 10;
    QStringList m_models;
    bool m_loadingModels = false;
    QVariantList m_mockScript;
    int m_mockChunkDelayMs = 15;
    QString m_lastError;

    QPointer<LLMQore::BaseClient> m_client;
    QPointer<LLMQore::BaseClient> m_customClient;
    QPointer<MockHttpTransport> m_mockTransport;
    bool m_ownsClient = false;
};

} // namespace qmltui::ai
