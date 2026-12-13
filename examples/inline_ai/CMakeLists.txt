if(TARGET QmlTui::Core)
    set(_ex_core QmlTui::Core)
    set(_ex_controls QmlTui::Controls)
else()
    set(_ex_core qmltui::core)
    set(_ex_controls qmltui::controls)
endif()

if(TARGET QmlTui::Runner)
    set(_ex_runner QmlTui::Runner)
elseif(TARGET qmltui::runner)
    set(_ex_runner qmltui::runner)
else()
    set(_ex_runner "")
endif()

set(_inline_deps
    DEPENDENCIES
        TARGET QmlTuiAI
)
get_target_property(_core_imported ${_ex_core} IMPORTED)
if(_core_imported)
    if(QmlTui_QML_IMPORT_PATH)
        list(APPEND _inline_deps IMPORT_PATH "${QmlTui_QML_IMPORT_PATH}")
    endif()
else()
    list(APPEND _inline_deps
        TARGET ${_ex_core}
        TARGET ${_ex_controls}
    )
endif()

qt_add_executable(ai_inline
    main.cpp
)

qt_add_qml_module(ai_inline
    URI AiInlineExample
    SOURCES
        SampleMetrics.h
        SampleMetrics.cpp
    QML_FILES
        Main.qml
    ${_inline_deps}
)

target_compile_features(ai_inline PRIVATE cxx_std_20)

target_link_libraries(ai_inline PRIVATE
    Qt6::Core
    Qt6::Qml
    ${_ex_core}
    ${_ex_controls}
    QmlTui::AI
)
if(TARGET QmlTuiAIplugin)
    add_dependencies(ai_inline QmlTuiAIplugin)
endif()

if(QMLTUI_AI_INSTALL AND NOT EMSCRIPTEN)
    _qmltui_ai_set_install_rpath(ai_inline "${CMAKE_INSTALL_BINDIR}")
    install(TARGETS ai_inline
        RUNTIME DESTINATION "${CMAKE_INSTALL_BINDIR}"
        COMPONENT examples
    )
endif()

if(QMLTUI_AI_BUILD_TESTS AND _ex_runner)
    target_link_libraries(ai_inline PRIVATE ${_ex_runner})
    qmltui_add_scenario(
        NAME test_runner_ai_inline
        TARGET ai_inline
        SCRIPT "${CMAKE_CURRENT_SOURCE_DIR}/smoke.js"
        COLUMNS 100
        ROWS 28
        CLOCK VIRTUAL
    )
    if(TARGET mock_acp_agent)
        add_dependencies(ai_inline mock_acp_agent)
        qmltui_add_scenario(
            NAME test_runner_ai_inline_acp
            TARGET ai_inline
            SCRIPT "${CMAKE_CURRENT_SOURCE_DIR}/smoke_acp.js"
            ARGUMENTS --acp "$<TARGET_FILE:mock_acp_agent>"
            COLUMNS 100
            ROWS 28
            CLOCK REAL
            OPERATION_TIMEOUT_MS 5000
        )
    endif()
    if(QMLTUI_RECORD_DIR)
        qmltui_add_scenario(
            NAME ai_inline_demo
            TARGET ai_inline
            SCRIPT "${CMAKE_CURRENT_SOURCE_DIR}/demo.js"
            COLUMNS 100
            ROWS 28
            CLOCK VIRTUAL
            RECORD inline_ai.cast
            LABELS Demo
        )
    endif()
endif()
