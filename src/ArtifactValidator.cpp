#include "ArtifactValidator.h"

#include <QMetaObject>
#include <QObject>
#include <QRegularExpression>
#include <QUrl>
#include <QVariant>
#include <QmlTui/Core/Items/Item.h>
#include <algorithm>

namespace qmltui::ai {

namespace {

// Replaces comments and string literals with spaces (preserving newlines and
// column offsets) so hazard scans do not misfire on text inside strings/comments.
QString stripCommentsAndStrings(const QString& source, bool keepImportStrings) {
    QString out;
    out.reserve(source.size());

    enum class State { Code, LineComment, BlockComment, DoubleString, SingleString };
    State state = State::Code;
    bool escaped = false;

    const qsizetype n = source.size();
    for (qsizetype i = 0; i < n; ++i) {
        const QChar ch = source.at(i);
        const QChar next = (i + 1 < n) ? source.at(i + 1) : QChar();

        switch (state) {
        case State::Code:
            if (ch == QLatin1Char('/') && next == QLatin1Char('/')) {
                out.append(QLatin1Char(' '));
                out.append(QLatin1Char(' '));
                ++i;
                state = State::LineComment;
            } else if (ch == QLatin1Char('/') && next == QLatin1Char('*')) {
                out.append(QLatin1Char(' '));
                out.append(QLatin1Char(' '));
                ++i;
                state = State::BlockComment;
            } else if (ch == QLatin1Char('"')) {
                out.append(keepImportStrings ? ch : QLatin1Char(' '));
                state = State::DoubleString;
                escaped = false;
            } else if (ch == QLatin1Char('\'')) {
                out.append(keepImportStrings ? ch : QLatin1Char(' '));
                state = State::SingleString;
                escaped = false;
            } else {
                out.append(ch);
            }
            break;

        case State::LineComment:
            if (ch == QLatin1Char('\n')) {
                out.append(QLatin1Char('\n'));
                state = State::Code;
            } else {
                out.append(QLatin1Char(' '));
            }
            break;

        case State::BlockComment:
            if (ch == QLatin1Char('*') && next == QLatin1Char('/')) {
                out.append(QLatin1Char(' '));
                out.append(QLatin1Char(' '));
                ++i;
                state = State::Code;
            } else if (ch == QLatin1Char('\n')) {
                out.append(QLatin1Char('\n'));
            } else {
                out.append(QLatin1Char(' '));
            }
            break;

        case State::DoubleString:
            if (ch == QLatin1Char('\n')) {
                out.append(QLatin1Char('\n'));
                state = State::Code;
            } else if (!escaped && ch == QLatin1Char('"')) {
                out.append(keepImportStrings ? ch : QLatin1Char(' '));
                state = State::Code;
            } else {
                escaped = (!escaped && ch == QLatin1Char('\\'));
                out.append(keepImportStrings ? ch : QLatin1Char(' '));
            }
            break;

        case State::SingleString:
            if (ch == QLatin1Char('\n')) {
                out.append(QLatin1Char('\n'));
                state = State::Code;
            } else if (!escaped && ch == QLatin1Char('\'')) {
                out.append(keepImportStrings ? ch : QLatin1Char(' '));
                state = State::Code;
            } else {
                escaped = (!escaped && ch == QLatin1Char('\\'));
                out.append(keepImportStrings ? ch : QLatin1Char(' '));
            }
            break;
        }
    }

    return out;
}

bool isImportAllowed(const QString& uri, const QStringList& allowedImports) {
    for (const QString& allowed : allowedImports) {
        if (uri == allowed.trimmed()) return true;
    }
    return false;
}

} // namespace

QList<ArtifactDiagnostic> ArtifactValidator::validateSource(const QString& source,
                                                            const QStringList& allowedImports,
                                                            int maxBytes) {
    QList<ArtifactDiagnostic> diags;
    const QString phase = QStringLiteral("validate");

    if (source.trimmed().isEmpty()) {
        diags.append({1, 1, phase, QStringLiteral("QML artifact source is empty.")});
        return diags;
    }

    const qsizetype byteCount = source.toUtf8().size();
    if (maxBytes > 0 && byteCount > maxBytes) {
        diags.append({1, 1, phase,
                      QStringLiteral("QML artifact exceeds maximum size (%1 > %2 bytes).")
                          .arg(byteCount)
                          .arg(maxBytes)});
        return diags;
    }

    const QString noComments = stripCommentsAndStrings(source, true);
    const QString codeOnly = stripCommentsAndStrings(source, false);

    // 1. Validate all import statements.
    static const QRegularExpression importQuotedRe(
        QStringLiteral(R"(^\s*import\s+["']([^"']+)["'])"));
    static const QRegularExpression importUriRe(
        QStringLiteral(R"(^\s*import\s+([A-Za-z_][A-Za-z0-9_.]*))"));

    const QStringList linesWithStrings = noComments.split(QLatin1Char('\n'));
    for (int i = 0; i < linesWithStrings.size(); ++i) {
        const QString& line = linesWithStrings.at(i);
        const int lineNum = i + 1;

        const QRegularExpressionMatch quotedMatch = importQuotedRe.match(line);
        if (quotedMatch.hasMatch()) {
            diags.append(
                {lineNum, 1, phase,
                 QStringLiteral("Quoted path import \"%1\" is disallowed in sandboxed artifacts.")
                     .arg(quotedMatch.captured(1))});
            continue;
        }

        const QRegularExpressionMatch uriMatch = importUriRe.match(line);
        if (uriMatch.hasMatch()) {
            const QString uri = uriMatch.captured(1);
            if (uri == QLatin1String("QtQuick") || uri.startsWith(QLatin1String("QtQuick."))) {
                diags.append(
                    {lineNum, 1, phase,
                     QStringLiteral("Import '%1' is forbidden in QmlTui. Remove QtQuick and use "
                                    "'import QmlTui' and 'import QmlTui.Controls' instead.")
                         .arg(uri)});
            } else if (!isImportAllowed(uri, allowedImports)) {
                diags.append({lineNum, 1, phase,
                              QStringLiteral("Import '%1' is not in allowedImports (%2).")
                                  .arg(uri, allowedImports.join(QStringLiteral(", ")))});
            }
        }
    }

