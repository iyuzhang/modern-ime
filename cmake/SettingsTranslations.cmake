target_sources(modern-ime-settings PRIVATE
    src/settings/settings_language.cpp
    src/settings/settings_language.h)

foreach(_client modern-ime-settings modern-ime-candidate-ui modern-ime-engine-addon)
    target_link_libraries(${_client} PRIVATE modern-ime-interface)
endforeach()

option(MODERN_IME_REQUIRE_TRANSLATIONS "Require a bilingual settings application" OFF)
find_program(MODERN_IME_LRELEASE_EXECUTABLE
    NAMES lrelease-qt6 lrelease6 lrelease
    HINTS /usr/lib/qt6/bin /usr/lib64/qt6/bin /usr/libexec/qt6 /usr/local/lib/qt6/bin
    DOC "Qt 6 lrelease executable for the English settings interface")
set(MODERN_IME_SETTINGS_ENGLISH_AVAILABLE OFF)
if(MODERN_IME_LRELEASE_EXECUTABLE)
    execute_process(COMMAND "${MODERN_IME_LRELEASE_EXECUTABLE}" -version
        OUTPUT_VARIABLE _lrelease_version ERROR_VARIABLE _lrelease_version
        RESULT_VARIABLE _lrelease_result)
    if(_lrelease_result EQUAL 0 AND _lrelease_version MATCHES "version 6[.]")
        set(MODERN_IME_SETTINGS_ENGLISH_AVAILABLE ON)
    endif()
endif()

if(MODERN_IME_SETTINGS_ENGLISH_AVAILABLE)
    set(_settings_ts "${CMAKE_CURRENT_SOURCE_DIR}/src/settings/i18n/modern-ime_en.ts")
    set(_settings_qm "${CMAKE_CURRENT_BINARY_DIR}/modern-ime_en.qm")
    add_custom_command(OUTPUT "${_settings_qm}"
        COMMAND "${MODERN_IME_LRELEASE_EXECUTABLE}" "${_settings_ts}" -nounfinished -qm "${_settings_qm}"
        DEPENDS "${_settings_ts}"
        VERBATIM)
    qt6_add_resources(modern-ime-interface interface_translations
        PREFIX "/i18n"
        BASE "${CMAKE_CURRENT_BINARY_DIR}"
        FILES "${_settings_qm}")
elseif(MODERN_IME_REQUIRE_TRANSLATIONS)
    message(FATAL_ERROR "A bilingual settings application requires Qt 6 lrelease (qt6-l10n-tools)")
else()
    message(STATUS "Building the Chinese-only settings interface because Qt 6 lrelease is unavailable")
endif()
