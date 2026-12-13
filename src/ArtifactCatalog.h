#pragma once

#include <QMap>
#include <QString>
#include <QStringList>
#include <QVariantList>
#include <QVariantMap>

namespace qmltui::ai {

// Embedded QmlTui QML API catalog providing compact LLM system instructions,
// on-demand per-type lookup docs, and diagnostic-specific self-healing hints.
class ArtifactCatalog {
public:
    void registerEntry(const QString& typeName, const QString& documentation);
    void clearCustomEntries();

    QString lookup(const QString& typeName) const;
    QStringList typeNames() const;

    static QString lookupBuiltin(const QString& typeName);
    static QStringList builtinTypeNames();

    static QString compactSystemPrompt(const QStringList& allowedImports,
                                       const QVariantMap& contextSchema,
                                       const QString& extraInstructions = {});

    static QString hintForDiagnostics(const QVariantList& errors);

private:
    QMap<QString, QString> m_customEntries;
};

} // namespace qmltui::ai
