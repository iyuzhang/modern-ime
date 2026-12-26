find_package(Catch2 3 REQUIRED)
add_library(modern-ime-wrong-runtime MODULE tests/fixtures/wrong_runtime.cpp)
add_executable(modern-ime-tests
    tests/unit/contracts_test.cpp
    tests/unit/candidate_list_test.cpp
    tests/unit/dictionary_packs_test.cpp
    tests/unit/features_test.cpp
    tests/unit/fcitx_layout_test.cpp
    tests/unit/language_core_test.cpp
    tests/unit/lexicon_backup_test.cpp
    tests/unit/lexicon_store_test.cpp
    tests/unit/mixed_pinyin_test.cpp
    tests/unit/persistence_test.cpp
    tests/unit/pinyin_continuation_test.cpp
    tests/unit/pinyin_correction_test.cpp
    tests/unit/pinyin_window_test.cpp
    tests/unit/quantity_test.cpp
    tests/unit/sherpa_test.cpp
    src/voice-worker/sherpa_api.cpp
    tests/unit/technical_input_test.cpp
    tests/unit/voice_format_test.cpp
)
target_link_libraries(modern-ime-tests PRIVATE modern-ime-language-core modern-ime-interface Fcitx5::Core Catch2::Catch2WithMain)
if(MODERN_IME_SETTINGS_ENGLISH_AVAILABLE)
    target_compile_definitions(modern-ime-tests PRIVATE MODERN_IME_TEST_ENGLISH)
endif()
add_dependencies(modern-ime-tests modern-ime-wrong-runtime)
target_compile_definitions(modern-ime-tests PRIVATE WRONG_RUNTIME_PATH="$<TARGET_FILE:modern-ime-wrong-runtime>")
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
    tests/integration/fcitx_theme_smoke.cpp src/settings/classic_theme.cpp
    src/settings/classic_theme.qrc src/shared/appearance.qrc)
target_include_directories(modern-ime-fcitx-theme-smoke PRIVATE src)
target_link_libraries(modern-ime-fcitx-theme-smoke PRIVATE Qt6::Core Qt6::Gui Qt6::Qml)
modern_ime_target_defaults(modern-ime-fcitx-theme-smoke)
add_test(NAME modern-ime-fcitx-theme-smoke
    COMMAND modern-ime-fcitx-theme-smoke ${CMAKE_SOURCE_DIR}/src/shared/CandidateThemes.js)

add_executable(modern-ime-fcitx-client-smoke tests/integration/fcitx_client_smoke.cpp)
target_link_libraries(modern-ime-fcitx-client-smoke PRIVATE Qt6::Core Qt6::Gui Qt6::Qml Qt6::Quick)
modern_ime_target_defaults(modern-ime-fcitx-client-smoke)
# The composition check starts the voice worker through the service to test unavailable audio.
add_dependencies(modern-ime-fcitx-client-smoke modern-ime-engine-addon modern-ime-candidate-ui
                 modern-ime-service modern-ime-voice-worker)

add_executable(modern-ime-fcitx-voice-session-smoke tests/integration/fcitx_voice_session_smoke.cpp)
target_link_libraries(modern-ime-fcitx-voice-session-smoke PRIVATE modern-ime-contracts Qt6::DBus Qt6::Gui Qt6::Qml Qt6::Quick)
modern_ime_target_defaults(modern-ime-fcitx-voice-session-smoke)

add_executable(modern-ime-fcitx-context-smoke
    tests/integration/fcitx_context_acknowledgements.cpp
    tests/integration/fcitx_context_bursts.cpp
    tests/integration/fcitx_context_client.h
    tests/integration/fcitx_context_cursor.cpp
    tests/integration/fcitx_context_digits.cpp
    tests/integration/fcitx_context_learning.cpp
    tests/integration/fcitx_context_prefix.cpp
    tests/integration/fcitx_context_number_spacing.cpp
    tests/integration/fcitx_context_pairs.cpp
    tests/integration/fcitx_context_passthrough.cpp
    tests/integration/fcitx_context_punctuation.cpp
    tests/integration/fcitx_context_smoke.cpp
    tests/integration/fcitx_context_spacing.cpp)
