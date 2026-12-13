# API Reference (`import QmlTui.AI`)

## `Ai` (Enum Namespace)

- `MessageRole`: `Ai.User`, `Ai.Assistant`, `Ai.Tool`, `Ai.System`
- `MessageStatus`: `Ai.Streaming`, `Ai.Complete`, `Ai.Failed`, `Ai.Cancelled`
- `ToolSafety`: `Ai.ReadOnly`, `Ai.Mutating`
- `ConnectionState`: `Ai.Disconnected`, `Ai.Connecting`, `Ai.Connected`, `Ai.ConnectionError`

## `AiProvider`

- **Enums**: `Kind` (`Mock`, `Ollama`, `LlamaCpp`, `OpenAI`, `OpenAIResponses`, `Claude`, `Google`, `Mistral`, `Custom`)
- **Properties**: `kind`, `url`, `effectiveUrl` (ro), `apiKey`, `apiKeyEnvVar`, `model`, `headers`, `extraParams`, `transferTimeoutMs`, `maxToolContinuations`, `models` (ro), `loadingModels` (ro), `mockScript`, `mockChunkDelayMs`, `lastError` (ro)
- **Methods**: `refreshModels() -> Promise<string[]>`, `resetMockScript()`, `defaultUrlForKind(kind)`, `kindName(kind)`
- **Signals**: `modelsRefreshed()`, `modelListFailed(error)`, `clientChanged()`

## `AiSession`

- **Properties**: `provider`, `systemPrompt`, `approveMcpTools` (default `true`), `messages` (`AiMessageModel`, ro), `busy` (ro), `streamingText` (ro), `streamingThinking` (ro), `pendingApproval` (`AiApprovalRequest`, ro), `lastError` (ro), `lastStopReason` (ro), `promptTokens` (ro), `completionTokens` (ro), `reasoningTokens` (ro), `totalTokens` (ro), `tokensPerSecond` (ro), `mcpClients`, `resources` (default property accepting `AiTool` and `McpClient` children)
- **Methods**: `send(prompt)`, `askOnce(prompt) -> Promise<{text, model, stopReason, promptTokens, completionTokens, reasoningTokens, totalTokens}>`, `cancel()`, `clear()`, `addTool(tool)`, `removeTool(tool)`, `addMcpClient(client)`, `removeMcpClient(client)`, `resetSessionApprovals()`, `exportConversationJson()`, `importConversationJson(json)`
- **Signals**: `chunkReceived(chunk)`, `thinkingReceived(thinking)`, `toolCallStarted(toolId, toolName, arguments)`, `toolCallFinished(toolId, toolName, result)`, `approvalRequested(request)`, `turnCompleted(fullText)`, `errorOccurred(error)`

## `AiTool` & `AiToolCall`

- **`AiTool` Properties**: `name`, `displayName`, `description`, `parametersSchema`, `safety` (`Ai.ReadOnly` / `Ai.Mutating`), `requiresApproval`, `enabled`
- **`AiTool` Signals**: `invoked(call)`
- **`AiToolCall` Properties**: `callId`, `toolName`, `arguments`, `settled`
- **`AiToolCall` Methods**: `resolve(text)`, `resolveJson(value)`, `reject(errorMessage)`

## `AiApprovalRequest`

- **Properties**: `requestId`, `toolId`, `toolName`, `displayName`, `arguments`, `safety`, `resolved`, `approved`, `denialReason`
- **Methods**: `approve()`, `approveForSession()`, `deny(reason)`

## `McpClient`

