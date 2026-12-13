#pragma once

#include <QList>
#include <QString>
#include <QStringList>
#include <QVariantList>
#include <QVariantMap>

class QObject;

namespace qmltui::ai {

struct ArtifactDiagnostic {
    int line = 0;
    int column = 0;
    QString phase;
    QString message;

    QVariantMap toVariantMap() const {
        return QVariantMap{
            {QStringLiteral("line"), line},
            {QStringLiteral("column"), column},
            {QStringLiteral("phase"), phase},
            {QStringLiteral("message"), message},
        };
    }

    QString format() const {
        if (line > 0) {
            return QStringLiteral("[%1] line %2:%3: %4")
                .arg(phase)
                .arg(line)
                .arg(column > 0 ? column : 1)
                .arg(message);
        }
        return QStringLiteral("[%1] %2").arg(phase, message);
    }
};

// Static pre-compile validator and post-instantiation object-tree safety auditor
// for sandboxed runtime QML artifacts.
class ArtifactValidator {
public:
    static constexpr int kDefaultMaxSourceBytes = 256 * 1024;

    static QList<ArtifactDiagnostic> validateSource(const QString& source,
                                                    const QStringList& allowedImports,
                                                    int maxBytes = kDefaultMaxSourceBytes);

    static QList<ArtifactDiagnostic> auditObjectTree(QObject* root, int minTimerIntervalMs);

    static bool detectInteractive(QObject* root, const QString& source);

    static QVariantList toVariantList(const QList<ArtifactDiagnostic>& diagnostics);
    static QString formatAll(const QList<ArtifactDiagnostic>& diagnostics);
};

} // namespace qmltui::ai
