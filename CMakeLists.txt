cmake_minimum_required(VERSION 3.21)
project(QmlTuiAI VERSION 0.6.0 LANGUAGES CXX)

if(NOT CMAKE_CXX_STANDARD OR CMAKE_CXX_STANDARD LESS 20)
    set(CMAKE_CXX_STANDARD 20)
endif()
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
    set(_ai_is_top_level ON)
else()
    set(_ai_is_top_level OFF)
endif()

set(_ai_default_tests ${_ai_is_top_level})
if(EMSCRIPTEN)
    set(_ai_default_tests OFF)
endif()

option(QMLTUI_AI_BUILD_TESTS "Build QmlTui.AI unit and scenario tests" ${_ai_default_tests})
option(QMLTUI_AI_BUILD_EXAMPLES "Build QmlTui.AI example apps" ${_ai_is_top_level})
option(QMLTUI_AI_INSTALL "Generate install rules for QmlTui.AI" ${_ai_is_top_level})
option(QMLTUI_USE_INSTALLED "Consume an installed QmlTui 0.6 package instead of FetchContent" OFF)
option(QMLTUI_AI_USE_SYSTEM_LLMQORE "Use system LLMQore CMake package instead of FetchContent" OFF)
option(QMLTUI_AI_USE_SYSTEM_QMLPROMISE "Use system QmlPromise CMake package instead of FetchContent" OFF)

include(GNUInstallDirs)
include(CMakePackageConfigHelpers)

set(QMLTUI_INSTALL_QMLDIR "${CMAKE_INSTALL_LIBDIR}/qml" CACHE STRING
    "Install location for QmlTui QML modules")
set(QMLTUI_AI_INSTALL_DOCDIR "${CMAKE_INSTALL_DATADIR}/doc/QmlTuiAI" CACHE STRING
    "Install location for QmlTui.AI documentation and license notices")

