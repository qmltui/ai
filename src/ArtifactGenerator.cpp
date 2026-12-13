#include "ArtifactGenerator.h"

#include <LLMQore/BaseTool.hpp>
#include <LLMQore/FutureUtils.hpp>
#include <QJsonArray>
#include <QJsonObject>
#include <QMetaObject>
#include <QPromise>
#include <QRegularExpression>
#include <QThread>
#include <algorithm>

namespace qmltui::ai {

namespace {

QString extractLastQmlFence(const QString& text) {
    static const QRegularExpression fenceRe(QStringLiteral(R"(```(?:qml|QML)\s*\n([\s\S]*?)```)"));
    QRegularExpressionMatchIterator it = fenceRe.globalMatch(text);
    QString last;
    while (it.hasNext()) {
        last = it.next().captured(1).trimmed();
    }
    return last;
}

} // namespace

class ArtifactGenerator::RenderArtifactTool : public LLMQore::BaseTool {
public:
    explicit RenderArtifactTool(ArtifactGenerator* owner)
        : LLMQore::BaseTool(owner), m_owner(owner) {}

    QString id() const override { return QStringLiteral("render_artifact"); }
    QString displayName() const override { return QStringLiteral("Render QML Artifact"); }
    QString description() const override {
        return QStringLiteral(
            "Compile and mount a live interactive QmlTui QML widget into the target ArtifactView. "
            "Returns compilation/runtime errors if invalid so you can repair and retry.");
    }
    LLMQore::ToolSafety safety() const override { return LLMQore::ToolSafety::ReadOnly; }

    QJsonObject parametersSchema() const override {
        return QJsonObject{
            {QStringLiteral("type"), QStringLiteral("object")},
            {QStringLiteral("properties"),
             QJsonObject{
                 {QStringLiteral("title"),
                  QJsonObject{{QStringLiteral("type"), QStringLiteral("string")},
                              {QStringLiteral("description"),
                               QStringLiteral("Short title for the generated terminal widget")}}},
                 {QStringLiteral("qml"),
                  QJsonObject{{QStringLiteral("type"), QStringLiteral("string")},
                              {QStringLiteral("description"),
                               QStringLiteral("Complete QmlTui QML source code")}}},
                 {QStringLiteral("interactive"),
                  QJsonObject{{QStringLiteral("type"), QStringLiteral("boolean")},
                              {QStringLiteral("description"),
                               QStringLiteral(
                                   "Optional hint: true for interactive controls/dashboards "
                                   "(AltScreen), false for static visual snapshots (Scrollback). "
                                   "Omit to auto-detect from the compiled QML tree.")}}},
             }},
            {QStringLiteral("required"),
             QJsonArray{QStringLiteral("title"), QStringLiteral("qml")}},
        };
    }

    QFuture<LLMQore::ToolResult> executeAsync(const QJsonObject& input) override {
        auto promise = std::make_shared<QPromise<LLMQore::ToolResult>>();
        promise->start();
        QFuture<LLMQore::ToolResult> future = promise->future();

        const QString title = input.value(QStringLiteral("title")).toString();
        const QString qml = input.value(QStringLiteral("qml")).toString();
        std::optional<bool> explicitInteractive;
        const QJsonValue interactiveVal = input.value(QStringLiteral("interactive"));
        if (interactiveVal.isBool()) explicitInteractive = interactiveVal.toBool();
        QPointer<ArtifactGenerator> owner = m_owner;

        auto run = [owner, title, qml, explicitInteractive, promise]() {
            if (!owner) {
                promise->addResult(
                    LLMQore::ToolResult::error(QStringLiteral("ArtifactGenerator was destroyed")));
                promise->finish();
                return;
            }
            bool isError = false;
            const QString msg =
                owner->handleRenderToolCall(title, qml, explicitInteractive, &isError);
            promise->addResult(isError ? LLMQore::ToolResult::error(msg)
                                       : LLMQore::ToolResult::text(msg));
            promise->finish();
        };

        if (owner && QThread::currentThread() != owner->thread()) {
            QMetaObject::invokeMethod(owner, std::move(run), Qt::QueuedConnection);
        } else {
            run();
        }
        return future;
    }

private:
    QPointer<ArtifactGenerator> m_owner;
};

class ArtifactGenerator::LookupApiTool : public LLMQore::BaseTool {
public:
    explicit LookupApiTool(ArtifactGenerator* owner) : LLMQore::BaseTool(owner), m_owner(owner) {}

    QString id() const override { return QStringLiteral("lookup_qmltui_api"); }
    QString displayName() const override { return QStringLiteral("Lookup QmlTui API"); }
    QString description() const override {
        return QStringLiteral(
            "Look up properties, enums, and valid QML usage for a QmlTui component "
            "(pass 'all' to list available types).");
    }
    LLMQore::ToolSafety safety() const override { return LLMQore::ToolSafety::ReadOnly; }