target_link_libraries(modern-ime-fcitx-context-smoke PRIVATE modern-ime-contracts Qt6::Core Qt6::DBus Fcitx5::Utils SQLite3::SQLite3)
modern_ime_target_defaults(modern-ime-fcitx-context-smoke)
if(MODERN_IME_SETTINGS_ENGLISH_AVAILABLE)
    target_compile_definitions(modern-ime-fcitx-context-smoke PRIVATE MODERN_IME_TEST_ENGLISH)
endif()

find_program(DBUS_RUN_SESSION_EXECUTABLE dbus-run-session REQUIRED)
set(MODERN_IME_ISOLATED_DBUS_ARGS --config-file=${CMAKE_SOURCE_DIR}/tests/fixtures/dbus-session-isolated.conf --)
add_executable(modern-ime-service-voice-smoke tests/integration/service_voice_smoke.cpp)
target_link_libraries(modern-ime-service-voice-smoke PRIVATE modern-ime-contracts Qt6::DBus)
modern_ime_target_defaults(modern-ime-service-voice-smoke)
add_test(NAME modern-ime-service-voice-smoke
    COMMAND ${DBUS_RUN_SESSION_EXECUTABLE} ${MODERN_IME_ISOLATED_DBUS_ARGS}
            $<TARGET_FILE:modern-ime-service-voice-smoke> $<TARGET_FILE:modern-ime-service>)
set_tests_properties(modern-ime-service-voice-smoke PROPERTIES TIMEOUT 20)
add_executable(modern-ime-candidate-text-smoke tests/integration/candidate_text_smoke.cpp)
target_link_libraries(modern-ime-candidate-text-smoke PRIVATE Qt6::Core Qt6::Gui Qt6::Qml Qt6::Quick)
modern_ime_target_defaults(modern-ime-candidate-text-smoke)
modern_ime_qml(modern-ime-candidate-text-smoke CandidateTextSmoke.qml
    src/shared/CandidateLabels.js src/candidate-ui/qml/CandidateEntries.qml tests/integration/CandidateTextSmoke.qml)
add_test(NAME modern-ime-candidate-ui-text-smoke
    COMMAND ${DBUS_RUN_SESSION_EXECUTABLE} ${MODERN_IME_ISOLATED_DBUS_ARGS} $<TARGET_FILE:modern-ime-candidate-text-smoke>)
set_tests_properties(modern-ime-candidate-ui-text-smoke PROPERTIES
    ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_QUICK_BACKEND=software"
    TIMEOUT 10)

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
if(MODERN_IME_SETTINGS_ENGLISH_AVAILABLE)
    set(_english_config "${CMAKE_CURRENT_BINARY_DIR}/test-english")
    file(GENERATE OUTPUT "${_english_config}/modern-ime/interface-language" CONTENT "en\n")
    foreach(_case smoke-test smoke-test-voice-error)
        add_test(NAME modern-ime-candidate-ui-english-${_case}
            COMMAND ${DBUS_RUN_SESSION_EXECUTABLE} ${MODERN_IME_ISOLATED_DBUS_ARGS}
                    $<TARGET_FILE:modern-ime-candidate-ui> --${_case})
        set_tests_properties(modern-ime-candidate-ui-english-${_case} PROPERTIES
            ENVIRONMENT "QT_QPA_PLATFORM=offscreen;XDG_CONFIG_HOME=${_english_config};LC_ALL=C.UTF-8"
            TIMEOUT 10)
    endforeach()
endif()
add_executable(modern-ime-practice-smoke tests/integration/typing_practice_smoke.cpp)
target_link_libraries(modern-ime-practice-smoke PRIVATE Qt6::Core Qt6::Gui Qt6::Qml Qt6::Quick)
modern_ime_target_defaults(modern-ime-practice-smoke)
add_test(NAME modern-ime-settings-practice-smoke
    COMMAND ${DBUS_RUN_SESSION_EXECUTABLE} ${MODERN_IME_ISOLATED_DBUS_ARGS} $<TARGET_FILE:modern-ime-practice-smoke>
            ${CMAKE_SOURCE_DIR}/src/settings/qml/TypingPractice.qml)