if(_ai_is_top_level)
    if(QMLTUI_AI_BUILD_TESTS)
        include(CTest)
    endif()
    if(NOT TARGET QmlTui::Core)
        if(QMLTUI_USE_INSTALLED)
            find_package(Qt6 6.8 REQUIRED COMPONENTS Core Qml Network Concurrent)
            qt_standard_project_setup(REQUIRES 6.8)
            find_package(QmlTui 0.6 REQUIRED COMPONENTS Core Controls OPTIONAL_COMPONENTS Runner)
        else()
            include(FetchContent)
            set(QMLTUI_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
            set(QMLTUI_BUILD_TESTS OFF CACHE BOOL "" FORCE)
            set(QMLTUI_BUILD_BENCHMARKS OFF CACHE BOOL "" FORCE)
            if(NOT DEFINED FETCHCONTENT_SOURCE_DIR_QMLTUI AND EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/../qmltui/CMakeLists.txt")
                set(FETCHCONTENT_SOURCE_DIR_QMLTUI "${CMAKE_CURRENT_SOURCE_DIR}/../qmltui")
            endif()
            FetchContent_Declare(
                qmltui
                GIT_REPOSITORY https://github.com/qmltui/qmltui.git
                GIT_TAG main
                GIT_SHALLOW TRUE
            )
            FetchContent_MakeAvailable(qmltui)
            find_package(Qt6 6.8 REQUIRED COMPONENTS Core Qml Network Concurrent)
            qt_standard_project_setup(REQUIRES 6.8)
        endif()
    else()
        find_package(Qt6 6.8 REQUIRED COMPONENTS Core Qml Network Concurrent)
    endif()
    if(QMLTUI_AI_BUILD_TESTS)
        find_package(Qt6 6.8 REQUIRED COMPONENTS Test)
    endif()
    set(QMLTUI_RECORD_DIR "${PROJECT_SOURCE_DIR}/docs/assets/casts")
    file(MAKE_DIRECTORY "${QMLTUI_RECORD_DIR}")
    find_program(QMLTUI_AGG_EXECUTABLE NAMES agg HINTS "$ENV{HOME}/.cargo/bin")
    if(QMLTUI_AGG_EXECUTABLE)
        set(QMLTUI_RECORD_POST_COMMAND
            "${QMLTUI_AGG_EXECUTABLE}"
            --theme asciinema
            --text-font-family "JetBrains Mono,Fira Code,SF Mono,Menlo,Consolas,Adwaita Mono,JetBrainsMono Nerd Font,Noto Sans Symbols 2,DejaVu Sans Mono,Liberation Mono"
            --quiet
            "<CAST>"
            "<CAST_STEM>.gif"
        )
    endif()
else()
    find_package(Qt6 6.8 REQUIRED COMPONENTS Core Qml Network Concurrent)
endif()

if(NOT TARGET LLMQore::LLMQore)
    if(QMLTUI_AI_USE_SYSTEM_LLMQORE)
        find_package(LLMQore CONFIG REQUIRED)
    else()
        include(FetchContent)
        set(LLMQORE_BUILD_TESTS OFF CACHE BOOL "" FORCE)
        set(LLMQORE_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
        set(LLMQORE_INSTALL OFF CACHE BOOL "" FORCE)
        if(NOT DEFINED FETCHCONTENT_SOURCE_DIR_LLMQORE AND EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/../llmqore/CMakeLists.txt")
            set(FETCHCONTENT_SOURCE_DIR_LLMQORE "${CMAKE_CURRENT_SOURCE_DIR}/../llmqore")
        endif()
        FetchContent_Declare(
            llmqore
            GIT_REPOSITORY https://github.com/Palm1r/llmqore.git
            GIT_TAG 31b5b13c05a7e773a9020b15343347e3cb906610
        )
        FetchContent_MakeAvailable(llmqore)
        if(TARGET LLMQore)
            set_target_properties(LLMQore PROPERTIES
                OUTPUT_NAME qmltui_llmqore
                POSITION_INDEPENDENT_CODE ON
            )
        endif()
    endif()
endif()

if(NOT TARGET QmlPromise::QmlPromise)
    if(QMLTUI_AI_USE_SYSTEM_QMLPROMISE)
        find_package(QmlPromise CONFIG REQUIRED)
    else()
        include(FetchContent)
        set(QMLPROMISE_BUILD_DEMO OFF CACHE BOOL "" FORCE)
        set(QMLPROMISE_BUILD_TESTS OFF CACHE BOOL "" FORCE)
        set(QMLPROMISE_INSTALL OFF CACHE BOOL "" FORCE)
        if(NOT DEFINED FETCHCONTENT_SOURCE_DIR_QMLPROMISE AND EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/../QmlPromise/CMakeLists.txt")
            set(FETCHCONTENT_SOURCE_DIR_QMLPROMISE "${CMAKE_CURRENT_SOURCE_DIR}/../QmlPromise")
        endif()
        FetchContent_Declare(
            qmlpromise
            GIT_REPOSITORY https://github.com/yosriayed/QmlPromise.git
            GIT_TAG e422c8460e84c1c5a5a985a547496cf78917a252
        )
        FetchContent_MakeAvailable(qmlpromise)
    endif()
endif()

if(NOT QT_QML_OUTPUT_DIRECTORY)
    set(QT_QML_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/qml" CACHE PATH
        "Build-tree location for generated QML modules")
endif()

if(WIN32 OR NOT QT6_IS_SHARED_LIBS_BUILD OR (DEFINED BUILD_SHARED_LIBS AND NOT BUILD_SHARED_LIBS))
    set(_ai_static_qml_module STATIC)
else()
    set(_ai_static_qml_module)
endif()

set(_ai_rpath_origin "")
if(APPLE)
    set(_ai_rpath_origin "@loader_path")
elseif(UNIX AND NOT EMSCRIPTEN)
    set(_ai_rpath_origin "$ORIGIN")
endif()

function(_qmltui_ai_set_install_rpath target install_dir)
    if(NOT _ai_rpath_origin OR CMAKE_SKIP_INSTALL_RPATH OR CMAKE_SKIP_RPATH)
        return()
    endif()
    if(IS_ABSOLUTE "${install_dir}")
        set(_full_install_dir "${install_dir}")
    else()
        set(_full_install_dir "${CMAKE_INSTALL_PREFIX}/${install_dir}")
    endif()
    set(_full_libdir "${CMAKE_INSTALL_FULL_LIBDIR}")
    cmake_path(NORMAL_PATH _full_install_dir)
    cmake_path(NORMAL_PATH _full_libdir)
    file(RELATIVE_PATH _rel_libdir "${_full_install_dir}" "${_full_libdir}")
    if(_rel_libdir STREQUAL "" OR _rel_libdir STREQUAL ".")
        set(_rpath "${_ai_rpath_origin}")
    else()
        string(REGEX REPLACE "/+$" "" _rel_libdir "${_rel_libdir}")
        set(_rpath "${_ai_rpath_origin};${_ai_rpath_origin}/${_rel_libdir}")
    endif()
    set_target_properties(${target} PROPERTIES INSTALL_RPATH "${_rpath}")
endfunction()

set(_ai_module_deps
    DEPENDENCIES
        QtQml
)
get_target_property(_qmltui_is_imported QmlTui::Core IMPORTED)
if(_qmltui_is_imported)
    list(APPEND _ai_module_deps
        QmlTui
        QmlTui.Controls
    )
    if(QmlTui_QML_IMPORT_PATH)
        list(APPEND _ai_module_deps IMPORT_PATH "${QmlTui_QML_IMPORT_PATH}")
    endif()
else()
    list(APPEND _ai_module_deps
        TARGET QmlTui::Core
        TARGET QmlTui::Controls
    )
endif()

set(_ai_public_headers
    src/AiTypes.h
    src/AiApprovalRequest.h
    src/AiTool.h
    src/AiMessageModel.h
    src/AiProvider.h
    src/AiSession.h
    src/AiMcpClient.h
    src/AiMcpServer.h
    src/AiAcpAgent.h
    src/ArtifactValidator.h
    src/ArtifactCatalog.h
    src/ArtifactView.h
    src/ArtifactGenerator.h
)

set(_ai_qml_files
    qml/AiApprovalBanner.qml
    qml/AiAcpPermissionBanner.qml
    qml/AiStatusBadge.qml
)

qt_add_qml_module(QmlTuiAI
    URI QmlTui.AI
    ${_ai_static_qml_module}
    OUTPUT_TARGETS _ai_output_targets
    OUTPUT_DIRECTORY "${QT_QML_OUTPUT_DIRECTORY}/QmlTui/AI"
    SOURCES
        ${_ai_public_headers}
        src/MockClient.h
        src/AiTypes.cpp
        src/MockClient.cpp
        src/AiApprovalRequest.cpp
        src/AiTool.cpp
        src/AiMessageModel.cpp
        src/AiProvider.cpp
        src/AiSession.cpp
        src/AiMcpClient.cpp
        src/AiMcpServer.cpp
        src/AiAcpAgent.cpp
        src/ArtifactValidator.cpp
        src/ArtifactCatalog.cpp
        src/ArtifactView.cpp
        src/ArtifactGenerator.cpp
    QML_FILES
        ${_ai_qml_files}
    ${_ai_module_deps}
)

target_compile_features(QmlTuiAI PUBLIC cxx_std_20)

target_include_directories(QmlTuiAI
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/src>
        $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>
        $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}/QmlTui/AI>
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}
)

target_link_libraries(QmlTuiAI
    PUBLIC
        Qt6::Core
        Qt6::Qml
        Qt6::Network
        Qt6::Concurrent
        QmlTui::Core
        QmlTui::Controls
    PRIVATE
        LLMQore::LLMQore
        QmlPromise::QmlPromise
)

get_target_property(_ai_library_type QmlTuiAI TYPE)
if(_ai_library_type STREQUAL "STATIC_LIBRARY")
    target_link_libraries(QmlTuiAI INTERFACE QmlTuiAIplugin)
    if(QMLTUI_AI_INSTALL AND NOT QMLTUI_AI_USE_SYSTEM_LLMQORE AND TARGET LLMQore)
        get_target_property(_llmqore_imported LLMQore IMPORTED)
        if(NOT _llmqore_imported)
            install(TARGETS LLMQore
                EXPORT QmlTuiAITargets
                ARCHIVE DESTINATION "${CMAKE_INSTALL_LIBDIR}"
            )
        endif()
    endif()
elseif(_ai_library_type STREQUAL "SHARED_LIBRARY")
    if(PROJECT_VERSION_MAJOR EQUAL 0)
        set(_ai_soversion "${PROJECT_VERSION_MAJOR}.${PROJECT_VERSION_MINOR}")
    else()
        set(_ai_soversion "${PROJECT_VERSION_MAJOR}")
    endif()
    set_target_properties(QmlTuiAI PROPERTIES
        VERSION "${PROJECT_VERSION}"
        SOVERSION "${_ai_soversion}"
    )
    unset(_ai_soversion)
    # If LLMQore was fetched as a shared library alongside QmlTuiAI, install it too.
    if(QMLTUI_AI_INSTALL AND NOT QMLTUI_AI_USE_SYSTEM_LLMQORE AND TARGET LLMQore)
        get_target_property(_llmqore_imported LLMQore IMPORTED)
        get_target_property(_llmqore_type LLMQore TYPE)
        if(NOT _llmqore_imported AND _llmqore_type STREQUAL "SHARED_LIBRARY")
            _qmltui_ai_set_install_rpath(LLMQore "${CMAKE_INSTALL_LIBDIR}")
            install(TARGETS LLMQore
                EXPORT QmlTuiAITargets
                LIBRARY DESTINATION "${CMAKE_INSTALL_LIBDIR}"
                RUNTIME DESTINATION "${CMAKE_INSTALL_BINDIR}"
                ARCHIVE DESTINATION "${CMAKE_INSTALL_LIBDIR}"
            )
        endif()
    endif()
endif()

set_target_properties(QmlTuiAI PROPERTIES EXPORT_NAME AI)
set_target_properties(QmlTuiAIplugin PROPERTIES EXPORT_NAME AIPlugin)
_qmltui_ai_set_install_rpath(QmlTuiAI "${CMAKE_INSTALL_LIBDIR}")
_qmltui_ai_set_install_rpath(QmlTuiAIplugin "${QMLTUI_INSTALL_QMLDIR}/QmlTui/AI")

if(NOT TARGET QmlTui::AI)
    add_library(QmlTui::AI ALIAS QmlTuiAI)
endif()
if(NOT TARGET QmlTui::AIPlugin)
    add_library(QmlTui::AIPlugin ALIAS QmlTuiAIplugin)
endif()

set(QmlTuiAI_QML_IMPORT_PATH "${QT_QML_OUTPUT_DIRECTORY}")
set(QmlTuiAI_DOC_DIR "${CMAKE_CURRENT_SOURCE_DIR}")
set(QmlTuiAI_LICENSE_FILES
    "${CMAKE_CURRENT_SOURCE_DIR}/LICENSE.md"
    "${CMAKE_CURRENT_SOURCE_DIR}/THIRD-PARTY.md"
    "${CMAKE_CURRENT_SOURCE_DIR}/LICENSES/BSD-3-Clause.txt"
    "${CMAKE_CURRENT_SOURCE_DIR}/LICENSES/MIT.txt"
)
if(NOT _ai_is_top_level)
    set(QmlTuiAI_QML_IMPORT_PATH "${QmlTuiAI_QML_IMPORT_PATH}" PARENT_SCOPE)
    set(QmlTuiAI_DOC_DIR "${QmlTuiAI_DOC_DIR}" PARENT_SCOPE)
    set(QmlTuiAI_LICENSE_FILES "${QmlTuiAI_LICENSE_FILES}" PARENT_SCOPE)
endif()

if(QMLTUI_AI_INSTALL AND (_qmltui_is_imported OR QMLTUI_INSTALL))
    install(TARGETS QmlTuiAI
        EXPORT QmlTuiAITargets
        LIBRARY DESTINATION "${CMAKE_INSTALL_LIBDIR}"
        RUNTIME DESTINATION "${CMAKE_INSTALL_BINDIR}"
        ARCHIVE DESTINATION "${CMAKE_INSTALL_LIBDIR}"
    )
    install(TARGETS QmlTuiAIplugin
        EXPORT QmlTuiAITargets
        LIBRARY DESTINATION "${QMLTUI_INSTALL_QMLDIR}/QmlTui/AI"
        RUNTIME DESTINATION "${QMLTUI_INSTALL_QMLDIR}/QmlTui/AI"
        ARCHIVE DESTINATION "${QMLTUI_INSTALL_QMLDIR}/QmlTui/AI"
    )
    if(_ai_output_targets)
        install(TARGETS ${_ai_output_targets}
            EXPORT QmlTuiAITargets
            LIBRARY DESTINATION "${CMAKE_INSTALL_LIBDIR}"
            ARCHIVE DESTINATION "${CMAKE_INSTALL_LIBDIR}"
            OBJECTS DESTINATION "${CMAKE_INSTALL_LIBDIR}"
        )
    endif()
    install(FILES
        "${QT_QML_OUTPUT_DIRECTORY}/QmlTui/AI/qmldir"
        "${QT_QML_OUTPUT_DIRECTORY}/QmlTui/AI/QmlTuiAI.qmltypes"
        DESTINATION "${QMLTUI_INSTALL_QMLDIR}/QmlTui/AI"
    )
    install(FILES ${_ai_qml_files}
        DESTINATION "${QMLTUI_INSTALL_QMLDIR}/QmlTui/AI/qml"
    )
    install(FILES "${QT_QML_OUTPUT_DIRECTORY}/QmlTui/AI/qml/qmldir"
        DESTINATION "${QMLTUI_INSTALL_QMLDIR}/QmlTui/AI/qml"
        OPTIONAL
    )
    install(FILES ${_ai_public_headers}
        DESTINATION "${CMAKE_INSTALL_INCLUDEDIR}/QmlTui/AI"
    )

    configure_package_config_file(
        cmake/QmlTuiAIConfig.cmake.in
        "${CMAKE_CURRENT_BINARY_DIR}/QmlTuiAIConfig.cmake"
        INSTALL_DESTINATION "${CMAKE_INSTALL_LIBDIR}/cmake/QmlTuiAI"
        PATH_VARS QMLTUI_INSTALL_QMLDIR QMLTUI_AI_INSTALL_DOCDIR
    )
    if(PROJECT_VERSION_MAJOR EQUAL 0)
        set(_ai_version_compat SameMinorVersion)
    else()
        set(_ai_version_compat SameMajorVersion)
    endif()
    write_basic_package_version_file(
        "${CMAKE_CURRENT_BINARY_DIR}/QmlTuiAIConfigVersion.cmake"
        VERSION "${PROJECT_VERSION}"
        COMPATIBILITY ${_ai_version_compat}
    )
    unset(_ai_version_compat)
    install(EXPORT QmlTuiAITargets
        FILE QmlTuiAITargets.cmake
        NAMESPACE QmlTui::
        DESTINATION "${CMAKE_INSTALL_LIBDIR}/cmake/QmlTuiAI"
    )
    install(FILES
        "${CMAKE_CURRENT_BINARY_DIR}/QmlTuiAIConfig.cmake"
        "${CMAKE_CURRENT_BINARY_DIR}/QmlTuiAIConfigVersion.cmake"
        DESTINATION "${CMAKE_INSTALL_LIBDIR}/cmake/QmlTuiAI"
    )
    install(FILES
        LICENSE.md
        THIRD-PARTY.md
        LICENSES/BSD-3-Clause.txt
        LICENSES/MIT.txt
        DESTINATION "${QMLTUI_AI_INSTALL_DOCDIR}"
    )
endif()

if(QMLTUI_AI_BUILD_TESTS)
    qt_add_executable(mock_acp_agent
        tests/mock_acp_agent.cpp
    )
    target_compile_features(mock_acp_agent PRIVATE cxx_std_20)
    target_link_libraries(mock_acp_agent PRIVATE
        Qt6::Core
        Qt6::Network
        LLMQore::LLMQore
    )

    qt_add_executable(tst_ai
        tests/tst_ai.cpp
    )
    target_compile_definitions(tst_ai PRIVATE
        QMLTUI_AI_MOCK_ACP_AGENT="$<TARGET_FILE:mock_acp_agent>"
    )
    add_dependencies(tst_ai mock_acp_agent)
    target_link_libraries(tst_ai PRIVATE
        Qt6::Core
        Qt6::Qml
        Qt6::Network
        Qt6::Concurrent
        Qt6::Test
        QmlTui::Core
        QmlTui::Controls
        QmlTui::AI
    )
    if(TARGET QmlTuiAIplugin)
        add_dependencies(tst_ai QmlTuiAIplugin)
    endif()
    add_test(NAME tst_ai COMMAND tst_ai)
    set(_ai_test_import_dirs "${QT_QML_OUTPUT_DIRECTORY}")
    if(QmlTui_QML_IMPORT_PATH)
        list(APPEND _ai_test_import_dirs "${QmlTui_QML_IMPORT_PATH}")
    endif()
    list(REMOVE_DUPLICATES _ai_test_import_dirs)
    if(WIN32)
        string(REPLACE ";" "\\;" _ai_test_import_path "${_ai_test_import_dirs}")
    else()
        string(JOIN ":" _ai_test_import_path ${_ai_test_import_dirs})
    endif()
    set_tests_properties(tst_ai PROPERTIES
        ENVIRONMENT "QML2_IMPORT_PATH=${_ai_test_import_path};QML_IMPORT_PATH=${_ai_test_import_path}"
        LABELS "Unit"
    )
endif()

if(QMLTUI_AI_BUILD_EXAMPLES)
    add_subdirectory(examples/hello_ai)
    add_subdirectory(examples/inline_ai)
endif()

if(_ai_is_top_level AND COMMAND qmltui_scenario_editor_support)
    qmltui_scenario_editor_support()
endif()
