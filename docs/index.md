# `QmlTui.AI`

Cohesive declarative AI, MCP, ACP, and runtime generative QML add-on for [QmlTui](https://github.com/qmltui/qmltui), built on [LLMQore](https://github.com/Palm1r/llmqore).

## Provided Types (`import QmlTui.AI`)

| Type | Role |
| :--- | :--- |
| `AiProvider` | Configures Ollama, `llama.cpp`, OpenAI Chat/Responses, Claude, Google AI, Mistral, custom C++ clients, or virtual-clock `Mock` backends. |
| `AiSession` | Multi-turn streaming conversation engine exposing C++ `AiMessageModel`, `AiTool` registration, `McpClient` binding, token/TPS telemetry, and async `ExecutionGate` approvals. |
| `AiMessageModel` | C++ `QAbstractListModel` for `ListView` / `Scrollback` delegates (`roleName`, `text`, `thinking`, `toolCalls`, `isStreaming`, `error`, token counts). |
| `AiTool` / `AiToolCall` | Declarative QML tool definitions with shorthand or full JSON Schema normalization, safety classification (`Ai.ReadOnly` / `Ai.Mutating`), and sync/async resolution. |
| `AiApprovalRequest` | Promise-backed approval handle (`approve()`, `approveForSession()`, `deny()`) wired into `LLMQore::ToolsManager::setExecutionGate`. |
| `McpClient` | Connects to `stdio`, Streamable HTTP, or legacy SSE MCP servers and exposes C++ `toolsModel`, `resourcesModel`, and `promptsModel`. |
| `McpServer` | Exposes `AiTool`s over Streamable HTTP (default, TUI-safe) or `stdio`, plus an optional `artifactTarget: ArtifactView` bridge letting external agents push live QmlTui UIs. |
| `AcpAgent` | Hosts external ACP coding agents over `stdio` with promise-backed `AcpPermissionRequest` prompts and opt-in filesystem/terminal providers. |
| `ArtifactView` | `FocusScope`-based runtime `QQmlComponent` host compiling generated QML inside an isolated child `QQmlContext` with import allow-listing, URL-scoped warning capture, timer clamping, and atomic hot-swap (`retainLastGood`). |
| `ArtifactGenerator` | Connects `AiSession` + `ArtifactView` with `render_artifact` and `lookup_qmltui_api` tools and runs a closed-loop self-healing retry cycle through `LLMQore`'s native tool continuation. |
| `AiApprovalBanner` | Ready-made keyboard-navigable (`A` / `S` / `D`) approval bar binding directly to `session.pendingApproval`. |
| `AiStatusBadge` | Compact single-row status indicator showing generator/artifact state, compile latency, heal count, and token usage. |
| `Ai` | Shared enum namespace (`MessageRole`, `MessageStatus`, `ToolSafety`, `ConnectionState`). |

## Quick Example

```qml
pragma ComponentBehavior: Bound

import QmlTui
import QmlTui.Controls
import QmlTui.AI

Terminal {
    id: root
    focus: true

    Keys.onPressed: event => {
        if ((event.modifiers & Qt.ControlModifier) && event.key === Qt.Key_Q) {
            Qt.quit();
            event.accepted = true;
        }
    }

    AiProvider {
        id: provider
        kind: AiProvider.Ollama
        model: "qwen2.5-coder:14b"
    }

    AiSession {
        id: session
        provider: provider
    }

    ArtifactGenerator {
        session: session
        target: artifact
        maxRetries: 3
    }

    ArtifactView {
        id: artifact
        anchors.fill: parent
        allowedImports: ["QmlTui", "QmlTui.Controls"]
        onActionRequested: (name, payload) => console.log("Action:", name, payload)
    }
}
```
