#include "SampleMetrics.h"

#include <QCommandLineOption>
#include <QCommandLineParser>
#include <QCoreApplication>
#include <QQmlApplicationEngine>

int main(int argc, char* argv[]) {
    QCoreApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("ai_hello"));
    app.setApplicationVersion(QStringLiteral("0.6.0"));

    QCommandLineParser parser;
    parser.setApplicationDescription(
        QStringLiteral("QmlTui.AI Live Artifact Studio example (Mock offline default or live "
                       "Ollama/llama.cpp/OpenAI/Claude/Google/Mistral providers)"));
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
    parser.addOption(providerOpt);
    parser.addOption(modelOpt);
    parser.addOption(urlOpt);
    parser.process(app);

    AppConfig::setCliArgs(parser.value(providerOpt).toLower(), parser.value(modelOpt),
                          parser.value(urlOpt));

    QQmlApplicationEngine engine;
    engine.loadFromModule("AiHelloExample", "Main");
    if (engine.rootObjects().isEmpty()) {
        return -1;
    }
    return app.exec();
}
