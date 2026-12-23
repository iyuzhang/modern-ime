cmake_minimum_required(VERSION 3.28)

project(modern-ime VERSION 0.5.0 LANGUAGES CXX)
set(MODERN_IME_VERSION "${PROJECT_VERSION}-rc1")

include(GNUInstallDirs)
include(CTest)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

option(MODERN_IME_WARNINGS_AS_ERRORS "Treat compiler warnings as errors" OFF)
option(MODERN_IME_INSTALL_TEST_TOOLS "Install ASR smoke test and latency benchmark programs" OFF)
option(MODERN_IME_INSTALL_DOCS "Install upstream documentation and license" ON)
option(MODERN_IME_USER_INSTALL "Use full paths for a private Fcitx plugin and desktop launcher" OFF)
option(MODERN_IME_REQUIRE_X11_TESTS "Fail configuration when X11 test tools are missing" OFF)
option(MODERN_IME_ENABLE_WAYLAND_TESTS "Exercise native Wayland input under Sway 1.10 or newer" OFF)
if(MODERN_IME_ENABLE_WAYLAND_TESTS AND NOT BUILD_TESTING)
    message(FATAL_ERROR "Wayland tests require BUILD_TESTING=ON")
endif()

# User units and D-Bus activation files contain the final executable path.
# Configuring them, rather than shipping a path tied to one installation
# method, keeps both ~/.local source installs and /usr Debian packages valid.
set(MODERN_IME_SYSTEMD_USER_UNIT_DIR "lib/systemd/user" CACHE STRING "systemd user unit installation directory")
set(MODERN_IME_GENERATED_DATA_DIR "${CMAKE_CURRENT_BINARY_DIR}/generated-data")
file(MAKE_DIRECTORY "${MODERN_IME_GENERATED_DATA_DIR}/systemd" "${MODERN_IME_GENERATED_DATA_DIR}/dbus")
foreach(unit modern-ime-service modern-ime-ui)
    configure_file("data/systemd/${unit}.service.in"
        "${MODERN_IME_GENERATED_DATA_DIR}/systemd/${unit}.service" @ONLY)
endforeach()
foreach(service org.modernime.Service1 org.modernime.UI1)
    configure_file("data/dbus/${service}.service.in"
        "${MODERN_IME_GENERATED_DATA_DIR}/dbus/${service}.service" @ONLY)
endforeach()

file(STRINGS data/fcitx5/modernime.conf MODERN_IME_ADDON_VERSION REGEX "^Version=")
if(NOT MODERN_IME_ADDON_VERSION STREQUAL "Version=${PROJECT_VERSION}")
    message(FATAL_ERROR "Update data/fcitx5/modernime.conf to match the project version")
endif()
if(MODERN_IME_USER_INSTALL)
    file(READ data/fcitx5/modernime.conf addon)
    string(REPLACE "Library=libmodernime" "Library=${CMAKE_INSTALL_FULL_LIBDIR}/fcitx5/libmodernime" addon "${addon}")
    file(WRITE "${MODERN_IME_GENERATED_DATA_DIR}/modernime.conf" "${addon}")
    file(READ data/modern-ime-settings.desktop desktop)
    string(REPLACE "Exec=modern-ime-settings" "Exec=\"${CMAKE_INSTALL_FULL_BINDIR}/modern-ime-settings\"" desktop "${desktop}")
    file(WRITE "${MODERN_IME_GENERATED_DATA_DIR}/modern-ime-settings.desktop" "${desktop}")
else()
    configure_file(data/fcitx5/modernime.conf "${MODERN_IME_GENERATED_DATA_DIR}/modernime.conf" COPYONLY)
    configure_file(data/modern-ime-settings.desktop "${MODERN_IME_GENERATED_DATA_DIR}/modern-ime-settings.desktop" COPYONLY)
endif()

find_package(Qt6 6.4 REQUIRED COMPONENTS Core DBus Gui Qml Quick QuickControls2)
find_package(SQLite3 3.31 REQUIRED)
if(NOT TARGET SQLite3::SQLite3)
    add_library(SQLite3::SQLite3 ALIAS SQLite::SQLite3)
