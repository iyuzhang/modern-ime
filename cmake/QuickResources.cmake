set(candidate_qml
    src/shared/CandidateThemes.js
    src/shared/CandidateLabels.js
    src/candidate-ui/qml/CandidateEntries.qml
    src/candidate-ui/qml/CandidateWindow.qml
)
set(settings_qml
    src/settings/qml/ActionButton.qml
    src/settings/qml/AppearancePage.qml
    src/settings/qml/CandidatePreview.qml
    src/settings/qml/CandidateStage.qml
    src/settings/qml/ClassicPreview.qml
    src/settings/qml/ConfirmationDialog.qml
    src/settings/qml/DarkButton.qml
    src/settings/qml/DarkCheckBox.qml
    src/settings/qml/DarkComboBox.qml
    src/settings/qml/DarkSpinBox.qml
    src/settings/qml/DarkSwitch.qml
    src/settings/qml/DarkTextField.qml
    src/settings/qml/DarkToolTip.qml
    src/settings/qml/DesktopSetup.qml
    src/settings/qml/DiagnosticsPage.qml
    src/settings/qml/DictionarySection.qml
    src/settings/qml/ExampleButton.qml
    src/settings/qml/HotkeyCapture.qml
    src/settings/qml/HotkeysPage.qml
    src/settings/qml/InputPage.qml
    src/settings/qml/InstallStatus.qml
    src/settings/qml/LexiconList.qml
    src/settings/qml/LexiconPage.qml
    src/settings/qml/ModalPopup.qml
    src/settings/qml/NativePanelOptions.qml
    src/settings/qml/NavIcon.qml
    src/settings/qml/Navigation.qml
    src/settings/qml/NavigationStatus.qml
    src/settings/qml/OverviewPage.qml
    src/settings/qml/PageScroll.qml
    src/settings/qml/SectionCard.qml
    src/settings/qml/SegmentedControl.qml
    src/settings/qml/SettingsWindow.qml
    src/settings/qml/SourceProtectionDialog.qml
    src/settings/qml/ThemePicker.qml
    src/settings/qml/TypingPractice.qml
    src/settings/qml/VoiceFolderDialog.qml
    src/settings/qml/VoicePage.qml
    src/settings/qml/WordLookupCard.qml
    src/settings/qml/KeyNames.js
    src/settings/qml/PinyinSchemes.js
)

# Qt 6.4 reuses compiled QML by URL and timestamp. Reproducible builds can
# share one resource timestamp even when a component's interface changes.
function(modern_ime_qml target entry)
    set(manifest "")
    foreach(file IN LISTS ARGN)
        get_filename_component(name "${file}" NAME)
        set_source_files_properties("${file}" PROPERTIES QT_RESOURCE_ALIAS "${name}")
        set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/${file}")
        file(SHA256 "${CMAKE_CURRENT_SOURCE_DIR}/${file}" digest)
        string(APPEND manifest "${name}=${digest}\n")
    endforeach()
    string(SHA256 revision "${manifest}")
    set(prefix "/qml/${revision}")
    qt6_add_resources(${target} "${target}-components" PREFIX "${prefix}" FILES ${ARGN})
    target_compile_definitions(${target} PRIVATE MODERN_IME_QML_URL="qrc:${prefix}/${entry}")
endfunction()

modern_ime_qml(modern-ime-candidate-ui CandidateWindow.qml ${candidate_qml})
modern_ime_qml(modern-ime-settings SettingsWindow.qml ${candidate_qml} ${settings_qml})
