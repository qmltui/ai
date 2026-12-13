# `QmlTui.AI`

Declarative LLM provider integration, tool calling with async approval gating, Model Context Protocol (MCP) client & server, Agent Client Protocol (ACP) host, and a sandboxed, self-healing runtime `QQmlComponent` generative UI engine (`ArtifactView` + `ArtifactGenerator`) for [QmlTui](https://github.com/qmltui/qmltui) — powered by [LLMQore](https://github.com/Palm1r/llmqore).

![QmlTui.AI Example](docs/assets/casts/hello_ai.gif)

## Documentation

- **[Overview & Quickstart](docs/index.md)**
- **[Guides & Patterns](docs/guide.md)**: Providers & API keys, declarative `AiTool` + `ExecutionGate` approvals, `ArtifactView` sandboxing & self-healing loops, MCP client/server (including remote agent artifact rendering), and deterministic `Runner` testing with `AiProvider.Mock`.
- **[API Reference](docs/reference.md)**: Complete properties, enums, signals, and methods across every `QmlTui.AI` type.

## Requirements

- CMake 3.21+
- A **C++20** compiler (required by `LLMQore` 0.9.0)
- Qt 6.8+ (`Qt6::Core`, `Qt6::Qml`, `Qt6::Network`, `Qt6::Concurrent`)
- `QmlTui::Core` and `QmlTui::Controls`

## Consuming via CMake `FetchContent`

```cmake
include(FetchContent)
FetchContent_Declare(
    qmltui_ai
    GIT_REPOSITORY https://github.com/qmltui/ai.git
    GIT_TAG main
    GIT_SHALLOW TRUE
)
FetchContent_MakeAvailable(qmltui_ai)

qt_add_qml_module(my_app
    URI MyApp
    QML_FILES Main.qml
    DEPENDENCIES TARGET QmlTui::Core TARGET QmlTui::Controls TARGET QmlTuiAI
)
target_link_libraries(my_app PRIVATE QmlTui::Core QmlTui::Controls QmlTui::AI)
```

Pass `-DQMLTUI_AI_USE_SYSTEM_LLMQORE=ON` or `-DQMLTUI_AI_USE_SYSTEM_QMLPROMISE=ON` to consume installed `LLMQore` / `QmlPromise` packages instead of `FetchContent`, or link an installed package with `find_package(QmlTuiAI 0.6 REQUIRED)`.

## Standalone Build & Tests

```sh
cmake -S . -B build -G Ninja -DFETCHCONTENT_SOURCE_DIR_QMLTUI=/path/to/qmltui
cmake --build build --target all all_qmllint
ctest --test-dir build -LE Demo --output-on-failure
./build/examples/hello_ai/ai_hello    # Split-pane AltScreen Live Artifact Studio
./build/examples/inline_ai/ai_inline  # Hybrid Terminal.Inline chat + Scrollback QML snapshots + [O] AltScreen
```

Run either example against a live local/cloud LLM or an external **ACP coding agent** (with embedded HTTP MCP bridge for live QML artifacts):

```sh
./build/examples/inline_ai/ai_inline --provider ollama --model qwen2.5-coder:14b
GEMINI_API_KEY=... ./build/examples/inline_ai/ai_inline --provider google --model gemini-2.5-flash
ANTHROPIC_API_KEY=... ./build/examples/hello_ai/ai_hello --provider claude --model claude-sonnet-4-20250514

# External ACP agent (Gemini CLI, Claude Code ACP, OpenCode, etc.)
./build/examples/inline_ai/ai_inline --acp gemini --acp-arg --experimental-acp
./build/examples/inline_ai/ai_inline --acp opencode --acp-arg acp --allow-fs
```

To build against an installed `QmlTui` prefix and install `QmlTui.AI` (`QmlTuiAIConfig.cmake`):

```sh
cmake -S . -B build-installed -G Ninja -DQMLTUI_USE_INSTALLED=ON -DCMAKE_PREFIX_PATH=/path/to/qmltui-prefix
cmake --build build-installed
ctest --test-dir build-installed -LE Demo --output-on-failure
cmake --install build-installed --prefix /path/to/qmltui-prefix
```

## License

Source and build files are **BSD-3-Clause**; documentation is **CC-BY-4.0**. Upstream `LLMQore` is **MIT**-licensed. See [`LICENSE.md`](LICENSE.md) and [`THIRD-PARTY.md`](THIRD-PARTY.md).