endif()
find_package(Fcitx5Utils CONFIG REQUIRED)
find_package(Fcitx5Config CONFIG REQUIRED)
find_package(Fcitx5Core CONFIG REQUIRED)
if(POLICY CMP0167)
    cmake_policy(SET CMP0167 NEW)
endif()
find_package(LibIMECore CONFIG REQUIRED)
find_package(LibIMEPinyin CONFIG REQUIRED)
find_package(PkgConfig REQUIRED)
pkg_check_modules(PIPEWIRE REQUIRED IMPORTED_TARGET libpipewire-0.3)
pkg_check_modules(OPENCC REQUIRED IMPORTED_TARGET opencc)

function(modern_ime_target_defaults target)
    target_compile_features(${target} PRIVATE cxx_std_20)
    target_compile_options(${target} PRIVATE -Wall -Wextra -Wpedantic)
    if(MODERN_IME_WARNINGS_AS_ERRORS)
        target_compile_options(${target} PRIVATE -Werror)
    endif()
endfunction()

# Private to the binaries and plugin, also when the distribution sets BUILD_SHARED_LIBS.
add_library(modern-ime-contracts STATIC
    src/contracts/audio_health.cpp
    src/contracts/contracts.cpp
    src/contracts/fcitx_layout.cpp
    src/contracts/hotkeys.cpp
    src/contracts/xdg.cpp
    src/contracts/logging.cpp
    src/contracts/voice_model.cpp
)
target_include_directories(modern-ime-contracts PUBLIC src)
target_compile_definitions(modern-ime-contracts PUBLIC MODERN_IME_VERSION="${MODERN_IME_VERSION}")
target_link_libraries(modern-ime-contracts PUBLIC Qt6::Core PRIVATE Fcitx5::Utils Fcitx5::Config)
modern_ime_target_defaults(modern-ime-contracts)