    // 2. Scan code-only text for forbidden APIs and root Terminal declarations.
    static const QRegularExpression quitRe(QStringLiteral(R"(\bQt\s*\.\s*(quit|exit)\s*\()"));
    static const QRegularExpression terminalDeclRe(
        QStringLiteral(R"(^\s*(?:[A-Za-z_][A-Za-z0-9_]*\s*\.\s*)?Terminal\s*\{)"));

    const QStringList codeLines = codeOnly.split(QLatin1Char('\n'));
    for (int i = 0; i < codeLines.size(); ++i) {
        const QString& line = codeLines.at(i);
        const int lineNum = i + 1;

        const QRegularExpressionMatch quitMatch = quitRe.match(line);
        if (quitMatch.hasMatch()) {
            diags.append(
                {lineNum, static_cast<int>(quitMatch.capturedStart()) + 1, phase,
                 QStringLiteral(
                     "Artifacts may not call Qt.%1(). Use artifactHost.emitAction(...) instead.")
                     .arg(quitMatch.captured(1))});
        }

        const QRegularExpressionMatch termMatch = terminalDeclRe.match(line);
        if (termMatch.hasMatch()) {
            diags.append(
                {lineNum, static_cast<int>(termMatch.capturedStart()) + 1, phase,
                 QStringLiteral("Artifact cannot instantiate Terminal. Use an Item, ColumnLayout, "
                                "Rectangle, or Panel as the root component.")});
        }
    }

    return diags;
}

QList<ArtifactDiagnostic> ArtifactValidator::auditObjectTree(QObject* root,
                                                             int minTimerIntervalMs) {
    QList<ArtifactDiagnostic> diags;
    const QString phase = QStringLiteral("audit");

    if (!root) {
        diags.append({1, 1, phase, QStringLiteral("Artifact created a null root object.")});
        return diags;
    }

    if (root->inherits("qmltui::Terminal")) {
        diags.append({1, 1, phase,
                      QStringLiteral("Artifact root cannot be a Terminal; use an Item or Panel.")});
        return diags;
    }

    if (!qobject_cast<qmltui::Item*>(root)) {
        QString className = QString::fromLatin1(root->metaObject()->className());
        className.remove(QRegularExpression(QStringLiteral("_QMLTYPE_\\d+$")));
        diags.append(
            {1, 1, phase,
             QStringLiteral("Artifact root must inherit QmlTui Item, not %1.").arg(className)});
        return diags;
    }

    const int safeMinInterval = std::max(10, minTimerIntervalMs);
    QList<QObject*> nodes = root->findChildren<QObject*>();
    nodes.prepend(root);

    for (QObject* obj : nodes) {
        if (!obj) continue;
        if (obj->inherits("qmltui::Terminal")) {
            diags.append(
                {1, 1, phase,
                 QStringLiteral("Nested Terminal items are disallowed inside artifacts.")});
        }
        if (obj->inherits("qmltui::Loader")) {
            const QUrl src = obj->property("source").toUrl();
            if (!src.isEmpty()) {
                diags.append(
                    {1, 1, phase,
                     QStringLiteral("Loader.source URL '%1' is disallowed inside sandboxed "
                                    "artifacts; use inline sourceComponent instead.")
                         .arg(src.toString())});
            }
        }
        if (obj->inherits("QQmlTimer")) {
            const QVariant intervalVar = obj->property("interval");
            if (intervalVar.isValid() && intervalVar.toInt() < safeMinInterval) {
                obj->setProperty("interval", safeMinInterval);
            }
        }
    }

    return diags;
}

bool ArtifactValidator::detectInteractive(QObject* root, const QString& source) {
    if (root) {
        QList<QObject*> nodes = root->findChildren<QObject*>();
        nodes.prepend(root);
        for (QObject* obj : nodes) {
            if (!obj) continue;
            if (auto* item = qobject_cast<qmltui::Item*>(obj)) {
                if (item->focusPolicy() != Qt::NoFocus) return true;
            }
            if (obj->inherits("qmltui::MouseArea") || obj->inherits("qmltui::Shortcut") ||
                obj->inherits("QQmlTimer") || obj->inherits("qmltui::KeysAttached")) {
                return true;
            }
        }
    }

    if (!source.isEmpty()) {
        const QString codeOnly = stripCommentsAndStrings(source, false);
        static const QRegularExpression interactiveExprRe(
            QStringLiteral(R"(\b(?:artifactHost\s*\.\s*emitAction\s*\(|Keys\s*\.\s*on[A-Z]))"));
        if (interactiveExprRe.match(codeOnly).hasMatch()) return true;
    }

    return false;
}

QVariantList ArtifactValidator::toVariantList(const QList<ArtifactDiagnostic>& diagnostics) {
    QVariantList list;
    list.reserve(diagnostics.size());
    for (const ArtifactDiagnostic& d : diagnostics) {
        list.append(d.toVariantMap());
    }
    return list;
}

QString ArtifactValidator::formatAll(const QList<ArtifactDiagnostic>& diagnostics) {
    QStringList lines;
    lines.reserve(diagnostics.size());
    for (const ArtifactDiagnostic& d : diagnostics) {
        lines.append(d.format());
    }
    return lines.join(QLatin1Char('\n'));
}

} // namespace qmltui::ai
