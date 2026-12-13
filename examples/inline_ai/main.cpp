#include "SampleMetrics.h"

#include <QCommandLineOption>
#include <QCommandLineParser>
#include <QCoreApplication>
#include <QDir>
#include <QQmlApplicationEngine>
#include <QmlTui/Core/Engine/QtMessageRouting.h>

int main(int argc, char* argv[]) {
    QCoreApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("ai_inline"));
    app.setApplicationVersion(QStringLiteral("0.6.0"));

    QCommandLineParser parser;
    parser.setApplicationDescription(QStringLiteral(
        "QmlTui.AI Hybrid Inline Chat + Scrollback QML Snapshots + AltScreen Interactive "
        "Artifacts example (supports LLM providers and external ACP agents)"));
    parser.addHelpOption();
    parser.addVersionOption();

    QCommandLineOption providerOpt(
        {QStringLiteral("p"), QStringLiteral("provider")},
        QStringLiteral("Provider: mock, ollama, llamacpp, openai, claude, google, mistral"),
        QStringLiteral("provider"), QStringLiteral("mock"));
    QCommandLineOption modelOpt({QStringLiteral("m"), QStringLiteral("model")},
                                QStringLiteral("Model identifier"), QStringLiteral("model"));
    QCommandLineOption urlOpt({QStringLiteral("u"), QStringLiteral("url")},
                              QStringLiteral("Custom provider base URL"), QStringLiteral("url"));
    QCommandLineOption acpOpt(
        QStringLiteral("acp"),
        QStringLiteral("Launch an ACP agent executable over stdio (e.g. gemini, claude-code-acp, "
                       "opencode)"),
        QStringLiteral("command"));
    QCommandLineOption acpArgOpt(
        QStringLiteral("acp-arg"),
        QStringLiteral("Argument passed to the ACP agent (repeatable; positional args after -- "
                       "are also forwarded)"),
        QStringLiteral("arg"));
    QCommandLineOption cwdOpt(QStringLiteral("cwd"),
                              QStringLiteral("Working directory for ACP agent"),
                              QStringLiteral("dir"));
    QCommandLineOption allowFsOpt(QStringLiteral("allow-fs"),
                                  QStringLiteral("Enable ACP client filesystem capability"));
    QCommandLineOption allowTermOpt(QStringLiteral("allow-terminal"),
                                    QStringLiteral("Enable ACP client terminal capability"));

    parser.addOption(providerOpt);
    parser.addOption(modelOpt);
    parser.addOption(urlOpt);
    parser.addOption(acpOpt);
    parser.addOption(acpArgOpt);
    parser.addOption(cwdOpt);
    parser.addOption(allowFsOpt);
    parser.addOption(allowTermOpt);
    parser.process(app);

    QStringList acpArgs = parser.values(acpArgOpt);
    acpArgs.append(parser.positionalArguments());
    const QString cwd = parser.value(cwdOpt).isEmpty() ? QDir::currentPath() : parser.value(cwdOpt);

    AppConfig::setCliArgs(parser.value(providerOpt).toLower(), parser.value(modelOpt),
                          parser.value(urlOpt), parser.value(acpOpt), acpArgs, cwd,
                          parser.isSet(allowFsOpt), parser.isSet(allowTermOpt));

    // In Terminal.Inline mode, suppress unpostprocessed TTY stderr writes from
    // llmqore/Qt debug logs while still honoring QMLTUI_LOG_FILE.
    auto messageRouting = qmltui::QtMessageRouting::install([](const qmltui::QtMessage&) {});

    QQmlApplicationEngine engine;
    engine.loadFromModule("AiInlineExample", "Main");
    if (engine.rootObjects().isEmpty()) {
        return -1;
    }
    return app.exec();
}
