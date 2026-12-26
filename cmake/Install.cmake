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
# Fcitx can see data files under other XDG prefixes, but its default plugin
# search path is tied to the installation that provided Fcitx5Utils.
if(MODERN_IME_USER_INSTALL OR NOT FCITX_INSTALL_USE_FCITX_SYS_PATHS OR
   NOT "${CMAKE_INSTALL_FULL_LIBDIR}/fcitx5" STREQUAL "${FCITX_INSTALL_ADDONDIR}")
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
        data/fcitx5/modernime.conf data/modern-ime-settings.desktop)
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
if(MODERN_IME_ENABLE_DOWNLOADS)
    install(PROGRAMS tools/install-voice-model.sh tools/install-dictionary.sh DESTINATION ${CMAKE_INSTALL_DATADIR}/modern-ime)
endif()
install(DIRECTORY docs/man/ DESTINATION ${CMAKE_INSTALL_MANDIR}/man1 FILES_MATCHING PATTERN "*.1")
if(MODERN_IME_INSTALL_DOCS)
    install(FILES README.md README.en.md CONTRIBUTING.md CHANGELOG.md LICENSE PRIVACY.md SECURITY.md THIRD_PARTY.md
        DESTINATION ${CMAKE_INSTALL_DATADIR}/doc/modern-ime)
    install(DIRECTORY LICENSES DESTINATION ${CMAKE_INSTALL_DATADIR}/doc/modern-ime)
    install(DIRECTORY docs DESTINATION ${CMAKE_INSTALL_DATADIR}/doc/modern-ime PATTERN man EXCLUDE)
endif()
install(FILES
    "${MODERN_IME_GENERATED_DATA_DIR}/systemd/modern-ime-service.service"
    "${MODERN_IME_GENERATED_DATA_DIR}/systemd/modern-ime-ui.service"
    DESTINATION ${MODERN_IME_SYSTEMD_USER_UNIT_DIR})