set_tests_properties(modern-ime-settings-practice-smoke PROPERTIES
    ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_QUICK_BACKEND=software"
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
add_executable(modern-ime-installer-smoke tests/integration/settings_installer_smoke.cpp)
target_link_libraries(modern-ime-installer-smoke PRIVATE modern-ime-settings-controller)
modern_ime_target_defaults(modern-ime-installer-smoke)
add_test(NAME modern-ime-model-installer-smoke
    COMMAND ${DBUS_RUN_SESSION_EXECUTABLE} ${MODERN_IME_ISOLATED_DBUS_ARGS} $<TARGET_FILE:modern-ime-installer-smoke>
        ${CMAKE_SOURCE_DIR}/tests/fixtures/model-installer/modern-ime)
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
    # Give the pointer room to reach the paging buttons even on 640x480 Xvfb defaults.
    add_test(NAME modern-ime-fcitx-composition-smoke
        COMMAND ${XVFB_RUN_EXECUTABLE} -a -s "-screen 0 1280x1024x24 -noreset"
                ${DBUS_RUN_SESSION_EXECUTABLE} ${MODERN_IME_ISOLATED_DBUS_ARGS}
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
    add_test(NAME modern-ime-classic-colors-smoke
        COMMAND ${XVFB_RUN_EXECUTABLE} -a -s "-screen 0 1366x768x24 -noreset"
                ${DBUS_RUN_SESSION_EXECUTABLE} ${MODERN_IME_ISOLATED_DBUS_ARGS}
                bash ${CMAKE_SOURCE_DIR}/tests/integration/run_classic_colors_smoke.sh
                $<TARGET_FILE:modern-ime-settings> $<TARGET_FILE:modern-ime-service>)
    set_tests_properties(modern-ime-classic-colors-smoke PROPERTIES ENVIRONMENT "LC_ALL=C.UTF-8" TIMEOUT 35)
    set(_settings_smoke ${XVFB_RUN_EXECUTABLE} -a -s "-screen 0 1366x768x24 -noreset"
        ${DBUS_RUN_SESSION_EXECUTABLE} ${MODERN_IME_ISOLATED_DBUS_ARGS}
        bash ${CMAKE_SOURCE_DIR}/tests/integration/run_settings_smoke.sh
        ${CMAKE_SOURCE_DIR}
        $<TARGET_FILE:modern-ime-engine-addon>
        $<TARGET_FILE:modern-ime-settings>
        $<TARGET_FILE:modern-ime-service>
        $<TARGET_FILE:modern-ime-candidate-ui>)
    add_test(NAME modern-ime-settings-x11-smoke COMMAND ${_settings_smoke})
    add_test(NAME modern-ime-settings-x11-preference-smoke
        COMMAND ${_settings_smoke} $<TARGET_FILE:modern-ime-fcitx-client-smoke>)
    set_tests_properties(modern-ime-settings-x11-preference-smoke PROPERTIES ENVIRONMENT "LC_ALL=C.UTF-8" TIMEOUT 30)
    set_tests_properties(modern-ime-settings-x11-smoke PROPERTIES
        ENVIRONMENT "LC_ALL=C.UTF-8;MODERN_IME_TEST_TRANSLATIONS=${MODERN_IME_SETTINGS_ENGLISH_AVAILABLE}" TIMEOUT 35)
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
    set_tests_properties(modern-ime-fcitx-composition-smoke PROPERTIES ENVIRONMENT "LC_ALL=C.UTF-8" TIMEOUT 55)
    set_tests_properties(modern-ime-fcitx-voice-session-smoke PROPERTIES ENVIRONMENT "LC_ALL=C.UTF-8" TIMEOUT 30)
elseif(MODERN_IME_REQUIRE_X11_TESTS)
    message(FATAL_ERROR "X11 tests require xvfb-run, xauth, xdotool, xkbcomp, fcitx5, fcitx5-remote and gdbus")
endif()
add_test(NAME modern-ime-keyboard-latency COMMAND modern-ime-latency-benchmark)
