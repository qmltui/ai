#pragma once

#include "ArtifactValidator.h"

#include <QElapsedTimer>
#include <QList>
#include <QMetaObject>
#include <QPointer>
#include <QQmlError>
#include <QQmlParserStatus>
#include <QString>
#include <QStringList>
#include <QUrl>
#include <QVariantList>
#include <QVariantMap>
#include <QmlTui/Core/Items/FocusScope.h>
#include <QtQml/qqmlregistration.h>
#include <cstdint>

class QQmlComponent;
class QQmlContext;
class QQmlEngine;

namespace qmltui::ai {

class ArtifactHostBridge;

// Sandboxed runtime QML host item that compiles and mounts live QmlTui widgets
// inside an isolated child QQmlContext with import validation, URL-scoped
// warning capture, timer clamping, and atomic hot-swapping.
class ArtifactView : public qmltui::FocusScope, public QQmlParserStatus {
    Q_OBJECT
    QML_ELEMENT
    Q_INTERFACES(QQmlParserStatus)

    Q_PROPERTY(QString source READ source WRITE setSource NOTIFY sourceChanged)
    Q_PROPERTY(bool autoCompile READ autoCompile WRITE setAutoCompile NOTIFY autoCompileChanged)
    Q_PROPERTY(QString title READ title WRITE setTitle NOTIFY titleChanged)
    Q_PROPERTY(QStringList allowedImports READ allowedImports WRITE setAllowedImports NOTIFY
                   allowedImportsChanged)
    Q_PROPERTY(
        QVariantMap contextData READ contextData WRITE setContextData NOTIFY contextDataChanged)
    Q_PROPERTY(bool retainLastGood READ retainLastGood WRITE setRetainLastGood NOTIFY
                   retainLastGoodChanged)
    Q_PROPERTY(int minTimerIntervalMs READ minTimerIntervalMs WRITE setMinTimerIntervalMs NOTIFY
                   minTimerIntervalMsChanged)
    Q_PROPERTY(Status status READ status NOTIFY statusChanged)
    Q_PROPERTY(qmltui::Item* item READ item NOTIFY itemChanged)
    Q_PROPERTY(QVariantList errors READ errors NOTIFY errorsChanged)
    Q_PROPERTY(QString errorString READ errorString NOTIFY errorsChanged)
    Q_PROPERTY(QStringList runtimeWarnings READ runtimeWarnings NOTIFY runtimeWarningsChanged)
    Q_PROPERTY(int compileTimeMs READ compileTimeMs NOTIFY compileTimeMsChanged)
    Q_PROPERTY(bool interactive READ isInteractive NOTIFY interactiveChanged)

public:
    enum Status : uint8_t {
        Null = 0,
        Compiling = 1,
        Ready = 2,
        Error = 3,
    };
    Q_ENUM(Status)

    explicit ArtifactView(QObject* parent = nullptr);
    ~ArtifactView() override;

    void classBegin() override;
    void componentComplete() override;

    QString source() const { return m_source; }
    void setSource(const QString& source);

    bool autoCompile() const { return m_autoCompile; }
    void setAutoCompile(bool autoCompile);

    QString title() const { return m_title; }
    void setTitle(const QString& title);

    QStringList allowedImports() const { return m_allowedImports; }
    void setAllowedImports(const QStringList& imports);

    QVariantMap contextData() const { return m_contextData; }
    void setContextData(const QVariantMap& data);

    bool retainLastGood() const { return m_retainLastGood; }
    void setRetainLastGood(bool retain);

    int minTimerIntervalMs() const { return m_minTimerIntervalMs; }
    void setMinTimerIntervalMs(int intervalMs);

    Status status() const { return m_status; }
    qmltui::Item* item() const { return m_item.data(); }
    QVariantList errors() const { return m_errors; }
    QString errorString() const { return m_errorString; }
    QStringList runtimeWarnings() const { return m_runtimeWarnings; }
    int compileTimeMs() const { return m_compileTimeMs; }
    bool isInteractive() const { return m_interactive; }

    void setWidth(int width) override;
    void setHeight(int height) override;

    Q_INVOKABLE bool compile();
    Q_INVOKABLE bool compileSource(const QString& source);
    Q_INVOKABLE QVariantList validate(const QString& source) const;
    Q_INVOKABLE QString extractFencedQml(const QString& text) const;
    Q_INVOKABLE void clear();
    Q_INVOKABLE QString diagnosticsText() const;

signals:
    void sourceChanged();
    void autoCompileChanged();
    void titleChanged();
    void allowedImportsChanged();
    void contextDataChanged();
    void retainLastGoodChanged();
    void minTimerIntervalMsChanged();
    void statusChanged();
    void itemChanged();
    void errorsChanged();
    void runtimeWarningsChanged();
    void compileTimeMsChanged();
    void interactiveChanged();

    void compiled();
    void failed(const QVariantList& errors);
    void runtimeWarning(const QString& warning);
    void actionRequested(const QString& name, const QVariant& payload);
    void logMessage(const QString& message);

private:
    friend class ArtifactHostBridge;

    void ensureWarningWatcher(QQmlEngine* engine);
    void handleEngineWarnings(const QList<QQmlError>& warnings);
    void syncContextData(QQmlContext* context);
    void syncImplicitSize();
    void syncItemSize(qmltui::Item* targetItem) const;
    void teardownActiveItem();
    void setStatus(Status status);
    void setDiagnostics(const QList<ArtifactDiagnostic>& diagnostics);
    void setCompileTimeMs(int ms);
    void setInteractive(bool interactive);
    void handleHostAction(const QString& name, const QVariant& payload);
    void handleHostLog(const QString& message);

    static int s_nextViewId;

    int m_viewId = 0;
    int m_compileSeq = 0;
    bool m_complete = true;

    QString m_source;
    bool m_autoCompile = true;
    QString m_title;
    QStringList m_allowedImports{
        QStringLiteral("QmlTui"), QStringLiteral("QmlTui.Core"),  QStringLiteral("QmlTui.Controls"),
        QStringLiteral("QtQml"),  QStringLiteral("QtQml.Models"),
    };
    QVariantMap m_contextData;
    bool m_retainLastGood = true;
    int m_minTimerIntervalMs = 50;

    Status m_status = Null;
    QVariantList m_errors;
    QString m_errorString;
    QStringList m_runtimeWarnings;
    int m_compileTimeMs = 0;
    bool m_interactive = false;
    int m_itemInitialExplicitWidth = 0;
    int m_itemInitialExplicitHeight = 0;

    ArtifactHostBridge* m_hostBridge = nullptr;
    QPointer<qmltui::Item> m_item;
    QPointer<QQmlContext> m_activeContext;
    QList<QMetaObject::Connection> m_itemConnections;

    QPointer<QQmlEngine> m_watchedEngine;
    QMetaObject::Connection m_warningsConn;
    QUrl m_activeUrl;
    QUrl m_compilingUrl;
    bool m_isCompilingNow = false;
    QList<ArtifactDiagnostic> m_compilePhaseWarnings;
};

} // namespace qmltui::ai
