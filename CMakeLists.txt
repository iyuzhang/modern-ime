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
option(MODERN_IME_ENABLE_DOWNLOADS "Include optional speech and dictionary installers" ON)
option(MODERN_IME_USER_INSTALL "Use full paths for a private Fcitx plugin and desktop launcher" OFF)
option(MODERN_IME_REQUIRE_X11_TESTS "Fail configuration when X11 test tools are missing" OFF)
option(MODERN_IME_ENABLE_WAYLAND_TESTS "Exercise native Wayland input under Sway 1.10 or newer" OFF)
if(MODERN_IME_ENABLE_WAYLAND_TESTS AND NOT BUILD_TESTING)
    message(FATAL_ERROR "Wayland tests require BUILD_TESTING=ON")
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

add_library(modern-ime-interface STATIC
    src/shared/interface_language.cpp
    src/shared/panel_text.cpp)
target_link_libraries(modern-ime-interface PUBLIC modern-ime-contracts)
modern_ime_target_defaults(modern-ime-interface)

add_library(modern-ime-language-core STATIC
    src/language-core/dictionary_files.cpp
    src/language-core/english_completer.cpp
    src/language-core/input_classifier.cpp
    src/language-core/language_core.cpp
    src/language-core/lexicon_backup.cpp
    src/language-core/lexicon_store.cpp
    src/language-core/numbered_identifiers.cpp
    src/language-core/opencc_converter.cpp
    src/language-core/mixed_pinyin.cpp
    src/language-core/pinyin_continuation.cpp
    src/language-core/pinyin_correction.cpp
    src/language-core/pinyin_engine.cpp
    src/language-core/pinyin_vocabulary.cpp
    src/language-core/pinyin_window.cpp
    src/language-core/punctuation_engine.cpp
    src/language-core/quantity.cpp
    src/language-core/chinese_numbers.cpp
    src/language-core/special_input.cpp
    src/language-core/voice_format.cpp
    src/language-core/u_mode_resolver.cpp
    src/language-core/user_dictionary.cpp
)
set_target_properties(modern-ime-contracts modern-ime-interface modern-ime-language-core
    PROPERTIES POSITION_INDEPENDENT_CODE ON)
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
    target_link_libraries(modern-ime-asr-smoke PRIVATE modern-ime-language-core Qt6::Core ${CMAKE_DL_LIBS})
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

add_library(modern-ime-settings-controller STATIC
    src/settings/gnome_login.cpp
    src/settings/settings_controller.cpp
    src/settings/settings_controller_fcitx.cpp
    src/settings/settings_controller_lexicon.cpp
    src/settings/settings_controller_installer.cpp
    src/settings/classic_colors.cpp
    src/settings/classic_theme.cpp
)
target_link_libraries(modern-ime-settings-controller PUBLIC modern-ime-contracts Qt6::DBus Qt6::Gui)
modern_ime_target_defaults(modern-ime-settings-controller)

add_executable(modern-ime-settings
    src/settings/main.cpp
    src/settings/word_lookup.cpp
    src/settings/classic_theme.qrc
    src/shared/appearance.qrc
)
target_link_libraries(modern-ime-settings PRIVATE modern-ime-settings-controller modern-ime-language-core
    Qt6::Qml Qt6::Quick Qt6::QuickControls2)
if(MODERN_IME_ENABLE_DOWNLOADS)
    set(installer_directory "${CMAKE_INSTALL_FULL_DATADIR}/modern-ime")
else()
    set(installer_directory "")
endif()
target_compile_definitions(modern-ime-settings PRIVATE MODERN_IME_INSTALLER_DIRECTORY="${installer_directory}")
modern_ime_target_defaults(modern-ime-settings)
include(cmake/QuickResources.cmake)

add_library(modern-ime-engine-addon MODULE
    src/fcitx-engine/engine.cpp
    src/fcitx-engine/engine_client_updates.cpp
    src/fcitx-engine/engine_composition.cpp
    src/fcitx-engine/engine_factory.cpp
    src/fcitx-engine/engine_learning.cpp
    src/fcitx-engine/engine_panel.cpp
    src/fcitx-engine/engine_passthrough.cpp
    src/fcitx-engine/engine_paired_edit.cpp
    src/fcitx-engine/engine_pending_text.cpp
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

include(cmake/SettingsTranslations.cmake)
include(cmake/Install.cmake)
if(BUILD_TESTING)
    include(cmake/Tests.cmake)
endif()

# Restrict formatting to source files, excluding generated Qt artifacts.
file(GLOB core_format_sources CONFIGURE_DEPENDS
    src/contracts/*.cpp src/contracts/*.h
    src/language-core/*.cpp src/language-core/*.h)
add_custom_target(format
    COMMAND clang-format -i ${core_format_sources}
    WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
    COMMENT "Formatting core C++ sources"
    VERBATIM)
