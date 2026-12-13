# Guides & Patterns

## 1. Configuring Providers & Keeping API Keys Out of QML

Never hardcode secrets in `.qml` files. Set `apiKeyEnvVar` so `AiProvider` reads the key from the process environment:

```qml
AiProvider {
    id: claude
    kind: AiProvider.Claude
    apiKeyEnvVar: "ANTHROPIC_API_KEY"
    model: "claude-sonnet-4-20250514"
}
```

For local models (`AiProvider.Ollama` or `AiProvider.LlamaCpp`), `url` defaults automatically to `http://localhost:11434` and `http://localhost:8080`. Call `provider.refreshModels()` to populate `provider.models`.

## 2. Declarative Tools & Safe Approval Gating

Declare `AiTool` items directly inside `AiSession`. Tools marked `safety: Ai.ReadOnly` auto-approve by default; tools marked `safety: Ai.Mutating` pause inside `LLMQore::ToolsManager`'s `ExecutionGate` and expose `session.pendingApproval`:

```qml
AiSession {
    id: session
    provider: provider

    AiTool {
        name: "restart_service"
        displayName: "Restart Service"
        description: "Restart a managed system service"
        safety: Ai.Mutating
        parametersSchema: ({
            service: { type: "string", description: "Service name", required: true }
        })
        onInvoked: call => {
            // Resolve synchronously or asynchronously:
            call.resolve("Restarted " + call.arguments.service);
        }
    }
}

AiApprovalBanner {
    request: session.pendingApproval
}
```

## 3. Sandboxed Live Artifacts & Self-Healing Loops

`ArtifactView` compiles QML strings in-process using `QQmlComponent::setData()` on the host `QQmlEngine`, which means **any QmlTui add-on and C++ `QAbstractItemModel` linked by the host application** can be exposed safely to AI-generated widgets without adding dependencies to `QmlTui.AI`:

- **Import Allow-List**: Only modules in `allowedImports` are permitted. `QtQuick*` and relative/quoted path imports are blocked statically before `QQmlComponent` runs.
- **Context Isolation**: Each compiled artifact runs in a child `QQmlContext` rooted at `engine->rootContext()` (not the host QML file's context), so generated QML can only see `artifactHost` and keys explicitly passed in `contextData`.
- **No Terminal Takeover**: `Terminal` roots/descendants and `Qt.quit()`/`Qt.exit()` calls are rejected.
- **Timer Clamping**: Any QML `Timer` inside an artifact is clamped to `>= minTimerIntervalMs` (default `50` ms).
- **Atomic Hot-Swap**: With `retainLastGood: true` (default), a broken draft never blanks out a working dashboard while `ArtifactGenerator` self-heals.
- **Host Actions**: Generated applets emit side-effect requests via `artifactHost.emitAction(name, payload)` → `ArtifactView.onActionRequested`.

## 4. Letting External Agents Render Live TUIs via `McpServer`

Attach an `ArtifactView` to `McpServer.artifactTarget` to expose `render_tui_artifact` and `lookup_qmltui_api` over Streamable HTTP (`127.0.0.1:<port>/mcp`):

```qml
McpServer {
    name: "my-tui-cockpit"
    transport: McpServer.Http
    host: "127.0.0.1"
    port: 0
    autoStart: true
    artifactTarget: artifact
}
```

External MCP clients (such as Claude Code or Codex) can connect to `server.endpointUrl` and push interactive QmlTui widgets straight into the running terminal.

## 5. Native JS Promises (`QmlPromise`) for One-Shot & RPC Calls

All one-shot `QFuture`-backed methods (`AiProvider.refreshModels()`, `AiSession.askOnce()`, `McpClient.connectToServer()` / `ping()` / `refreshTools()` / `callTool()` / `readResource()`, and `AcpAgent.connectToAgent()` / `startSession()` / `prompt()` / `setMode()`) return native ECMAScript Promises via [`QmlPromise`](https://github.com/yosriayed/QmlPromise) when called from QML:

```qml
// Chain MCP connect -> tool call cleanly (great inside generated ArtifactView applets!)
dbMcp.connectToServer()
    .then(() => dbMcp.callTool("query", { sql: "SELECT count(*) FROM events" }))
    .then(res => { summary = res.text; })
    .catch(err => { errorText = String(err); });

// Fan-out parallel one-shot LLM prompts
Promise.all([sessionA.askOnce(prompt), sessionB.askOnce(prompt)])
    .then(results => { /* compare results[0].text vs results[1].text */ });
```

## 6. Deterministic Testing with `AiProvider.Mock` and `Runner`

`AiProvider.Mock` drives a real `LLMQore::OllamaClient` through a `qmltui::ClockTimer`-backed `HttpTransport`. This exercises the full `LLMQore` streaming, thinking, tool-calling, `ExecutionGate`, and multi-round self-healing pipeline with zero network access and 100% deterministic `CLOCK VIRTUAL` timing in `QmlTui::Runner` scenarios.
