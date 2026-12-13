#include "ArtifactView.h"

#include <QElapsedTimer>
#include <QQmlComponent>
#include <QQmlContext>
#include <QQmlEngine>
#include <QRegularExpression>
#include <algorithm>
#include <utility>

namespace qmltui::ai {

class ArtifactHostBridge : public QObject {
    Q_OBJECT

public:
    explicit ArtifactHostBridge(ArtifactView* owner) : QObject(owner), m_owner(owner) {}

    Q_INVOKABLE void emitAction(const QString& name, const QVariant& payload = {}) {
        if (m_owner) m_owner->handleHostAction(name, payload);
    }

    Q_INVOKABLE void log(const QString& message) {
        if (m_owner) m_owner->handleHostLog(message);
    }

private:
    QPointer<ArtifactView> m_owner;
};

int ArtifactView::s_nextViewId = 1;

ArtifactView::ArtifactView(QObject* parent)
    : qmltui::FocusScope(parent), m_viewId(s_nextViewId++),
      m_hostBridge(new ArtifactHostBridge(this)) {
    setClip(true);
    setItemFlag(ItemFlag::NonPaintingContainer);
}

ArtifactView::~ArtifactView() {
    if (m_warningsConn) disconnect(m_warningsConn);
    teardownActiveItem();
}

void ArtifactView::classBegin() {
    m_complete = false;
}

void ArtifactView::componentComplete() {
    m_complete = true;
    if (m_autoCompile && !m_source.trimmed().isEmpty()) compile();
}

void ArtifactView::setSource(const QString& source) {
    if (m_source == source) return;
    m_source = source;
    emit sourceChanged();
    if (m_complete && m_autoCompile) {
        if (m_source.trimmed().isEmpty()) {
            clear();
        } else {
            compile();
        }
    }
}

void ArtifactView::setAutoCompile(bool autoCompile) {
    if (m_autoCompile == autoCompile) return;
    m_autoCompile = autoCompile;
    emit autoCompileChanged();
}

void ArtifactView::setTitle(const QString& title) {
    if (m_title == title) return;
    m_title = title;
    emit titleChanged();
}

void ArtifactView::setAllowedImports(const QStringList& imports) {
    if (m_allowedImports == imports) return;
    m_allowedImports = imports;
    emit allowedImportsChanged();
}

void ArtifactView::setContextData(const QVariantMap& data) {
    if (m_contextData == data) return;
    m_contextData = data;
    if (m_activeContext) syncContextData(m_activeContext);
    emit contextDataChanged();
}

void ArtifactView::setRetainLastGood(bool retain) {
    if (m_retainLastGood == retain) return;
    m_retainLastGood = retain;
    emit retainLastGoodChanged();
}

void ArtifactView::setMinTimerIntervalMs(int intervalMs) {
    const int clamped = std::max(10, intervalMs);
    if (m_minTimerIntervalMs == clamped) return;
    m_minTimerIntervalMs = clamped;
    emit minTimerIntervalMsChanged();
}

void ArtifactView::setWidth(int width) {
    qmltui::FocusScope::setWidth(width);
    if (width >= 0 && m_item) m_item->setWidth(width);
}

void ArtifactView::setHeight(int height) {
    qmltui::FocusScope::setHeight(height);
    if (height >= 0 && m_item) m_item->setHeight(height);
}

bool ArtifactView::compileSource(const QString& source) {
    if (m_source != source) {
        m_source = source;
        emit sourceChanged();
    }
    return compile();
}

QVariantList ArtifactView::validate(const QString& source) const {
    return ArtifactValidator::toVariantList(
        ArtifactValidator::validateSource(source, m_allowedImports));
}

QString ArtifactView::extractFencedQml(const QString& text) const {
    static const QRegularExpression fenceRe(QStringLiteral(R"(```(?:qml|QML)\s*\n([\s\S]*?)```)"));
    QRegularExpressionMatchIterator it = fenceRe.globalMatch(text);
    QString last;
    while (it.hasNext()) {
        last = it.next().captured(1).trimmed();
    }
    return last;
}

void ArtifactView::clear() {
    teardownActiveItem();
    m_activeUrl = QUrl();
    setDiagnostics({});
    if (!m_runtimeWarnings.isEmpty()) {
        m_runtimeWarnings.clear();
        emit runtimeWarningsChanged();
    }
    setCompileTimeMs(0);
    setStatus(Null);
}

QString ArtifactView::diagnosticsText() const {
    QStringList parts;
    if (!m_errorString.isEmpty()) parts.append(m_errorString);
    for (const QString& warn : m_runtimeWarnings) {
        parts.append(QStringLiteral("[warning] ") + warn);
    }
    return parts.join(QLatin1Char('\n'));
}

bool ArtifactView::compile() {
    QElapsedTimer timer;
    timer.start();

    setStatus(Compiling);

    // 1. Static security & QmlTui compliance validation.
    const QList<ArtifactDiagnostic> validationErrors =
        ArtifactValidator::validateSource(m_source, m_allowedImports);
    if (!validationErrors.isEmpty()) {
        if (!m_retainLastGood) teardownActiveItem();
        setCompileTimeMs(static_cast<int>(timer.elapsed()));
        setDiagnostics(validationErrors);
        setStatus(Error);
        emit failed(m_errors);
        return false;
    }

    QQmlEngine* engine = qmlEngine(this);
    if (!engine) {
        const QList<ArtifactDiagnostic> noEngine{
            {1, 1, QStringLiteral("compile"),
             QStringLiteral("ArtifactView is not attached to a QQmlEngine.")},
        };
        if (!m_retainLastGood) teardownActiveItem();
        setCompileTimeMs(static_cast<int>(timer.elapsed()));
        setDiagnostics(noEngine);
        setStatus(Error);
        emit failed(m_errors);
        return false;
    }

    ensureWarningWatcher(engine);

    const QUrl candidateUrl(QStringLiteral("file:///qmltui-artifact/artifact_%1_%2.qml")
                                .arg(m_viewId)
                                .arg(++m_compileSeq));

    // 2. Compile QML in-process via QQmlComponent::setData.
    QQmlComponent component(engine);
    component.setData(m_source.toUtf8(), candidateUrl);

    if (component.isError()) {
        QList<ArtifactDiagnostic> diags;
        for (const QQmlError& err : component.errors()) {
            diags.append({err.line(), err.column(), QStringLiteral("compile"), err.description()});
        }
        if (!m_retainLastGood) teardownActiveItem();
        setCompileTimeMs(static_cast<int>(timer.elapsed()));
        setDiagnostics(diags);
        setStatus(Error);
        emit failed(m_errors);
        return false;
    }

    // 3. Instantiate inside an isolated child QQmlContext rooted at rootContext()
    //    so generated QML cannot access host file ids or sibling internals.
    auto* candidateContext = new QQmlContext(engine->rootContext(), this);
    candidateContext->setContextProperty(QStringLiteral("artifactHost"), m_hostBridge);
    syncContextData(candidateContext);

    m_compilePhaseWarnings.clear();
    m_compilingUrl = candidateUrl;
    m_isCompilingNow = true;

    QObject* rawObj = component.beginCreate(candidateContext);
    if (!rawObj) {
        m_isCompilingNow = false;
        m_compilingUrl = QUrl();
        delete candidateContext;

        QList<ArtifactDiagnostic> diags;
        for (const QQmlError& err : component.errors()) {
            diags.append(
                {err.line(), err.column(), QStringLiteral("instantiate"), err.description()});
        }
        if (diags.isEmpty()) {
            diags.append({1, 1, QStringLiteral("instantiate"),
                          QStringLiteral("QQmlComponent::beginCreate() returned null.")});
        }
        if (!m_retainLastGood) teardownActiveItem();
        setCompileTimeMs(static_cast<int>(timer.elapsed()));
        setDiagnostics(diags);
        setStatus(Error);
        emit failed(m_errors);
        return false;
    }

    qmltui::Item* candidateItem = qobject_cast<qmltui::Item*>(rawObj);
    if (!candidateItem || rawObj->inherits("qmltui::Terminal")) {
        component.completeCreate();
        m_isCompilingNow = false;
        m_compilingUrl = QUrl();

        const QList<ArtifactDiagnostic> audit =
            ArtifactValidator::auditObjectTree(rawObj, m_minTimerIntervalMs);
        delete rawObj;
        delete candidateContext;

        if (!m_retainLastGood) teardownActiveItem();
        setCompileTimeMs(static_cast<int>(timer.elapsed()));
        setDiagnostics(audit);
        setStatus(Error);
        emit failed(m_errors);
        return false;
    }

    // Parent and size BEFORE completeCreate() so `anchors.fill: parent` and
    // `parent.width` bindings evaluate with valid geometry on frame 0.
    const bool forcedWidth = hasExplicitWidth();
    const bool forcedHeight = hasExplicitHeight();
    candidateItem->setParentItem(this);
    candidateItem->setX(0);
    candidateItem->setY(0);
    syncItemSize(candidateItem);
    QQmlEngine::setObjectOwnership(candidateItem, QQmlEngine::CppOwnership);

    component.completeCreate();
    m_isCompilingNow = false;
    m_compilingUrl = QUrl();

    const int initialExplicitWidth =
        (!forcedWidth && candidateItem->hasExplicitWidth()) ? candidateItem->width() : 0;
    const int initialExplicitHeight =
        (!forcedHeight && candidateItem->hasExplicitHeight()) ? candidateItem->height() : 0;

    QList<ArtifactDiagnostic> postErrors;
    if (component.isError()) {
        for (const QQmlError& err : component.errors()) {
            postErrors.append(
                {err.line(), err.column(), QStringLiteral("instantiate"), err.description()});
        }
    }
    postErrors.append(ArtifactValidator::auditObjectTree(candidateItem, m_minTimerIntervalMs));
    postErrors.append(m_compilePhaseWarnings);

    if (!postErrors.isEmpty()) {
        candidateItem->setParentItem(nullptr);
        delete candidateItem;
        delete candidateContext;

        if (!m_retainLastGood) teardownActiveItem();
        setCompileTimeMs(static_cast<int>(timer.elapsed()));
        setDiagnostics(postErrors);
        setStatus(Error);
        emit failed(m_errors);
        return false;
    }

    const bool detectedInteractive = ArtifactValidator::detectInteractive(candidateItem, m_source);

    // 4. Atomic swap: retire the previous item & context only after the new one succeeds.
    teardownActiveItem();

    m_item = candidateItem;
    m_itemInitialExplicitWidth = initialExplicitWidth;
    m_itemInitialExplicitHeight = initialExplicitHeight;
    m_activeContext = candidateContext;
    m_activeUrl = candidateUrl;

    m_itemConnections.append(connect(candidateItem, &qmltui::Item::implicitWidthChanged, this,
                                     [this]() { syncImplicitSize(); }));
    m_itemConnections.append(connect(candidateItem, &qmltui::Item::implicitHeightChanged, this,
                                     [this]() { syncImplicitSize(); }));
    m_itemConnections.append(connect(candidateItem, &QObject::destroyed, this, [this]() {
        m_item.clear();
        m_itemInitialExplicitWidth = 0;
        m_itemInitialExplicitHeight = 0;
        m_itemConnections.clear();
        setInteractive(false);
        syncImplicitSize();
        emit itemChanged();
    }));

    syncImplicitSize();
    syncItemSize(candidateItem);
    setInteractive(detectedInteractive);
    if (!m_runtimeWarnings.isEmpty()) {
        m_runtimeWarnings.clear();
        emit runtimeWarningsChanged();
    }
    setDiagnostics({});
    setCompileTimeMs(static_cast<int>(timer.elapsed()));
    engine->trimComponentCache();

    emit itemChanged();
    setStatus(Ready);
    emit compiled();
    return true;
}

void ArtifactView::ensureWarningWatcher(QQmlEngine* engine) {
    if (!engine || m_watchedEngine == engine) return;
    if (m_warningsConn) disconnect(m_warningsConn);
    m_watchedEngine = engine;
    m_warningsConn =
        connect(engine, &QQmlEngine::warnings, this, &ArtifactView::handleEngineWarnings);
}

void ArtifactView::handleEngineWarnings(const QList<QQmlError>& warnings) {
    for (const QQmlError& warn : warnings) {
        if (m_isCompilingNow && warn.url() == m_compilingUrl) {
            m_compilePhaseWarnings.append(
                {warn.line(), warn.column(), QStringLiteral("runtime"), warn.description()});
            continue;
        }
        if (!m_activeUrl.isEmpty() && warn.url() == m_activeUrl) {
            const QString formatted = QStringLiteral("line %1:%2: %3")
                                          .arg(warn.line())
                                          .arg(warn.column() > 0 ? warn.column() : 1)
                                          .arg(warn.description());
            if (m_runtimeWarnings.size() >= 64) m_runtimeWarnings.removeFirst();
            m_runtimeWarnings.append(formatted);
            emit runtimeWarningsChanged();
            emit runtimeWarning(formatted);
        }
    }
}

void ArtifactView::syncContextData(QQmlContext* context) {
    if (!context) return;
    for (auto it = m_contextData.constBegin(); it != m_contextData.constEnd(); ++it) {
        if (it.key() == QLatin1String("artifactHost")) continue;
        context->setContextProperty(it.key(), it.value());
    }
}

void ArtifactView::syncImplicitSize() {
    if (!m_item) {
        setImplicitWidth(0);
        setImplicitHeight(0);
        return;
    }
    const int iw =
        m_item->implicitWidth() > 0 ? m_item->implicitWidth() : m_itemInitialExplicitWidth;
    const int ih =
        m_item->implicitHeight() > 0 ? m_item->implicitHeight() : m_itemInitialExplicitHeight;
    setImplicitWidth(iw);
    setImplicitHeight(ih);
}

void ArtifactView::syncItemSize(qmltui::Item* targetItem) const {
    if (!targetItem) return;
    if (hasExplicitWidth()) targetItem->setWidth(width());
    if (hasExplicitHeight()) targetItem->setHeight(height());
}

void ArtifactView::teardownActiveItem() {
    for (const QMetaObject::Connection& conn : std::as_const(m_itemConnections))
        disconnect(conn);
    m_itemConnections.clear();

    if (m_item) {
        QPointer<qmltui::Item> oldItem = m_item;
        m_item.clear();
        oldItem->setParentItem(nullptr);
        oldItem->deleteLater();
    }
    if (m_activeContext) {
        QPointer<QQmlContext> oldCtx = m_activeContext;
        m_activeContext.clear();
        oldCtx->deleteLater();
    }
    m_itemInitialExplicitWidth = 0;
    m_itemInitialExplicitHeight = 0;
    setInteractive(false);
    syncImplicitSize();
}

void ArtifactView::setStatus(Status status) {
    if (m_status == status) return;
    m_status = status;
    emit statusChanged();
}

void ArtifactView::setDiagnostics(const QList<ArtifactDiagnostic>& diagnostics) {
    const QVariantList newList = ArtifactValidator::toVariantList(diagnostics);
    const QString newStr = ArtifactValidator::formatAll(diagnostics);
    if (m_errors == newList && m_errorString == newStr) return;
    m_errors = newList;
    m_errorString = newStr;
    emit errorsChanged();
}

void ArtifactView::setCompileTimeMs(int ms) {
    if (m_compileTimeMs == ms) return;
    m_compileTimeMs = ms;
    emit compileTimeMsChanged();
}

void ArtifactView::setInteractive(bool interactive) {
    if (m_interactive == interactive) return;
    m_interactive = interactive;
    emit interactiveChanged();
}

void ArtifactView::handleHostAction(const QString& name, const QVariant& payload) {
    emit actionRequested(name, payload);
}

void ArtifactView::handleHostLog(const QString& message) {
    emit logMessage(message);
}

} // namespace qmltui::ai

#include "ArtifactView.moc"
