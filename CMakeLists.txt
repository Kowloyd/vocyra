cmake_minimum_required(VERSION 3.22)

# macOS settings MUST be set before project(): the deployment target and the
# architectures are read when the compiler is configured. (`APPLE` is not yet
# defined here, which is why these are set unconditionally; other platforms ignore them.)
# Override for quick native-only dev builds, e.g. -DCMAKE_OSX_ARCHITECTURES=arm64
set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "macOS architectures (Universal Binary by default)")
set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "Minimum macOS version")

project(VOCYRA VERSION 1.0.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)

option(VOCYRA_ENABLE_LTO "Link-time optimisation for release builds" ON)
option(VOCYRA_COPY_PLUGINS "Copy built plug-ins to the user plug-in folders (~/Library/Audio/Plug-Ins on macOS)" OFF)

# ---------------------------------------------------------------------------
# JUCE: use a local checkout (-DJUCE_PATH=/path/to/JUCE) or fetch it.
# ---------------------------------------------------------------------------
set(JUCE_PATH "" CACHE PATH "Path to a local JUCE 8 checkout (optional)")
option(VOCYRA_BUILD_AAX "Build AAX (requires the AAX SDK + Avid signing)" OFF)
set(VOCYRA_AAX_SDK_PATH "" CACHE PATH "Path to the AAX SDK")

if(JUCE_PATH)
    add_subdirectory(${JUCE_PATH} ${CMAKE_BINARY_DIR}/JUCE)
else()
    include(FetchContent)
    FetchContent_Declare(JUCE
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG        8.0.4
        GIT_SHALLOW    TRUE)
    FetchContent_MakeAvailable(JUCE)
endif()

set(VOCYRA_FORMATS VST3 Standalone)
if(APPLE)
    list(APPEND VOCYRA_FORMATS AU)
endif()
if(UNIX AND NOT APPLE)
    list(APPEND VOCYRA_FORMATS LV2)
endif()
if(VOCYRA_BUILD_AAX AND VOCYRA_AAX_SDK_PATH)
    juce_set_aax_sdk_path(${VOCYRA_AAX_SDK_PATH})
    list(APPEND VOCYRA_FORMATS AAX)
endif()

# One binary covers Instrument / Effect / Hybrid modes:
#  - it is a synth (MIDI in) WITH an audio input bus + optional sidechain,
#  - on AU it registers as a Music Effect ('aumf') so hosts give it audio AND MIDI.
juce_add_plugin(Vocyra
    PRODUCT_NAME                "VOCYRA"
    COMPANY_NAME                "VOCYRA Audio"
    BUNDLE_ID                   "com.vocyra.vocyra"
    PLUGIN_MANUFACTURER_CODE    Vcyr
    PLUGIN_CODE                 Vcy1
    FORMATS                     ${VOCYRA_FORMATS}
    IS_SYNTH                    TRUE
    NEEDS_MIDI_INPUT            TRUE
    NEEDS_MIDI_OUTPUT           TRUE
    IS_MIDI_EFFECT              FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS TRUE
    COPY_PLUGIN_AFTER_BUILD     ${VOCYRA_COPY_PLUGINS}
    AU_MAIN_TYPE                kAudioUnitType_MusicEffect
    VST3_CATEGORIES             Instrument Fx Synth "Pitch Shift"
    AAX_CATEGORY                AAX_ePlugInCategory_PitchShift
    LV2URI                      "https://vocyra.com/plugins/vocyra"
    MICROPHONE_PERMISSION_ENABLED TRUE
    MICROPHONE_PERMISSION_TEXT  "VOCYRA processes live vocal input in the standalone app."
    # Hardened Runtime is required for notarization; audio-input lets the standalone use the microphone.
    HARDENED_RUNTIME_ENABLED    TRUE
    HARDENED_RUNTIME_OPTIONS    com.apple.security.device.audio-input
    PLUGIN_NAME                 "VOCYRA"
    DESCRIPTION                 "Advanced vocal processor and polyphonic vocal synthesizer"
    VERSION                     ${PROJECT_VERSION})

# Optional logo: drop Resources/logo.svg (preferred, sharp at every scale) or logo.png
set(VOCYRA_LOGO_FILES "")
if(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/Resources/logo.svg)
    list(APPEND VOCYRA_LOGO_FILES Resources/logo.svg)