    QJsonObject parametersSchema() const override {
        return QJsonObject{
            {QStringLiteral("type"), QStringLiteral("object")},
            {QStringLiteral("properties"),
             QJsonObject{
                 {QStringLiteral("typeName"),
                  QJsonObject{{QStringLiteral("type"), QStringLiteral("string")},
                              {QStringLiteral("description"),
                               QStringLiteral("Component type name or 'all'")}}},
             }},
            {QStringLiteral("required"), QJsonArray{QStringLiteral("typeName")}},
        };
    }

    QFuture<LLMQore::ToolResult> executeAsync(const QJsonObject& input) override {
        const QString typeName = input.value(QStringLiteral("typeName")).toString();
        const QString doc =
            m_owner ? m_owner->lookupCatalog(typeName) : ArtifactCatalog::lookupBuiltin(typeName);
        return LLMQore::readyFuture(LLMQore::ToolResult::text(doc));
    }

private:
    QPointer<ArtifactGenerator> m_owner;
};

ArtifactGenerator::ArtifactGenerator(QObject* parent)
    : QObject(parent), m_renderTool(new RenderArtifactTool(this)),
      m_lookupTool(new LookupApiTool(this)) {}

ArtifactGenerator::~ArtifactGenerator() {
    detachSession();
}

void ArtifactGenerator::setSession(AiSession* session) {
    if (m_session == session) return;
    detachSession();
    m_session = session;
    attachSession();
    emit sessionChanged();
}

void ArtifactGenerator::setTarget(ArtifactView* target) {
    if (m_target == target) return;
    for (const QMetaObject::Connection& conn : std::as_const(m_targetConns))
        disconnect(conn);
    m_targetConns.clear();

    m_target = target;
    if (m_target) {
        m_targetConns.append(connect(m_target, &ArtifactView::allowedImportsChanged, this,
                                     &ArtifactGenerator::syncPromptSection));
    }
    syncPromptSection();
    emit targetChanged();
}

void ArtifactGenerator::setMaxRetries(int maxRetries) {
    const int clamped = std::max(0, maxRetries);
    if (m_maxRetries == clamped) return;
    m_maxRetries = clamped;
    emit maxRetriesChanged();
}

void ArtifactGenerator::setExtraInstructions(const QString& instructions) {
    if (m_extraInstructions == instructions) return;
    m_extraInstructions = instructions;
    syncPromptSection();
    emit extraInstructionsChanged();
}

void ArtifactGenerator::setContextSchema(const QVariantMap& schema) {
    if (m_contextSchema == schema) return;
    m_contextSchema = schema;
    syncPromptSection();
    emit contextSchemaChanged();
}

void ArtifactGenerator::setAutoRegisterTools(bool autoRegister) {
    if (m_autoRegisterTools == autoRegister) return;
    m_autoRegisterTools = autoRegister;
    if (m_session) {
        if (m_autoRegisterTools) {
            m_session->registerCppTool(m_renderTool);
            m_session->registerCppTool(m_lookupTool);
        } else {
            m_session->unregisterCppTool(m_renderTool->id());
            m_session->unregisterCppTool(m_lookupTool->id());
        }
    }
    emit autoRegisterToolsChanged();
}

void ArtifactGenerator::setExtractFencedQmlFallback(bool enable) {
    if (m_extractFencedQmlFallback == enable) return;
    m_extractFencedQmlFallback = enable;
    emit extractFencedQmlFallbackChanged();
}

void ArtifactGenerator::registerCatalogEntry(const QString& typeName,
                                             const QString& documentation) {
    m_catalog.registerEntry(typeName, documentation);
}

QString ArtifactGenerator::lookupCatalog(const QString& typeName) const {
    return m_catalog.lookup(typeName);
}

void ArtifactGenerator::reset() {
    m_renderedThisTurn = false;
    setHealAttempts(0);
    setLastDiagnostics({});
    setState(Idle);
}

void ArtifactGenerator::attachSession() {
    if (!m_session) return;

    if (m_autoRegisterTools) {
        m_session->registerCppTool(m_renderTool);
        m_session->registerCppTool(m_lookupTool);
    }
    syncPromptSection();

    m_sessionConns.append(connect(m_session, &AiSession::busyChanged, this, [this]() {
        if (m_session && m_session->isBusy()) {
            m_renderedThisTurn = false;
            setHealAttempts(0);
            setLastDiagnostics({});
            setState(Generating);
        }
    }));
    m_sessionConns.append(connect(m_session, &AiSession::turnCompleted, this,
                                  &ArtifactGenerator::handleTurnCompleted));
    m_sessionConns.append(
        connect(m_session, &AiSession::errorOccurred, this, [this](const QString& err) {
            if (m_state == Generating || m_state == Compiling || m_state == Healing) {
                setLastDiagnostics(err);
                setState(Failed);
            }
        }));
}

void ArtifactGenerator::detachSession() {
    for (const QMetaObject::Connection& conn : std::as_const(m_sessionConns))
        disconnect(conn);
    m_sessionConns.clear();
    if (m_session) {
        m_session->unregisterCppTool(m_renderTool->id());
        m_session->unregisterCppTool(m_lookupTool->id());
        m_session->removeSystemPromptSection(QStringLiteral("artifact_generator"));
    }
}

void ArtifactGenerator::syncPromptSection() {
    if (!m_session) return;
    const QStringList imports =
        m_target ? m_target->allowedImports()
                 : QStringList{QStringLiteral("QmlTui"), QStringLiteral("QmlTui.Controls")};
    m_session->setSystemPromptSection(
        QStringLiteral("artifact_generator"),
        ArtifactCatalog::compactSystemPrompt(imports, m_contextSchema, m_extraInstructions));
}

QString ArtifactGenerator::handleRenderToolCall(const QString& title, const QString& qml,
                                                std::optional<bool> explicitInteractive,
                                                bool* isError) {
    if (!m_target) {
        if (isError) *isError = true;
        setState(Failed);
        return QStringLiteral("No ArtifactView target assigned to ArtifactGenerator.");
    }

    setState(Compiling);
    setLastGeneratedSource(qml);
    if (!title.isEmpty()) setLastArtifactTitle(title);

    if (m_target->compileSource(qml)) {
        if (!title.isEmpty()) m_target->setTitle(title);
        const bool interactive = explicitInteractive.value_or(m_target->isInteractive());
        setLastArtifactInteractive(interactive);
        m_renderedThisTurn = true;
        setLastDiagnostics({});
        setState(Ready);
        emit artifactReady(m_lastArtifactTitle, qml);
        if (isError) *isError = false;
        return QStringLiteral("OK: Artifact '%1' compiled and mounted in %2 ms with 0 errors (%3).")
            .arg(m_lastArtifactTitle.isEmpty() ? QStringLiteral("Untitled") : m_lastArtifactTitle)
            .arg(m_target->compileTimeMs())
            .arg(interactive ? QStringLiteral("interactive") : QStringLiteral("snapshot"));
    }

    const QVariantList errs = m_target->errors();
    const QString diag = m_target->diagnosticsText();
    setLastDiagnostics(diag);

    const int nextAttempt = m_healAttempts + 1;
    setHealAttempts(nextAttempt);

    if (isError) *isError = true;

    if (nextAttempt <= m_maxRetries) {
        setState(Healing);
        emit healingAttempted(nextAttempt, errs);

        QString feedback =
            QStringLiteral("Error compiling QML artifact (attempt %1/%2):\n%3\n\n"
                           "Fix every diagnostic above and call render_artifact again.")
                .arg(nextAttempt)
                .arg(m_maxRetries)
                .arg(diag);
        const QString hint = ArtifactCatalog::hintForDiagnostics(errs);
        if (!hint.isEmpty()) feedback += QStringLiteral("\n\nQmlTui hints:\n") + hint;
        return feedback;
    }

    setState(Failed);
    emit generationFailed(errs);
    return QStringLiteral(
               "Error: Maximum auto-heal retries (%1) exhausted. Do not call render_artifact "
               "again; summarize the remaining error for the user:\n%2")
        .arg(m_maxRetries)
        .arg(diag);
}

void ArtifactGenerator::handleTurnCompleted(const QString& fullText) {
    if (m_renderedThisTurn || !m_target) {
        if (!m_renderedThisTurn && m_state == Generating) setState(Idle);
        return;
    }

    if (m_extractFencedQmlFallback) {
        const QString fenced = extractLastQmlFence(fullText);
        if (!fenced.isEmpty()) {
            setState(Compiling);
            setLastGeneratedSource(fenced);
            if (m_target->compileSource(fenced)) {
                setLastArtifactInteractive(m_target->isInteractive());
                m_renderedThisTurn = true;
                setLastDiagnostics({});
                setState(Ready);
                emit artifactReady(m_lastArtifactTitle, fenced);
            } else {
                setLastDiagnostics(m_target->diagnosticsText());
                setState(Failed);
                emit generationFailed(m_target->errors());
            }
            return;
        }
    }

    if (m_state == Generating) setState(Idle);
}

void ArtifactGenerator::setState(State state) {
    if (m_state == state) return;
    m_state = state;
    emit stateChanged();
}

void ArtifactGenerator::setHealAttempts(int count) {
    if (m_healAttempts == count) return;
    m_healAttempts = count;
    emit healAttemptsChanged();
}

void ArtifactGenerator::setLastGeneratedSource(const QString& source) {
    if (m_lastGeneratedSource == source) return;
    m_lastGeneratedSource = source;
    emit lastGeneratedSourceChanged();
}

void ArtifactGenerator::setLastArtifactTitle(const QString& title) {
    if (m_lastArtifactTitle == title) return;
    m_lastArtifactTitle = title;
    emit lastArtifactTitleChanged();
}

void ArtifactGenerator::setLastArtifactInteractive(bool interactive) {
    if (m_lastArtifactInteractive == interactive) return;
    m_lastArtifactInteractive = interactive;
    emit lastArtifactInteractiveChanged();
}

void ArtifactGenerator::setLastDiagnostics(const QString& diagnostics) {
    if (m_lastDiagnostics == diagnostics) return;
    m_lastDiagnostics = diagnostics;
    emit lastDiagnosticsChanged();
}

} // namespace qmltui::ai
