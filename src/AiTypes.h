#pragma once

#include <QObject>
#include <QtQml/qqmlregistration.h>
#include <cstdint>

namespace qmltui::ai {

// Shared enum namespace exposed to QML as `Ai.*`.
class Ai : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Ai is an enum namespace")

public:
    enum MessageRole : uint8_t {
        User = 0,
        Assistant = 1,
        Tool = 2,
        System = 3,
    };
    Q_ENUM(MessageRole)

    enum MessageStatus : uint8_t {
        Streaming = 0,
        Complete = 1,
        Failed = 2,
        Cancelled = 3,
    };
    Q_ENUM(MessageStatus)

    enum ToolSafety : uint8_t {
        ReadOnly = 0,
        Mutating = 1,
    };
    Q_ENUM(ToolSafety)

    enum ConnectionState : uint8_t {
        Disconnected = 0,
        Connecting = 1,
        Connected = 2,
        ConnectionError = 3,
    };
    Q_ENUM(ConnectionState)
};

} // namespace qmltui::ai
