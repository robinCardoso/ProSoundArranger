cmake_minimum_required(VERSION 3.24)
project(ProSoundArranger VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
set(CMAKE_AUTOUIC ON)

find_package(Qt6 REQUIRED COMPONENTS Widgets Test)

set(MINIAUDIO_INCLUDE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/third_party/miniaudio")
if(EXISTS "${MINIAUDIO_INCLUDE_DIR}/miniaudio.h")
    set(HAVE_MINIAUDIO TRUE)
else()
    set(HAVE_MINIAUDIO FALSE)
    message(STATUS "miniaudio.h not found in ${MINIAUDIO_INCLUDE_DIR}. Building AudioEngine in stub mode.")
endif()

option(PROSOUND_ENABLE_ASIO "Enable optional Steinberg ASIO SDK support" OFF)
set(ASIO_SDK_DIR "" CACHE PATH "Path to local Steinberg ASIO SDK")
if(PROSOUND_ENABLE_ASIO)
    if(NOT EXISTS "${ASIO_SDK_DIR}/common/asio.h")
        message(FATAL_ERROR "PROSOUND_ENABLE_ASIO=ON, but ASIO_SDK_DIR ('${ASIO_SDK_DIR}') does not contain common/asio.h.")
    endif()
    message(STATUS "ASIO SDK enabled from: ${ASIO_SDK_DIR}")
endif()

option(PROSOUND_ENABLE_FLUIDSYNTH "Enable FluidSynth SF2 backend (LGPL-2.1 dynamic)" ON)
if(PROSOUND_ENABLE_FLUIDSYNTH)
    find_package(PkgConfig QUIET)
    if(PkgConfig_FOUND)
        pkg_check_modules(FLUIDSYNTH QUIET IMPORTED_TARGET fluidsynth)
    endif()
    if(FLUIDSYNTH_FOUND)
        message(STATUS "FluidSynth ${FLUIDSYNTH_VERSION} enabled (dynamic linking)")
    else()
        message(STATUS "FluidSynth not found; building without FluidSynthSource.")
    endif()
endif()

set(PROSOUND_APP_SOURCES
    src/core/ArrangerCore.hpp
    src/core/ArrangerCore.cpp
    src/core/AudioCommands.hpp
    src/core/CatalogPersistence.hpp
    src/core/CatalogPersistence.cpp
    src/core/ChordRecognizer.hpp
    src/core/ChordRecognizer.cpp
    src/core/SoundCatalog.hpp
    src/core/SoundCatalog.cpp
    src/core/SpscQueue.hpp
    src/midi/MidiInputManager.hpp
    src/midi/MidiInputManager.cpp
    src/midi/MidiOutputManager.hpp
    src/midi/MidiOutputManager.cpp
    src/midi/MidiFirewall.cpp
    src/midi/MidiAuditLogger.cpp
    src/midi/KorgMidiRouter.hpp
    src/midi/KorgMidiRouter.cpp
    src/midi/KorgIdentityVerifier.cpp
    src/midi/KorgIdentityVerifier.hpp
    third_party/rtmidi/RtMidi.h
    third_party/rtmidi/RtMidi.cpp
    src/audio/miniaudio_impl.cpp
    src/audio/AudioEngine.hpp
    src/audio/AudioEngine.cpp
    src/audio/ISoundSource.hpp
    src/audio/SoundFontSource.hpp
    src/audio/SoundFontSource.cpp
    src/audio/SoundBankManager.hpp
    src/audio/SoundBankManager.cpp
    $<$<BOOL:${FLUIDSYNTH_FOUND}>:src/audio/FluidSynthSource.hpp>
    $<$<BOOL:${FLUIDSYNTH_FOUND}>:src/audio/FluidSynthSource.cpp>
    src/core/SoundLibraryController.hpp
    src/core/SoundLibraryController.cpp
    src/core/MidiLibraryManager.hpp
    src/core/MidiLibraryManager.cpp
    src/core/MidiFilePlayer.hpp
    src/core/MidiFilePlayer.cpp
    src/core/KorgUsbTransfer.hpp
    src/core/KorgUsbTransfer.cpp
    src/core/KorgStyleBankBuilder.hpp
    src/core/KorgStyleBankBuilder.cpp
    src/core/SetStyleImporter.hpp
    src/core/SetStyleImporter.cpp
    src/core/KorgStyleModel.hpp
    src/core/KorgStyleModel.cpp
    src/core/KorgMidiStylePlayer.hpp
    src/core/KorgMidiStylePlayer.cpp
    src/core/CatalogPersistence.hpp
    src/core/CatalogPersistence.cpp
    src/ui/MainWindow.hpp
    src/ui/MainWindow.cpp
    src/core/StyleBrowserController.cpp
    src/core/StyleBrowserController.hpp
    src/core/KorgUsbOrchestrator.cpp
    src/core/KorgUsbOrchestrator.hpp
    src/core/RegistrationMemoryController.cpp
    src/core/RegistrationMemoryController.hpp
    src/midi/MidiInputRouterController.cpp
    src/midi/MidiInputRouterController.hpp
    src/midi/MidiActivityMonitor.cpp
    src/midi/MidiActivityMonitor.hpp
    src/ui/ThemeLoader.hpp
    src/ui/ThemeLoader.cpp
    src/ui/GraphicsComboHelper.hpp
    src/ui/GraphicsComboHelper.cpp
    src/ui/dialogs/PresetPickerDialog.hpp
    src/ui/dialogs/PresetPickerDialog.cpp
    src/ui/dialogs/DeviceVerificationDialog.hpp
    src/ui/dialogs/DeviceVerificationDialog.cpp
    src/ui/dialogs/OperationModeDialog.hpp
    src/ui/dialogs/OperationModeDialog.cpp
    src/ui/dialogs/KorgUsbTransferDialog.hpp
    src/ui/dialogs/KorgUsbTransferDialog.cpp
    src/ui/dialogs/SetStyleImportDialog.hpp
    src/ui/dialogs/SetStyleImportDialog.cpp
    src/ui/SplitWidgets.hpp
    src/ui/widgets/ChannelStrip.hpp
    src/ui/widgets/MixerPanel.hpp
    src/ui/widgets/MixerPanel.cpp
    src/ui/widgets/RoundKnob.hpp
    src/ui/widgets/RoundKnob.cpp
    src/ui/widgets/PadsAuxPanel.hpp
    src/ui/widgets/PadsAuxPanel.cpp
    src/ui/widgets/RegistrationBar.hpp
    src/ui/widgets/RegistrationBar.cpp
    src/ui/widgets/HwStripButton.hpp
    src/ui/widgets/HwStripButton.cpp
    src/ui/widgets/HwStripButton.hpp
    src/ui/widgets/HwStripButton.cpp
    src/ui/widgets/RhythmStrip.hpp
    src/ui/widgets/RhythmStrip.cpp
    src/ui/lcd/AudioView.hpp
    src/ui/lcd/AudioView.cpp
    src/ui/lcd/BrowserView.hpp
    src/ui/lcd/BrowserView.cpp
    src/ui/lcd/KbdSetView.hpp
    src/ui/lcd/KbdSetView.cpp
    src/ui/lcd/MenuView.hpp
    src/ui/lcd/MenuView.cpp
    src/ui/lcd/MidiPlayerView.hpp
    src/ui/lcd/MidiPlayerView.cpp
    src/ui/lcd/PadView.hpp
    src/ui/lcd/PadView.cpp
    src/ui/lcd/SplitView.hpp
    src/ui/lcd/SplitView.cpp
    src/ui/lcd/LcdPanel.hpp
    src/ui/lcd/LcdPanel.cpp
)

add_executable(ProSoundArranger
    src/main.cpp
    ${PROSOUND_APP_SOURCES}
)

target_include_directories(ProSoundArranger PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/src"
    "${MINIAUDIO_INCLUDE_DIR}"
    "${CMAKE_CURRENT_SOURCE_DIR}/third_party/rtmidi"
    "${CMAKE_CURRENT_SOURCE_DIR}/third_party/tinysoundfont"
)

target_link_libraries(ProSoundArranger PRIVATE
    Qt6::Widgets
)

if(WIN32)
    target_link_libraries(ProSoundArranger PRIVATE ole32 winmm)
    target_compile_definitions(ProSoundArranger PRIVATE __WINDOWS_MM__)
endif()

if(HAVE_MINIAUDIO)
    target_compile_definitions(ProSoundArranger PRIVATE PROSOUND_HAVE_MINIAUDIO=1)
endif()

if(PROSOUND_ENABLE_ASIO)
    target_compile_definitions(ProSoundArranger PRIVATE PROSOUND_HAVE_ASIO=1)
    target_include_directories(ProSoundArranger PRIVATE
        "${ASIO_SDK_DIR}/common"
        "${ASIO_SDK_DIR}/host"
        "${ASIO_SDK_DIR}/host/pc"
    )
endif()

# P2.3 E2E real: instancia o MainWindow de verdade (mesmas fontes do app) e
# exercita o caminho completo: carregar .STY -> clicar botoes -> simulationLog.
add_executable(P2_3E2ETests
    tests/P2_3E2ETests.cpp
    ${PROSOUND_APP_SOURCES}
)
target_include_directories(P2_3E2ETests PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/src"
    "${MINIAUDIO_INCLUDE_DIR}"
    "${CMAKE_CURRENT_SOURCE_DIR}/third_party/rtmidi"
    "${CMAKE_CURRENT_SOURCE_DIR}/third_party/tinysoundfont"
)
target_link_libraries(P2_3E2ETests PRIVATE Qt6::Widgets Qt6::Test)
if(WIN32)
    target_link_libraries(P2_3E2ETests PRIVATE ole32 winmm)
    target_compile_definitions(P2_3E2ETests PRIVATE __WINDOWS_MM__)
endif()
if(HAVE_MINIAUDIO)
    target_compile_definitions(P2_3E2ETests PRIVATE PROSOUND_HAVE_MINIAUDIO=1)
endif()
if(PROSOUND_ENABLE_ASIO)
    target_compile_definitions(P2_3E2ETests PRIVATE PROSOUND_HAVE_ASIO=1)
    target_include_directories(P2_3E2ETests PRIVATE
        "${ASIO_SDK_DIR}/common"
        "${ASIO_SDK_DIR}/host"
        "${ASIO_SDK_DIR}/host/pc"
    )
endif()
add_test(NAME P2_3E2ETests COMMAND P2_3E2ETests)
add_executable(KorgUsbUiTests
    tests/KorgUsbUiTests.cpp
    ${PROSOUND_APP_SOURCES}
)
target_include_directories(KorgUsbUiTests PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/src"
    "${MINIAUDIO_INCLUDE_DIR}"
    "${CMAKE_CURRENT_SOURCE_DIR}/third_party/rtmidi"
    "${CMAKE_CURRENT_SOURCE_DIR}/third_party/tinysoundfont"
)
target_link_libraries(KorgUsbUiTests PRIVATE Qt6::Widgets Qt6::Test)
if(WIN32)
    target_link_libraries(KorgUsbUiTests PRIVATE ole32 winmm)
    target_compile_definitions(KorgUsbUiTests PRIVATE __WINDOWS_MM__)
endif()
if(HAVE_MINIAUDIO)
    target_compile_definitions(KorgUsbUiTests PRIVATE PROSOUND_HAVE_MINIAUDIO=1)
endif()
if(PROSOUND_ENABLE_ASIO)
    target_compile_definitions(KorgUsbUiTests PRIVATE PROSOUND_HAVE_ASIO=1)
    target_include_directories(KorgUsbUiTests PRIVATE
        "${ASIO_SDK_DIR}/common"
        "${ASIO_SDK_DIR}/host"
        "${ASIO_SDK_DIR}/host/pc"
    )
endif()
add_test(NAME KorgUsbUiTests COMMAND KorgUsbUiTests)

enable_testing()
add_executable(ProSoundTests
    tests/MidiChordTests.cpp
    src/core/SoundCatalog.cpp
    src/core/ArrangerCore.hpp
    src/core/ArrangerCore.cpp
    src/core/CatalogPersistence.hpp
    src/core/CatalogPersistence.cpp
    src/core/ChordRecognizer.hpp
    src/core/ChordRecognizer.cpp
    src/midi/MidiInputManager.hpp
    src/midi/MidiInputManager.cpp
    src/midi/MidiOutputManager.hpp
    src/midi/MidiOutputManager.cpp
    src/midi/MidiFirewall.cpp
    src/midi/MidiAuditLogger.cpp
    src/midi/KorgMidiRouter.hpp
    src/midi/KorgMidiRouter.cpp
    src/midi/KorgIdentityVerifier.cpp
    src/midi/KorgIdentityVerifier.hpp
    third_party/rtmidi/RtMidi.h
    third_party/rtmidi/RtMidi.cpp
)
target_include_directories(ProSoundTests PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/src"
    "${CMAKE_CURRENT_SOURCE_DIR}/third_party/rtmidi"
)
target_link_libraries(ProSoundTests PRIVATE Qt6::Core)
if(WIN32)
    target_link_libraries(ProSoundTests PRIVATE winmm)
    target_compile_definitions(ProSoundTests PRIVATE __WINDOWS_MM__)
endif()
add_test(NAME MidiChordTests COMMAND ProSoundTests)

add_executable(AudioBackendTests
    tests/AudioBackendTests.cpp
    src/core/SoundCatalog.cpp
    src/core/ArrangerCore.hpp
    src/core/ArrangerCore.cpp
    src/core/CatalogPersistence.hpp
    src/core/CatalogPersistence.cpp
    src/core/ChordRecognizer.hpp
    src/core/ChordRecognizer.cpp
    src/audio/AudioEngine.hpp
    src/audio/AudioEngine.cpp
    src/audio/ISoundSource.hpp
    src/audio/SoundFontSource.hpp
    src/audio/SoundFontSource.cpp
    src/audio/SoundBankManager.hpp
    src/audio/SoundBankManager.cpp
    $<$<BOOL:${FLUIDSYNTH_FOUND}>:src/audio/FluidSynthSource.hpp>
    $<$<BOOL:${FLUIDSYNTH_FOUND}>:src/audio/FluidSynthSource.cpp>
    src/audio/miniaudio_impl.cpp
)
target_include_directories(AudioBackendTests PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/src"
    "${MINIAUDIO_INCLUDE_DIR}"
    "${CMAKE_CURRENT_SOURCE_DIR}/third_party/tinysoundfont"
)
if(WIN32)
    target_link_libraries(AudioBackendTests PRIVATE ole32 winmm Qt6::Core)
endif()
if(HAVE_MINIAUDIO)
    target_compile_definitions(AudioBackendTests PRIVATE PROSOUND_HAVE_MINIAUDIO=1)
endif()
add_test(NAME AudioBackendTests COMMAND AudioBackendTests)

add_executable(SoundCatalogTests
    tests/SoundCatalogTests.cpp
    src/core/SoundCatalog.hpp
    src/core/SoundCatalog.cpp
)
target_include_directories(SoundCatalogTests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src")
add_test(NAME SoundCatalogTests COMMAND SoundCatalogTests)

add_executable(SoundFontTests
    tests/SoundFontTests.cpp
    src/core/SoundCatalog.hpp
    src/core/SoundCatalog.cpp
    src/audio/ISoundSource.hpp
    src/audio/SoundFontSource.hpp
    src/audio/SoundFontSource.cpp
    src/audio/SoundBankManager.hpp
    src/audio/SoundBankManager.cpp
    $<$<BOOL:${FLUIDSYNTH_FOUND}>:src/audio/FluidSynthSource.hpp>
    $<$<BOOL:${FLUIDSYNTH_FOUND}>:src/audio/FluidSynthSource.cpp>
)
target_include_directories(SoundFontTests PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/src"
    "${CMAKE_CURRENT_SOURCE_DIR}/third_party/tinysoundfont"
)
add_test(NAME SoundFontTests COMMAND SoundFontTests)

add_executable(SoundBankManagerTests
    tests/SoundBankManagerTests.cpp
    src/core/SoundCatalog.hpp
    src/core/SoundCatalog.cpp
    src/audio/ISoundSource.hpp
    src/audio/SoundFontSource.hpp
    src/audio/SoundFontSource.cpp
    src/audio/SoundBankManager.hpp
    src/audio/SoundBankManager.cpp
    $<$<BOOL:${FLUIDSYNTH_FOUND}>:src/audio/FluidSynthSource.hpp>
    $<$<BOOL:${FLUIDSYNTH_FOUND}>:src/audio/FluidSynthSource.cpp>
    src/audio/SoundBankManager.hpp
    src/audio/SoundBankManager.cpp
    $<$<BOOL:${FLUIDSYNTH_FOUND}>:src/audio/FluidSynthSource.hpp>
    $<$<BOOL:${FLUIDSYNTH_FOUND}>:src/audio/FluidSynthSource.cpp>
)
target_include_directories(SoundBankManagerTests PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/src"
    "${CMAKE_CURRENT_SOURCE_DIR}/third_party/tinysoundfont"
)
add_test(NAME SoundBankManagerTests COMMAND SoundBankManagerTests)

add_executable(SoundLibraryControllerTests
    tests/SoundLibraryControllerTests.cpp
    src/core/SoundCatalog.hpp
    src/core/SoundCatalog.cpp
    src/core/SoundLibraryController.hpp
    src/core/SoundLibraryController.cpp
    src/core/MidiLibraryManager.hpp
    src/core/MidiLibraryManager.cpp
    src/core/MidiFilePlayer.hpp
    src/core/MidiFilePlayer.cpp
    src/core/SetStyleImporter.hpp
    src/core/SetStyleImporter.cpp
    src/core/KorgStyleModel.hpp
    src/core/KorgStyleModel.cpp
    src/core/KorgMidiStylePlayer.hpp
    src/core/KorgMidiStylePlayer.cpp
    src/core/CatalogPersistence.hpp
    src/core/CatalogPersistence.cpp
    src/audio/ISoundSource.hpp
    src/audio/AudioEngine.hpp
    src/audio/AudioEngine.cpp
    src/audio/SoundFontSource.hpp
    src/audio/SoundFontSource.cpp
    src/audio/SoundBankManager.hpp
    src/audio/SoundBankManager.cpp
    $<$<BOOL:${FLUIDSYNTH_FOUND}>:src/audio/FluidSynthSource.hpp>
    $<$<BOOL:${FLUIDSYNTH_FOUND}>:src/audio/FluidSynthSource.cpp>
)
target_include_directories(SoundLibraryControllerTests PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/src"
    "${CMAKE_CURRENT_SOURCE_DIR}/third_party/tinysoundfont"
    "${CMAKE_CURRENT_SOURCE_DIR}/third_party/miniaudio"
)
target_link_libraries(SoundLibraryControllerTests PRIVATE Qt6::Core)
add_test(NAME SoundLibraryControllerTests COMMAND SoundLibraryControllerTests)

add_executable(MultiLibraryTests
    tests/MultiLibraryTests.cpp
    src/core/SoundCatalog.hpp
    src/core/SoundCatalog.cpp
)
target_include_directories(MultiLibraryTests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src")
add_test(NAME MultiLibraryTests COMMAND MultiLibraryTests)

add_executable(CatalogPersistenceTests
    tests/CatalogPersistenceTests.cpp
    src/core/SoundCatalog.hpp
    src/core/SoundCatalog.cpp
    src/core/CatalogPersistence.hpp
    src/core/CatalogPersistence.cpp
)
target_include_directories(CatalogPersistenceTests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src")
target_link_libraries(CatalogPersistenceTests PRIVATE Qt6::Core)
add_test(NAME CatalogPersistenceTests COMMAND CatalogPersistenceTests)

add_executable(MidiLibraryManagerTests
    tests/MidiLibraryManagerTests.cpp
    src/core/MidiLibraryManager.hpp
    src/core/MidiLibraryManager.cpp
    src/core/MidiFilePlayer.hpp
    src/core/MidiFilePlayer.cpp
    src/core/SetStyleImporter.hpp
    src/core/SetStyleImporter.cpp
    src/core/KorgStyleModel.hpp
    src/core/KorgStyleModel.cpp
    src/core/KorgMidiStylePlayer.hpp
    src/core/KorgMidiStylePlayer.cpp
)
target_include_directories(MidiLibraryManagerTests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src")
target_link_libraries(MidiLibraryManagerTests PRIVATE Qt6::Core)
add_test(NAME MidiLibraryManagerTests COMMAND MidiLibraryManagerTests)

add_executable(MidiFilePlayerTests
    tests/MidiFilePlayerTests.cpp
    src/core/MidiFilePlayer.hpp
    src/core/MidiFilePlayer.cpp
    src/core/SetStyleImporter.hpp
    src/core/SetStyleImporter.cpp
    src/core/KorgStyleModel.hpp
    src/core/KorgStyleModel.cpp
    src/core/KorgMidiStylePlayer.hpp
    src/core/KorgMidiStylePlayer.cpp
)
target_include_directories(MidiFilePlayerTests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src")
target_link_libraries(MidiFilePlayerTests PRIVATE Qt6::Core)
add_test(NAME MidiFilePlayerTests COMMAND MidiFilePlayerTests)

if(FLUIDSYNTH_FOUND)
    foreach(_tgt IN ITEMS ProSoundArranger P2_3E2ETests KorgUsbUiTests AudioBackendTests SoundFontTests SoundBankManagerTests SoundLibraryControllerTests)
        target_compile_definitions(${_tgt} PRIVATE PROSOUND_HAVE_FLUIDSYNTH=1)
        target_link_libraries(${_tgt} PRIVATE PkgConfig::FLUIDSYNTH)
    endforeach()

    add_executable(FluidSynthTests
        tests/FluidSynthTests.cpp
        src/core/SoundCatalog.hpp
        src/core/SoundCatalog.cpp
        src/core/MidiFilePlayer.hpp
        src/core/MidiFilePlayer.cpp
    src/core/SetStyleImporter.hpp
    src/core/SetStyleImporter.cpp
    src/core/KorgStyleModel.hpp
    src/core/KorgStyleModel.cpp
    src/core/KorgMidiStylePlayer.hpp
    src/core/KorgMidiStylePlayer.cpp
        src/audio/ISoundSource.hpp
        src/audio/SoundFontSource.hpp
        src/audio/SoundFontSource.cpp
        src/audio/FluidSynthSource.hpp
        src/audio/FluidSynthSource.cpp
        src/audio/SoundBankManager.hpp
        src/audio/SoundBankManager.cpp
        src/audio/OfflineMidiRenderer.hpp
        src/audio/OfflineMidiRenderer.cpp
    )
    target_compile_definitions(FluidSynthTests PRIVATE PROSOUND_HAVE_FLUIDSYNTH=1)
    target_include_directories(FluidSynthTests PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/src"
        "${CMAKE_CURRENT_SOURCE_DIR}/third_party/tinysoundfont"
    )
target_link_libraries(FluidSynthTests PRIVATE PkgConfig::FLUIDSYNTH)
target_link_libraries(FluidSynthTests PRIVATE Qt6::Core)
add_test(NAME FluidSynthTests COMMAND FluidSynthTests)
endif()

add_executable(KorgMidiRouterTests
    tests/KorgMidiRouterTests.cpp
    src/core/ArrangerCore.hpp
    src/core/ArrangerCore.cpp
    src/core/ChordRecognizer.hpp
    src/core/ChordRecognizer.cpp
    src/midi/MidiOutputManager.hpp
    src/midi/MidiOutputManager.cpp
    src/midi/MidiFirewall.cpp
    src/midi/MidiAuditLogger.cpp
    src/midi/KorgMidiRouter.hpp
    src/midi/KorgMidiRouter.cpp
    src/midi/KorgIdentityVerifier.cpp
    src/midi/KorgIdentityVerifier.hpp
    third_party/rtmidi/RtMidi.h
    third_party/rtmidi/RtMidi.cpp
)
target_include_directories(KorgMidiRouterTests PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/src"
    "${CMAKE_CURRENT_SOURCE_DIR}/third_party/rtmidi"
)
target_link_libraries(KorgMidiRouterTests PRIVATE Qt6::Core)
if(WIN32)
    target_link_libraries(KorgMidiRouterTests PRIVATE winmm)
endif()
add_test(NAME KorgMidiRouterTests COMMAND KorgMidiRouterTests)

add_executable(AudioViewTests
    tests/AudioViewTests.cpp
    src/ui/lcd/AudioView.hpp
    src/ui/lcd/AudioView.cpp
    src/ui/GraphicsComboHelper.hpp
    src/ui/GraphicsComboHelper.cpp
    src/audio/AudioEngine.hpp
)
target_include_directories(AudioViewTests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src")
target_link_libraries(AudioViewTests PRIVATE Qt6::Widgets Qt6::Test)
add_test(NAME AudioViewTests COMMAND AudioViewTests)

add_executable(ThemeLoaderTests
    tests/ThemeLoaderTests.cpp
    src/ui/ThemeLoader.hpp
    src/ui/ThemeLoader.cpp
    src/ui/lcd/MenuView.hpp
    src/ui/lcd/MenuView.cpp
)
target_include_directories(ThemeLoaderTests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src")
target_link_libraries(ThemeLoaderTests PRIVATE Qt6::Widgets Qt6::Test)
add_test(NAME ThemeLoaderTests COMMAND ThemeLoaderTests)


add_executable(MidiFirewallTests
    tests/MidiFirewallTests.cpp
    src/midi/MidiSecurityTypes.hpp
    src/midi/MidiFirewall.hpp
    src/midi/MidiFirewall.cpp
)
target_include_directories(MidiFirewallTests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src")
add_test(NAME MidiFirewallTests COMMAND MidiFirewallTests)

add_executable(KorgIdentityVerifierTests
    tests/KorgIdentityVerifierTests.cpp
    src/midi/MidiSecurityTypes.hpp
    src/midi/MidiFirewall.hpp
    src/midi/MidiFirewall.cpp
    src/midi/MidiAuditLogger.cpp
    src/midi/KorgIdentityVerifier.hpp
    src/midi/KorgIdentityVerifier.cpp
)
target_include_directories(KorgIdentityVerifierTests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src")
target_link_libraries(KorgIdentityVerifierTests PRIVATE Qt6::Core Qt6::Test)
add_test(NAME KorgIdentityVerifierTests COMMAND KorgIdentityVerifierTests)

add_executable(MidiAuditLoggerTests
    tests/MidiAuditLoggerTests.cpp
    src/midi/MidiSecurityTypes.hpp
    src/midi/MidiFirewall.hpp
    src/midi/MidiFirewall.cpp
    src/midi/MidiAuditLogger.hpp
    src/midi/MidiAuditLogger.cpp
    src/midi/MidiOutputManager.hpp
    src/midi/MidiOutputManager.cpp
    src/midi/KorgIdentityVerifier.hpp
    src/midi/KorgIdentityVerifier.cpp
    third_party/rtmidi/RtMidi.h
    third_party/rtmidi/RtMidi.cpp
)
target_include_directories(MidiAuditLoggerTests PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/src"
    "${CMAKE_CURRENT_SOURCE_DIR}/third_party/rtmidi"
)
target_link_libraries(MidiAuditLoggerTests PRIVATE Qt6::Core Qt6::Test)
if(WIN32)
    target_link_libraries(MidiAuditLoggerTests PRIVATE winmm)
endif()
add_test(NAME MidiAuditLoggerTests COMMAND MidiAuditLoggerTests)

add_executable(SetStyleImporterTests
    tests/SetStyleImporterTests.cpp
    src/core/SetStyleImporter.hpp
    src/core/SetStyleImporter.cpp
    src/core/KorgStyleModel.hpp
    src/core/KorgStyleModel.cpp
    src/core/KorgMidiStylePlayer.hpp
    src/core/KorgMidiStylePlayer.cpp
)
target_include_directories(SetStyleImporterTests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src")
target_link_libraries(SetStyleImporterTests PRIVATE Qt6::Core)
add_test(NAME SetStyleImporterTests COMMAND SetStyleImporterTests)

add_executable(KorgUsbTransferTests
    tests/KorgUsbTransferTests.cpp
    src/core/KorgUsbTransfer.hpp
    src/core/KorgUsbTransfer.cpp
    src/core/SetStyleImporter.hpp
    src/core/SetStyleImporter.cpp
    src/core/KorgStyleModel.hpp
    src/core/KorgStyleModel.cpp
)
target_include_directories(KorgUsbTransferTests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src")
target_link_libraries(KorgUsbTransferTests PRIVATE Qt6::Core)
add_test(NAME KorgUsbTransferTests COMMAND KorgUsbTransferTests)
add_executable(KorgStyleBankBuilderTests
    tests/KorgStyleBankBuilderTests.cpp
    src/core/KorgStyleBankBuilder.hpp
    src/core/KorgStyleBankBuilder.cpp
    src/core/KorgStyleModel.hpp
    src/core/KorgStyleModel.cpp
)
target_include_directories(KorgStyleBankBuilderTests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src")
target_link_libraries(KorgStyleBankBuilderTests PRIVATE Qt6::Core)
add_test(NAME KorgStyleBankBuilderTests COMMAND KorgStyleBankBuilderTests)

add_executable(KorgStyleModelTests
    tests/KorgStyleModelTests.cpp
    src/core/KorgStyleModel.hpp
    src/core/KorgStyleModel.cpp
    src/core/KorgMidiStylePlayer.hpp
    src/core/KorgMidiStylePlayer.cpp
)
target_include_directories(KorgStyleModelTests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src")
target_link_libraries(KorgStyleModelTests PRIVATE Qt6::Core)
add_test(NAME KorgStyleModelTests COMMAND KorgStyleModelTests)

add_executable(KorgMidiStylePlayerTests
    tests/KorgMidiStylePlayerTests.cpp
    src/core/KorgStyleModel.hpp
    src/core/KorgStyleModel.cpp
    src/core/KorgMidiStylePlayer.hpp
    src/core/KorgMidiStylePlayer.cpp
    src/midi/MidiSecurityTypes.hpp
    src/midi/MidiFirewall.hpp
    src/midi/MidiFirewall.cpp
)
target_include_directories(KorgMidiStylePlayerTests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src")
target_link_libraries(KorgMidiStylePlayerTests PRIVATE Qt6::Core)
add_test(NAME KorgMidiStylePlayerTests COMMAND KorgMidiStylePlayerTests)

add_executable(KorgStartGateTests
    tests/KorgStartGateTests.cpp
    src/core/StyleStartGate.hpp
)
target_include_directories(KorgStartGateTests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src")
add_test(NAME KorgStartGateTests COMMAND KorgStartGateTests)

add_executable(RhythmStripElementTests
    tests/RhythmStripElementTests.cpp
    src/ui/widgets/HwStripButton.hpp
    src/ui/widgets/HwStripButton.cpp
    src/ui/widgets/RhythmStrip.hpp
    src/ui/widgets/RhythmStrip.cpp
)
target_include_directories(RhythmStripElementTests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src")
target_link_libraries(RhythmStripElementTests PRIVATE Qt6::Widgets Qt6::Test)
add_test(NAME RhythmStripElementTests COMMAND RhythmStripElementTests)

add_executable(P2_3IntegrationTests
    tests/P2_3IntegrationTests.cpp
    src/core/KorgStyleModel.hpp
    src/core/KorgStyleModel.cpp
    src/core/KorgMidiStylePlayer.hpp
    src/core/KorgMidiStylePlayer.cpp
    src/ui/widgets/HwStripButton.hpp
    src/ui/widgets/HwStripButton.cpp
    src/ui/widgets/RhythmStrip.hpp
    src/ui/widgets/RhythmStrip.cpp
)
target_include_directories(P2_3IntegrationTests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src")
target_link_libraries(P2_3IntegrationTests PRIVATE Qt6::Widgets Qt6::Test)
add_test(NAME P2_3IntegrationTests COMMAND P2_3IntegrationTests)

# --- Testes: asserts ativos tambem em Release e Qt6Test.dll junto dos exes ---
# O Release compila com -DNDEBUG, o que desliga assert() (teste passaria sem validar).
# -UNDEBUG reativa assert() SO nos alvos de teste (o app Release continua com NDEBUG).
set(PROSOUND_TEST_TARGETS
    P2_3E2ETests KorgUsbUiTests ProSoundTests AudioBackendTests SoundCatalogTests SoundFontTests
    SoundBankManagerTests SoundLibraryControllerTests MultiLibraryTests
    CatalogPersistenceTests MidiLibraryManagerTests MidiFilePlayerTests
    KorgMidiRouterTests AudioViewTests ThemeLoaderTests MidiFirewallTests KorgIdentityVerifierTests
    MidiAuditLoggerTests SetStyleImporterTests KorgStyleModelTests
    KorgMidiStylePlayerTests KorgStartGateTests RhythmStripElementTests KorgUsbTransferTests
    KorgStyleBankBuilderTests
    P2_3IntegrationTests
)
foreach(_t IN LISTS PROSOUND_TEST_TARGETS)
    if(TARGET ${_t})
        target_compile_options(${_t} PRIVATE
            "$<$<CXX_COMPILER_ID:MSVC>:/UNDEBUG>"
            "$<$<NOT:$<CXX_COMPILER_ID:MSVC>>:-UNDEBUG>")
    endif()
endforeach()

# Testes que usam QTest (Qt6::Test) precisam de Qt6Test.dll ao lado do .exe para
# rodar por duplo clique no Explorer (os demais DLLs do Qt ja sao copiados).
set(PROSOUND_QT_TEST_TARGETS
    P2_3E2ETests KorgUsbUiTests AudioViewTests ThemeLoaderTests KorgIdentityVerifierTests
    MidiAuditLoggerTests RhythmStripElementTests P2_3IntegrationTests
)
foreach(_t IN LISTS PROSOUND_QT_TEST_TARGETS)
    if(TARGET ${_t} AND TARGET Qt6::Test)
        add_custom_command(TARGET ${_t} POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E copy_if_different
                "$<TARGET_FILE:Qt6::Test>"
                "$<TARGET_FILE_DIR:${_t}>")
    endif()
endforeach()