endif()
if(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/Resources/logo.png)
    list(APPEND VOCYRA_LOGO_FILES Resources/logo.png)
endif()
if(VOCYRA_LOGO_FILES)
    juce_add_binary_data(VocyraBinaryData SOURCES ${VOCYRA_LOGO_FILES})
    target_link_libraries(Vocyra PRIVATE VocyraBinaryData)
    target_compile_definitions(Vocyra PRIVATE VOCYRA_HAS_LOGO=1)
else()
    target_compile_definitions(Vocyra PRIVATE VOCYRA_HAS_LOGO=0)
endif()

file(GLOB_RECURSE VOCYRA_SOURCES CONFIGURE_DEPENDS
    ${CMAKE_CURRENT_SOURCE_DIR}/Source/*.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Source/*.h)
target_sources(Vocyra PRIVATE ${VOCYRA_SOURCES})
target_include_directories(Vocyra PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/Source)

target_compile_definitions(Vocyra PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0
    JUCE_USE_FLAC=1
    JUCE_USE_OGGVORBIS=1
    JUCE_USE_MP3AUDIOFORMAT=0
    JUCE_STRICT_REFCOUNTEDPOINTER=1)

# Linux build environments without the X11 extension -dev packages (libxrandr-dev, libxinerama-dev,
# libxcursor-dev, libxcomposite-dev) can use declaration-only shims: JUCE dlopen()s these libraries at runtime.
option(VOCYRA_LINUX_X11_COMPAT "Use bundled X11 extension declaration shims (CI / sandbox builds)" OFF)
option(VOCYRA_LINUX_NO_ALSA "Build without ALSA device support (standalone uses JACK/none)" OFF)
if(UNIX AND NOT APPLE)
    if(VOCYRA_LINUX_X11_COMPAT)
        target_include_directories(Vocyra BEFORE PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/build-support/linux-x11-compat)
    endif()
    if(VOCYRA_LINUX_NO_ALSA)
        target_compile_definitions(Vocyra PUBLIC JUCE_ALSA=0)
    endif()
endif()

target_link_libraries(Vocyra
    PRIVATE
        juce::juce_audio_utils
        juce::juce_audio_formats
        juce::juce_dsp
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_warning_flags)
if(VOCYRA_ENABLE_LTO)
    target_link_libraries(Vocyra PUBLIC juce::juce_recommended_lto_flags)
endif()

# ---------------------------------------------------------------------------
# Unit tests (console app using the plug-in's DSP / sequencing / editor sources)
#   cmake -B build -DVOCYRA_BUILD_TESTS=ON && cmake --build build --target VocyraTests
#   ./build/VocyraTests_artefacts/Release/VocyraTests
option(VOCYRA_BUILD_TESTS "Build the VocyraTests unit-test runner" OFF)
if(VOCYRA_BUILD_TESTS)
    juce_add_console_app(VocyraTests PRODUCT_NAME "VocyraTests")
    set(VOCYRA_TEST_SOURCES ${VOCYRA_SOURCES})
    list(FILTER VOCYRA_TEST_SOURCES EXCLUDE REGEX "/Source/GUI/|/Source/PluginProcessor\\.")
    target_sources(VocyraTests PRIVATE ${VOCYRA_TEST_SOURCES} ${CMAKE_CURRENT_SOURCE_DIR}/Tests/VocyraTests.cpp)
    target_include_directories(VocyraTests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/Source)
    target_compile_definitions(VocyraTests PRIVATE
        JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_USE_FLAC=1 JUCE_USE_OGGVORBIS=1 JUCE_UNIT_TESTS=1)
    if(UNIX AND NOT APPLE)
        if(VOCYRA_LINUX_X11_COMPAT)
            target_include_directories(VocyraTests BEFORE PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/build-support/linux-x11-compat)
        endif()
        if(VOCYRA_LINUX_NO_ALSA)
            target_compile_definitions(VocyraTests PRIVATE JUCE_ALSA=0)
        endif()
    endif()
    target_link_libraries(VocyraTests PRIVATE
        juce::juce_audio_utils juce::juce_audio_formats juce::juce_dsp
        juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)
endif()