add_library(modern-ime-language-core STATIC
    src/language-core/dictionary_files.cpp
    src/language-core/english_completer.cpp
    src/language-core/input_classifier.cpp
    src/language-core/language_core.cpp
    src/language-core/lexicon_backup.cpp
    src/language-core/lexicon_store.cpp
    src/language-core/opencc_converter.cpp
    src/language-core/pinyin_correction.cpp
    src/language-core/pinyin_engine.cpp
    src/language-core/pinyin_window.cpp
    src/language-core/punctuation_engine.cpp
    src/language-core/special_input.cpp
    src/language-core/u_mode_resolver.cpp
    src/language-core/user_dictionary.cpp
)
set_target_properties(modern-ime-contracts modern-ime-language-core PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_include_directories(modern-ime-language-core PUBLIC src)
target_link_libraries(modern-ime-language-core PUBLIC modern-ime-contracts SQLite3::SQLite3 LibIME::Pinyin PRIVATE PkgConfig::OPENCC)
modern_ime_target_defaults(modern-ime-language-core)

add_executable(modern-ime-service
    src/service/main.cpp
    src/service/config.cpp
    src/service/dictionaries.cpp
    src/service/fcitx_controller.cpp
    src/service/service.cpp
    src/service/voice_session.cpp
)
target_link_libraries(modern-ime-service PRIVATE modern-ime-language-core Qt6::Core Qt6::DBus Fcitx5::Utils)
modern_ime_target_defaults(modern-ime-service)

add_executable(modern-ime-voice-worker src/voice-worker/main.cpp src/voice-worker/voice_worker.cpp)
target_sources(modern-ime-voice-worker PRIVATE
    src/voice-worker/sherpa_api.cpp
    src/voice-worker/voice_capture.cpp
    src/voice-worker/voice_recognition.cpp
)
target_link_libraries(modern-ime-voice-worker PRIVATE modern-ime-contracts Qt6::Core Qt6::DBus PkgConfig::PIPEWIRE ${CMAKE_DL_LIBS})
modern_ime_target_defaults(modern-ime-voice-worker)

if(BUILD_TESTING OR MODERN_IME_INSTALL_TEST_TOOLS)
    add_executable(modern-ime-asr-smoke tests/integration/asr_model_smoke.cpp src/voice-worker/sherpa_api.cpp)
    target_link_libraries(modern-ime-asr-smoke PRIVATE modern-ime-contracts Qt6::Core ${CMAKE_DL_LIBS})
    modern_ime_target_defaults(modern-ime-asr-smoke)

    add_executable(modern-ime-latency-benchmark tests/integration/latency_benchmark.cpp)
    target_link_libraries(modern-ime-latency-benchmark PRIVATE modern-ime-language-core)
    modern_ime_target_defaults(modern-ime-latency-benchmark)
endif()

add_executable(modern-ime-candidate-ui
    src/candidate-ui/main.cpp
    src/candidate-ui/candidate_controller.cpp
    src/shared/appearance.qrc
)
target_link_libraries(modern-ime-candidate-ui PRIVATE modern-ime-contracts Qt6::Core Qt6::DBus Qt6::Gui Qt6::Qml Qt6::Quick Qt6::QuickControls2)
modern_ime_target_defaults(modern-ime-candidate-ui)

add_executable(modern-ime-settings
    src/settings/main.cpp
    src/settings/word_lookup.cpp
    src/settings/settings_controller.cpp
    src/settings/settings_controller_fcitx.cpp
    src/settings/classic_theme.cpp
    src/settings/classic_theme.qrc
    src/settings/settings_controller_lexicon.cpp
    src/settings/settings_controller_installer.cpp
    src/shared/appearance.qrc
)
target_link_libraries(modern-ime-settings PRIVATE modern-ime-language-core Qt6::Core Qt6::DBus Qt6::Gui Qt6::Qml Qt6::Quick Qt6::QuickControls2)
target_compile_definitions(modern-ime-settings PRIVATE
    MODERN_IME_INSTALLER_DIRECTORY="${CMAKE_INSTALL_FULL_DATADIR}/modern-ime")
modern_ime_target_defaults(modern-ime-settings)
include(cmake/SettingsTranslations.cmake)
include(cmake/QuickResources.cmake)

add_library(modern-ime-engine-addon MODULE
    src/fcitx-engine/engine.cpp
    src/fcitx-engine/engine_client_updates.cpp
    src/fcitx-engine/engine_composition.cpp
    src/fcitx-engine/engine_factory.cpp
    src/fcitx-engine/engine_learning.cpp
    src/fcitx-engine/engine_panel.cpp
    src/fcitx-engine/engine_passthrough.cpp
    src/fcitx-engine/engine_setup.cpp
    src/fcitx-engine/engine_shortcuts.cpp
    src/fcitx-engine/engine_ui.cpp
    src/fcitx-engine/engine_voice.cpp
)
set_target_properties(modern-ime-engine-addon PROPERTIES PREFIX "lib" OUTPUT_NAME "modernime")
target_link_libraries(modern-ime-engine-addon PRIVATE modern-ime-language-core Qt6::Core Fcitx5::Core Fcitx5::Utils)
target_compile_definitions(modern-ime-engine-addon PRIVATE
    MODERN_IME_SETTINGS_EXECUTABLE="${CMAKE_INSTALL_FULL_BINDIR}/modern-ime-settings")
modern_ime_target_defaults(modern-ime-engine-addon)

install(TARGETS modern-ime-service modern-ime-voice-worker modern-ime-candidate-ui modern-ime-settings
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
if(MODERN_IME_INSTALL_TEST_TOOLS)
    install(TARGETS modern-ime-asr-smoke modern-ime-latency-benchmark RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
endif()
install(TARGETS modern-ime-engine-addon
    LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}/fcitx5)
install(FILES "${MODERN_IME_GENERATED_DATA_DIR}/modernime.conf" DESTINATION ${CMAKE_INSTALL_DATADIR}/fcitx5/addon)
install(FILES data/fcitx5/modernime-inputmethod.conf DESTINATION ${CMAKE_INSTALL_DATADIR}/fcitx5/inputmethod RENAME modernime.conf)
install(FILES data/dbus/org.modernime.Service1.xml DESTINATION ${CMAKE_INSTALL_DATADIR}/modern-ime/dbus)
install(FILES
    "${MODERN_IME_GENERATED_DATA_DIR}/dbus/org.modernime.Service1.service"
    "${MODERN_IME_GENERATED_DATA_DIR}/dbus/org.modernime.UI1.service"
    DESTINATION ${CMAKE_INSTALL_DATADIR}/dbus-1/services)
install(FILES data/icons/modern-ime.svg DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps)
install(FILES data/io.github.iyuzhang.modernime.metainfo.xml DESTINATION ${CMAKE_INSTALL_DATADIR}/metainfo)
install(FILES "${MODERN_IME_GENERATED_DATA_DIR}/modern-ime-settings.desktop" DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
install(PROGRAMS tools/install-voice-model.sh tools/install-dictionary.sh DESTINATION ${CMAKE_INSTALL_DATADIR}/modern-ime)
install(DIRECTORY docs/man/ DESTINATION ${CMAKE_INSTALL_MANDIR}/man1 FILES_MATCHING PATTERN "*.1")
if(MODERN_IME_INSTALL_DOCS)
    install(FILES README.md README.en.md CONTRIBUTING.md CHANGELOG.md LICENSE THIRD_PARTY.md
        DESTINATION ${CMAKE_INSTALL_DATADIR}/doc/modern-ime)
    install(DIRECTORY LICENSES DESTINATION ${CMAKE_INSTALL_DATADIR}/doc/modern-ime)
    install(DIRECTORY docs DESTINATION ${CMAKE_INSTALL_DATADIR}/doc/modern-ime PATTERN man EXCLUDE)
endif()
install(FILES
    "${MODERN_IME_GENERATED_DATA_DIR}/systemd/modern-ime-service.service"
    "${MODERN_IME_GENERATED_DATA_DIR}/systemd/modern-ime-ui.service"
    DESTINATION ${MODERN_IME_SYSTEMD_USER_UNIT_DIR})

if(BUILD_TESTING)
    find_package(Catch2 3 REQUIRED)
    add_executable(modern-ime-tests
        tests/unit/contracts_test.cpp
        tests/unit/candidate_list_test.cpp
        tests/unit/dictionary_packs_test.cpp
        tests/unit/features_test.cpp
        tests/unit/fcitx_layout_test.cpp
        tests/unit/language_core_test.cpp
        tests/unit/lexicon_backup_test.cpp
        tests/unit/lexicon_store_test.cpp
        tests/unit/persistence_test.cpp
        tests/unit/pinyin_correction_test.cpp
        tests/unit/pinyin_window_test.cpp
        tests/unit/technical_input_test.cpp
    )
    target_link_libraries(modern-ime-tests PRIVATE modern-ime-language-core Fcitx5::Core Catch2::Catch2WithMain)
    modern_ime_target_defaults(modern-ime-tests)
    add_test(NAME modern-ime-unit COMMAND modern-ime-tests)
    add_test(NAME modern-ime-command-line-smoke
        COMMAND bash ${CMAKE_SOURCE_DIR}/tests/integration/run_command_line_smoke.sh
                     $<TARGET_FILE_DIR:modern-ime-settings> ${MODERN_IME_VERSION})
    set_tests_properties(modern-ime-command-line-smoke PROPERTIES TIMEOUT 15)
    add_executable(modern-ime-lexicon-startup tests/integration/lexicon_startup.cpp)
    target_link_libraries(modern-ime-lexicon-startup PRIVATE modern-ime-language-core)
    modern_ime_target_defaults(modern-ime-lexicon-startup)
    add_test(NAME modern-ime-lexicon-startup COMMAND modern-ime-lexicon-startup)
    set_tests_properties(modern-ime-lexicon-startup PROPERTIES TIMEOUT 15)

    add_executable(modern-ime-fcitx-theme-smoke
        tests/integration/fcitx_theme_smoke.cpp src/settings/classic_theme.cpp src/settings/classic_theme.qrc)
    target_include_directories(modern-ime-fcitx-theme-smoke PRIVATE src)
    target_link_libraries(modern-ime-fcitx-theme-smoke PRIVATE Qt6::Core Qt6::Gui Qt6::Qml)
    modern_ime_target_defaults(modern-ime-fcitx-theme-smoke)
    add_test(NAME modern-ime-fcitx-theme-smoke
        COMMAND modern-ime-fcitx-theme-smoke ${CMAKE_SOURCE_DIR}/src/shared/CandidateThemes.js)

    add_executable(modern-ime-fcitx-client-smoke tests/integration/fcitx_client_smoke.cpp)
    target_link_libraries(modern-ime-fcitx-client-smoke PRIVATE Qt6::Core Qt6::Gui Qt6::Qml Qt6::Quick)
    modern_ime_target_defaults(modern-ime-fcitx-client-smoke)

    add_executable(modern-ime-fcitx-voice-session-smoke tests/integration/fcitx_voice_session_smoke.cpp)
    target_link_libraries(modern-ime-fcitx-voice-session-smoke PRIVATE modern-ime-contracts Qt6::DBus Qt6::Gui Qt6::Qml Qt6::Quick)
    modern_ime_target_defaults(modern-ime-fcitx-voice-session-smoke)

    add_executable(modern-ime-fcitx-context-smoke
        tests/integration/fcitx_context_acknowledgements.cpp
        tests/integration/fcitx_context_client.h
        tests/integration/fcitx_context_digits.cpp
        tests/integration/fcitx_context_learning.cpp
        tests/integration/fcitx_context_passthrough.cpp
        tests/integration/fcitx_context_punctuation.cpp
        tests/integration/fcitx_context_smoke.cpp
        tests/integration/fcitx_context_spacing.cpp)
    target_link_libraries(modern-ime-fcitx-context-smoke PRIVATE modern-ime-contracts Qt6::Core Qt6::DBus Fcitx5::Utils SQLite3::SQLite3)
    modern_ime_target_defaults(modern-ime-fcitx-context-smoke)

    find_program(DBUS_RUN_SESSION_EXECUTABLE dbus-run-session REQUIRED)
    set(MODERN_IME_ISOLATED_DBUS_ARGS --config-file=${CMAKE_SOURCE_DIR}/tests/fixtures/dbus-session-isolated.conf --)
    add_executable(modern-ime-service-voice-smoke tests/integration/service_voice_smoke.cpp)
    target_link_libraries(modern-ime-service-voice-smoke PRIVATE modern-ime-contracts Qt6::DBus)
    modern_ime_target_defaults(modern-ime-service-voice-smoke)
    add_test(NAME modern-ime-service-voice-smoke
        COMMAND ${DBUS_RUN_SESSION_EXECUTABLE} ${MODERN_IME_ISOLATED_DBUS_ARGS}
                $<TARGET_FILE:modern-ime-service-voice-smoke> $<TARGET_FILE:modern-ime-service>)
    set_tests_properties(modern-ime-service-voice-smoke PROPERTIES TIMEOUT 20)
    add_test(NAME modern-ime-candidate-ui-smoke
        COMMAND ${DBUS_RUN_SESSION_EXECUTABLE} ${MODERN_IME_ISOLATED_DBUS_ARGS} $<TARGET_FILE:modern-ime-candidate-ui> --smoke-test)
    set_tests_properties(modern-ime-candidate-ui-smoke PROPERTIES
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_SCALE_FACTOR=1.5"
        TIMEOUT 10)
    add_test(NAME modern-ime-candidate-ui-voice-error-smoke
        COMMAND ${DBUS_RUN_SESSION_EXECUTABLE} ${MODERN_IME_ISOLATED_DBUS_ARGS} $<TARGET_FILE:modern-ime-candidate-ui> --smoke-test-voice-error)
    set_tests_properties(modern-ime-candidate-ui-voice-error-smoke PROPERTIES
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen"
        TIMEOUT 10)
    add_test(NAME modern-ime-settings-smoke
        COMMAND ${DBUS_RUN_SESSION_EXECUTABLE} ${MODERN_IME_ISOLATED_DBUS_ARGS} $<TARGET_FILE:modern-ime-settings> --smoke-test)
    set_tests_properties(modern-ime-settings-smoke PROPERTIES
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen"
        TIMEOUT 10)
    add_test(NAME modern-ime-user-deployment-smoke
        COMMAND bash ${CMAKE_SOURCE_DIR}/tests/integration/run_user_deployment_smoke.sh)
    set_tests_properties(modern-ime-user-deployment-smoke PROPERTIES TIMEOUT 20)
    add_test(NAME modern-ime-dictionary-installer-smoke
        COMMAND bash ${CMAKE_SOURCE_DIR}/tests/integration/run_dictionary_installer_smoke.sh
            ${CMAKE_SOURCE_DIR}/tools/install-dictionary.sh)
    set_tests_properties(modern-ime-dictionary-installer-smoke PROPERTIES TIMEOUT 25)
    add_test(NAME modern-ime-voice-platform-smoke
        COMMAND bash ${CMAKE_SOURCE_DIR}/tests/integration/run_voice_platform_smoke.sh
            ${CMAKE_SOURCE_DIR}/tools/install-voice-model.sh)
    set_tests_properties(modern-ime-voice-platform-smoke PROPERTIES TIMEOUT 10)
    add_test(NAME modern-ime-model-installer-smoke
        COMMAND ${DBUS_RUN_SESSION_EXECUTABLE} ${MODERN_IME_ISOLATED_DBUS_ARGS} $<TARGET_FILE:modern-ime-settings> --smoke-test-model-installer
            ${CMAKE_SOURCE_DIR}/tests/fixtures/model-installer/modern-ime/install-voice-model.sh)
    set_tests_properties(modern-ime-model-installer-smoke PROPERTIES
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen"
        TIMEOUT 10)
    find_program(XVFB_RUN_EXECUTABLE xvfb-run)
    find_program(XAUTH_EXECUTABLE xauth)
    find_program(XDOTOOL_EXECUTABLE xdotool)
    find_program(XKBCOMP_EXECUTABLE xkbcomp)
    find_program(FCITX5_EXECUTABLE fcitx5)
    find_program(FCITX5_REMOTE_EXECUTABLE fcitx5-remote)
    find_program(GDBUS_EXECUTABLE gdbus)
    find_program(DBUS_DAEMON_EXECUTABLE dbus-daemon REQUIRED)
    if(GDBUS_EXECUTABLE)
        add_test(NAME modern-ime-session-shutdown-smoke
            COMMAND bash ${CMAKE_SOURCE_DIR}/tests/integration/run_session_shutdown_smoke.sh
                $<TARGET_FILE:modern-ime-service> $<TARGET_FILE:modern-ime-candidate-ui>)
        set_tests_properties(modern-ime-session-shutdown-smoke PROPERTIES TIMEOUT 16)
    endif()
    if(MODERN_IME_ENABLE_WAYLAND_TESTS)
        find_program(SWAY_EXECUTABLE sway REQUIRED)
        find_program(WTYPE_EXECUTABLE wtype REQUIRED)
        find_program(GRIM_EXECUTABLE grim REQUIRED)
        find_program(WAYLAND_TEST_PYTHON python3 HINTS /usr/bin REQUIRED)
        execute_process(COMMAND ${SWAY_EXECUTABLE} --version OUTPUT_VARIABLE SWAY_VERSION_TEXT)
        if(NOT SWAY_VERSION_TEXT MATCHES "sway version ([0-9]+[.][0-9]+)" OR CMAKE_MATCH_1 VERSION_LESS 1.10)
            message(FATAL_ERROR "Wayland tests require Sway >= 1.10 to render input method popups")
        endif()
        execute_process(COMMAND ${WAYLAND_TEST_PYTHON} -I -c
            "import gi; gi.require_version('Gtk', '3.0'); gi.require_version('Gdk', '3.0'); from gi.repository import Gdk, GLib, Gtk"
            RESULT_VARIABLE GTK_IMPORT_RESULT)
        if(NOT GTK_IMPORT_RESULT EQUAL 0)
            message(FATAL_ERROR "Wayland tests require GTK 3 with its Python GObject introspection dependencies")
        endif()
        if(NOT FCITX5_EXECUTABLE OR NOT FCITX5_REMOTE_EXECUTABLE)
            message(FATAL_ERROR "Wayland tests require fcitx5 and fcitx5-remote")
        endif()
        find_path(FCITX_RUNTIME_ADDONS libwaylandim.so HINTS "${FCITX_INSTALL_ADDONDIR}"
            "/usr/lib/${CMAKE_LIBRARY_ARCHITECTURE}/fcitx5" /usr/lib/fcitx5 /usr/lib64/fcitx5 REQUIRED)
        foreach(module dbus classicui wayland waylandim)
            if(NOT EXISTS "${FCITX_RUNTIME_ADDONS}/lib${module}.so")
                message(FATAL_ERROR "Wayland tests require the Fcitx ${module} addon")
            endif()
        endforeach()
        add_test(NAME modern-ime-fcitx-wayland-smoke
            COMMAND bash ${CMAKE_SOURCE_DIR}/tests/integration/run_fcitx_wayland_smoke.sh
                    ${CMAKE_SOURCE_DIR} $<TARGET_FILE:modern-ime-engine-addon> $<TARGET_FILE:modern-ime-service>
                    ${WAYLAND_TEST_PYTHON} ${SWAY_EXECUTABLE} ${WTYPE_EXECUTABLE} ${GRIM_EXECUTABLE}
                    ${FCITX5_EXECUTABLE} ${FCITX5_REMOTE_EXECUTABLE})
        set_tests_properties(modern-ime-fcitx-wayland-smoke PROPERTIES ENVIRONMENT "LC_ALL=C.UTF-8" TIMEOUT 35)
    endif()
    if(XVFB_RUN_EXECUTABLE AND XAUTH_EXECUTABLE)
        add_test(NAME modern-ime-candidate-ui-x11-smoke
            COMMAND ${XVFB_RUN_EXECUTABLE} -a ${DBUS_RUN_SESSION_EXECUTABLE} ${MODERN_IME_ISOLATED_DBUS_ARGS}
                    $<TARGET_FILE:modern-ime-candidate-ui> --smoke-test)
        set_tests_properties(modern-ime-candidate-ui-x11-smoke PROPERTIES
            ENVIRONMENT "QT_QPA_PLATFORM=xcb"
            TIMEOUT 10)
    endif()
    if(XVFB_RUN_EXECUTABLE AND XAUTH_EXECUTABLE AND XDOTOOL_EXECUTABLE AND XKBCOMP_EXECUTABLE
       AND FCITX5_EXECUTABLE AND FCITX5_REMOTE_EXECUTABLE AND GDBUS_EXECUTABLE)
        add_test(NAME modern-ime-fcitx-composition-smoke
            COMMAND ${XVFB_RUN_EXECUTABLE} -a ${DBUS_RUN_SESSION_EXECUTABLE} ${MODERN_IME_ISOLATED_DBUS_ARGS}
                    bash ${CMAKE_SOURCE_DIR}/tests/integration/run_fcitx_composition_smoke.sh
                    ${CMAKE_SOURCE_DIR}
                    $<TARGET_FILE:modern-ime-engine-addon>
                    $<TARGET_FILE:modern-ime-fcitx-client-smoke>
                    $<TARGET_FILE:modern-ime-candidate-ui>
                    $<TARGET_FILE:modern-ime-service>)
        add_test(NAME modern-ime-fcitx-voice-session-smoke
            COMMAND ${XVFB_RUN_EXECUTABLE} -a ${DBUS_RUN_SESSION_EXECUTABLE} ${MODERN_IME_ISOLATED_DBUS_ARGS}
                    bash ${CMAKE_SOURCE_DIR}/tests/integration/run_fcitx_voice_session_smoke.sh
                    ${CMAKE_SOURCE_DIR}
                    $<TARGET_FILE:modern-ime-engine-addon>
                    $<TARGET_FILE:modern-ime-fcitx-voice-session-smoke>
                    $<TARGET_FILE:modern-ime-candidate-ui>)
        add_test(NAME modern-ime-fcitx-setup-smoke
            COMMAND ${XVFB_RUN_EXECUTABLE} -a ${DBUS_RUN_SESSION_EXECUTABLE} ${MODERN_IME_ISOLATED_DBUS_ARGS}
                    bash ${CMAKE_SOURCE_DIR}/tests/integration/run_fcitx_setup_smoke.sh
                    ${CMAKE_SOURCE_DIR}
                    $<TARGET_FILE:modern-ime-engine-addon>
                    $<TARGET_FILE:modern-ime-service>)
        set_tests_properties(modern-ime-fcitx-setup-smoke PROPERTIES ENVIRONMENT "LC_ALL=C.UTF-8" TIMEOUT 20)
        add_test(NAME modern-ime-settings-launch-smoke
            COMMAND ${XVFB_RUN_EXECUTABLE} -a -s "-screen 0 1366x768x24 -noreset"
                    ${DBUS_RUN_SESSION_EXECUTABLE} ${MODERN_IME_ISOLATED_DBUS_ARGS}
                    bash ${CMAKE_SOURCE_DIR}/tests/integration/run_settings_launch_smoke.sh
                    ${CMAKE_SOURCE_DIR} $<TARGET_FILE:modern-ime-engine-addon>
                    $<TARGET_FILE:modern-ime-settings> $<TARGET_FILE:modern-ime-service>)
        set_tests_properties(modern-ime-settings-launch-smoke PROPERTIES ENVIRONMENT "LC_ALL=C.UTF-8" TIMEOUT 35)
        add_test(NAME modern-ime-settings-x11-smoke
            COMMAND ${XVFB_RUN_EXECUTABLE} -a -s "-screen 0 1366x768x24 -noreset"
                    ${DBUS_RUN_SESSION_EXECUTABLE} ${MODERN_IME_ISOLATED_DBUS_ARGS}
                    bash ${CMAKE_SOURCE_DIR}/tests/integration/run_settings_smoke.sh
                    ${CMAKE_SOURCE_DIR}
                    $<TARGET_FILE:modern-ime-engine-addon>
                    $<TARGET_FILE:modern-ime-settings>
                    $<TARGET_FILE:modern-ime-service>
                    $<TARGET_FILE:modern-ime-candidate-ui>)
        set_tests_properties(modern-ime-settings-x11-smoke PROPERTIES ENVIRONMENT "LC_ALL=C.UTF-8" TIMEOUT 30)
        if(MODERN_IME_SETTINGS_ENGLISH_AVAILABLE)
            add_test(NAME modern-ime-settings-english-smoke
                COMMAND ${XVFB_RUN_EXECUTABLE} -a -s "-screen 0 1366x768x24 -noreset"
                        ${DBUS_RUN_SESSION_EXECUTABLE} ${MODERN_IME_ISOLATED_DBUS_ARGS}
                        bash ${CMAKE_SOURCE_DIR}/tests/integration/run_settings_english_smoke.sh
                        $<TARGET_FILE:modern-ime-settings> $<TARGET_FILE:modern-ime-service>)
            set_tests_properties(modern-ime-settings-english-smoke PROPERTIES ENVIRONMENT "LC_ALL=C.UTF-8" TIMEOUT 35)
        endif()
        add_test(NAME modern-ime-fcitx-context-smoke
            COMMAND ${XVFB_RUN_EXECUTABLE} -a bash ${CMAKE_SOURCE_DIR}/tests/integration/run_fcitx_context_smoke.sh
                    ${CMAKE_SOURCE_DIR}
                    $<TARGET_FILE:modern-ime-engine-addon>
                    $<TARGET_FILE:modern-ime-fcitx-context-smoke>
                    $<TARGET_FILE:modern-ime-candidate-ui>
                    $<TARGET_FILE:modern-ime-service>)
        set_tests_properties(modern-ime-fcitx-context-smoke PROPERTIES ENVIRONMENT "LC_ALL=C.UTF-8" TIMEOUT 90)
        set_tests_properties(modern-ime-fcitx-composition-smoke PROPERTIES ENVIRONMENT "LC_ALL=C.UTF-8" TIMEOUT 35)
        set_tests_properties(modern-ime-fcitx-voice-session-smoke PROPERTIES ENVIRONMENT "LC_ALL=C.UTF-8" TIMEOUT 20)
    elseif(MODERN_IME_REQUIRE_X11_TESTS)
        message(FATAL_ERROR "X11 tests require xvfb-run, xauth, xdotool, xkbcomp, fcitx5, fcitx5-remote and gdbus")
    endif()
    add_test(NAME modern-ime-keyboard-latency COMMAND modern-ime-latency-benchmark)
endif()

add_custom_target(format
    COMMAND clang-format -i $<TARGET_PROPERTY:modern-ime-contracts,SOURCES> $<TARGET_PROPERTY:modern-ime-language-core,SOURCES>
    WORKING_DIRECTORY ${CMAKE_SOURCE_DIR}
    COMMENT "Formatting core C++ sources")