- **Enums**: `Transport` (`Stdio`, `StreamableHttp`, `Sse`)
- **Properties**: `name`, `transport`, `command`, `args`, `workingDirectory`, `env`, `url`, `headers`, `autoConnect`, `connectTimeoutMs`, `state` (ro), `connected` (ro), `serverName` (ro), `serverVersion` (ro), `instructions` (ro), `lastError` (ro), `toolsModel` (ro), `resourcesModel` (ro), `promptsModel` (ro)
- **Methods**: `connectToServer() -> Promise<{serverName, serverVersion, instructions, protocolVersion}>`, `disconnectFromServer()`, `ping(timeoutMs) -> Promise<void>`, `refreshTools() -> Promise<Tool[]>`, `refreshResources() -> Promise<Resource[]>`, `refreshPrompts() -> Promise<Prompt[]>`, `callTool(name, arguments) -> Promise<{callId, text, isError, structured}>`, `readResource(uri) -> Promise<{uri, text, mimeType}>`
- **Signals**: `initialized()`, `toolsUpdated()`, `resourcesUpdated()`, `promptsUpdated()`, `toolCallCompleted(callId, text, isError, structured)`, `resourceRead(uri, text, mimeType)`, `logMessage(level, logger, message)`, `errorOccurred(error)`

## `McpServer`

- **Enums**: `Transport` (`Http`, `Stdio`)
- **Properties**: `name`, `version`, `instructions`, `transport`, `host`, `port`, `actualPort` (ro), `path`, `endpointUrl` (ro), `autoStart`, `running` (ro), `artifactTarget` (`ArtifactView`), `lastError` (ro), `resources` (default property accepting `AiTool` children)
- **Methods**: `addTool(tool)`, `removeTool(tool)`, `start()`, `stop()`
- **Signals**: `clientConnected(clientName, clientVersion)`, `toolCallReceived(toolName)`, `errorOccurred(error)`

## `AcpAgent` & `AcpPermissionRequest`

- **`AcpAgent` Properties**: `command`, `args`, `cwd`, `env`, `allowFileSystem` (default `false`), `allowTerminal` (default `false`), `state` (ro), `connected` (ro), `busy` (ro), `agentName` (ro), `agentVersion` (ro), `sessionId` (ro), `currentMode` (ro), `plan` (ro), `availableCommands` (ro), `messages` (`AiMessageModel`, ro), `pendingPermission` (`AcpPermissionRequest`, ro), `lastError` (ro)
- **`AcpAgent` Methods**: `connectToAgent() -> Promise<{agentName, agentVersion}>`, `disconnectFromAgent()`, `startSession() -> Promise<{sessionId, currentMode}>`, `prompt(text) -> Promise<{stopReason}>`, `cancel()`, `setMode(modeId) -> Promise<void>`
- **`AcpPermissionRequest` Methods**: `selectOption(optionId)`, `allowFirst()`, `cancel()`

## `ArtifactView` (`FocusScope`)

- **Enums**: `Status` (`Null`, `Compiling`, `Ready`, `Error`)
- **Properties**: `source`, `autoCompile`, `title`, `allowedImports`, `contextData`, `retainLastGood`, `minTimerIntervalMs`, `status` (ro), `item` (ro), `errors` (ro), `errorString` (ro), `runtimeWarnings` (ro), `compileTimeMs` (ro)
- **Methods**: `compile()`, `compileSource(source)`, `validate(source)`, `clear()`, `diagnosticsText()`
- **Signals**: `compiled()`, `failed(errors)`, `runtimeWarning(warning)`, `actionRequested(name, payload)`, `logMessage(message)`

## `ArtifactGenerator`

- **Enums**: `State` (`Idle`, `Generating`, `Compiling`, `Healing`, `Ready`, `Failed`)
- **Properties**: `session`, `target`, `maxRetries`, `extraInstructions`, `contextSchema`, `autoRegisterTools`, `extractFencedQmlFallback`, `state` (ro), `healAttempts` (ro), `lastGeneratedSource` (ro), `lastArtifactTitle` (ro), `lastDiagnostics` (ro)
- **Methods**: `registerCatalogEntry(typeName, documentation)`, `lookupCatalog(typeName)`, `reset()`
- **Signals**: `artifactReady(title, source)`, `healingAttempted(attempt, errors)`, `generationFailed(errors)`
