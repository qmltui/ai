#pragma once

#include "AiSession.h"
#include "ArtifactCatalog.h"
#include "ArtifactView.h"

#include <QList>
#include <QMetaObject>
#include <QObject>
#include <QPointer>
#include <QString>
#include <QVariantList>
#include <QVariantMap>
#include <QtQml/qqmlregistration.h>
#include <cstdint>
#include <optional>

namespace LLMQore {
class BaseTool;
}

namespace qmltui::ai {

// Connects an AiSession and an ArtifactView, registering `render_artifact` and
// `lookup_qmltui_api` tools and orchestrating a closed-loop self-healing retry
// cycle via LLMQore's native tool-continuation pipeline.
class ArtifactGenerator : public QObject {
    Q_OBJECT
    QML_ELEMENT

    Q_PROPERTY(qmltui::ai::AiSession* session READ session WRITE setSession NOTIFY sessionChanged)
    Q_PROPERTY(qmltui::ai::ArtifactView* target READ target WRITE setTarget NOTIFY targetChanged)
    Q_PROPERTY(int maxRetries READ maxRetries WRITE setMaxRetries NOTIFY maxRetriesChanged)
    Q_PROPERTY(QString extraInstructions READ extraInstructions WRITE setExtraInstructions NOTIFY
                   extraInstructionsChanged)
    Q_PROPERTY(QVariantMap contextSchema READ contextSchema WRITE setContextSchema NOTIFY
                   contextSchemaChanged)
    Q_PROPERTY(bool autoRegisterTools READ autoRegisterTools WRITE setAutoRegisterTools NOTIFY
                   autoRegisterToolsChanged)
    Q_PROPERTY(bool extractFencedQmlFallback READ extractFencedQmlFallback WRITE
                   setExtractFencedQmlFallback NOTIFY extractFencedQmlFallbackChanged)
    Q_PROPERTY(State state READ state NOTIFY stateChanged)
    Q_PROPERTY(int healAttempts READ healAttempts NOTIFY healAttemptsChanged)
    Q_PROPERTY(
        QString lastGeneratedSource READ lastGeneratedSource NOTIFY lastGeneratedSourceChanged)
    Q_PROPERTY(QString lastArtifactTitle READ lastArtifactTitle NOTIFY lastArtifactTitleChanged)
    Q_PROPERTY(bool lastArtifactInteractive READ lastArtifactInteractive NOTIFY
                   lastArtifactInteractiveChanged)
    Q_PROPERTY(QString lastDiagnostics READ lastDiagnostics NOTIFY lastDiagnosticsChanged)

public:
    enum State : uint8_t {
        Idle = 0,
        Generating = 1,
        Compiling = 2,
        Healing = 3,
        Ready = 4,
        Failed = 5,
    };
    Q_ENUM(State)

    explicit ArtifactGenerator(QObject* parent = nullptr);
    ~ArtifactGenerator() override;

    AiSession* session() const { return m_session.data(); }
    void setSession(AiSession* session);

    ArtifactView* target() const { return m_target.data(); }
    void setTarget(ArtifactView* target);

    int maxRetries() const { return m_maxRetries; }
    void setMaxRetries(int maxRetries);

    QString extraInstructions() const { return m_extraInstructions; }
    void setExtraInstructions(const QString& instructions);

    QVariantMap contextSchema() const { return m_contextSchema; }
    void setContextSchema(const QVariantMap& schema);

    bool autoRegisterTools() const { return m_autoRegisterTools; }
    void setAutoRegisterTools(bool autoRegister);

    bool extractFencedQmlFallback() const { return m_extractFencedQmlFallback; }
    void setExtractFencedQmlFallback(bool enable);

    State state() const { return m_state; }
    int healAttempts() const { return m_healAttempts; }
    QString lastGeneratedSource() const { return m_lastGeneratedSource; }
    QString lastArtifactTitle() const { return m_lastArtifactTitle; }
    bool lastArtifactInteractive() const { return m_lastArtifactInteractive; }
    QString lastDiagnostics() const { return m_lastDiagnostics; }

    Q_INVOKABLE void registerCatalogEntry(const QString& typeName, const QString& documentation);
    Q_INVOKABLE QString lookupCatalog(const QString& typeName) const;
    Q_INVOKABLE void reset();

signals:
    void sessionChanged();
    void targetChanged();
    void maxRetriesChanged();
    void extraInstructionsChanged();
    void contextSchemaChanged();
    void autoRegisterToolsChanged();
    void extractFencedQmlFallbackChanged();
    void stateChanged();
    void healAttemptsChanged();
    void lastGeneratedSourceChanged();
    void lastArtifactTitleChanged();
    void lastArtifactInteractiveChanged();
    void lastDiagnosticsChanged();

    void artifactReady(const QString& title, const QString& source);
    void healingAttempted(int attempt, const QVariantList& errors);
    void generationFailed(const QVariantList& errors);

private:
    class RenderArtifactTool;
    class LookupApiTool;

    void attachSession();
    void detachSession();
    void syncPromptSection();
    void setState(State state);
    void setHealAttempts(int count);
    void setLastGeneratedSource(const QString& source);
    void setLastArtifactTitle(const QString& title);
    void setLastArtifactInteractive(bool interactive);
    void setLastDiagnostics(const QString& diagnostics);
    QString handleRenderToolCall(const QString& title, const QString& qml,
                                 std::optional<bool> explicitInteractive, bool* isError);
    void handleTurnCompleted(const QString& fullText);

    QPointer<AiSession> m_session;
    QPointer<ArtifactView> m_target;
    QList<QMetaObject::Connection> m_sessionConns;
    QList<QMetaObject::Connection> m_targetConns;

    int m_maxRetries = 3;
    QString m_extraInstructions;
    QVariantMap m_contextSchema;
    bool m_autoRegisterTools = true;
    bool m_extractFencedQmlFallback = true;

    State m_state = Idle;
    int m_healAttempts = 0;
    bool m_renderedThisTurn = false;
    QString m_lastGeneratedSource;
    QString m_lastArtifactTitle;
    bool m_lastArtifactInteractive = false;
    QString m_lastDiagnostics;

    ArtifactCatalog m_catalog;
    RenderArtifactTool* m_renderTool = nullptr;
    LookupApiTool* m_lookupTool = nullptr;
};

} // namespace qmltui::ai
