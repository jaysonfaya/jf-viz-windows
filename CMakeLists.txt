# JF VIZ Desktop (JJ DA PLUG): VST3, VST2 (personal use, for MPC 2), AU, Standalone. JUCE 8.0.10.
#   cmake -B build -DCMAKE_BUILD_TYPE=Release            (JUCE is fetched, or -DJUCE_DIR=<checkout>)
#   cmake --build build --config Release
# Options: JV_VST2=ON builds the VST2 plug-in from the freely written ABI in vst2abi/. JV_TESTS=ON builds the tests.
cmake_minimum_required(VERSION 3.22)
project(JFVizDesktop VERSION 1.4.0 LANGUAGES C CXX)
set(CMAKE_C_STANDARD 11)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
cmake_policy(SET CMP0091 NEW)
if(APPLE)
  set(CMAKE_OSX_DEPLOYMENT_TARGET "10.13" CACHE STRING "")
endif()

# Windows (MSVC): the C++ runtime goes into the plug-in (/MT). A host that ships an older MSVCP140.dll (MPC 2 does) crashes on the
# first std::mutex lock of code built with Visual Studio 17.10 or newer.
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
if(MSVC)
  add_compile_options($<$<CONFIG:Release>:/Zi>)
  add_link_options($<$<CONFIG:Release>:/DEBUG> $<$<CONFIG:Release>:/OPT:REF> $<$<CONFIG:Release>:/OPT:ICF>)
endif()
# Windows (MinGW / llvm-mingw cross build): everything static, so the DLL needs nothing but Windows itself
if(MINGW)
  add_link_options(-static -static-libgcc -static-libstdc++)
endif()

option(JV_VST2 "Build the VST2 plug-in (for MPC 2 Desktop on Windows)" ON)
option(JV_TESTS "Build the tests" OFF)
option(JV_PLUGIN "Build the plug-in" ON)
option(JV_SANITIZE "Sanitizers for the engine test" OFF)
set(JUCE_DIR "" CACHE PATH "A JUCE 8 checkout (empty: fetch JUCE 8.0.10)")

if(JUCE_DIR)
  add_subdirectory(${JUCE_DIR} juce EXCLUDE_FROM_ALL)
else()
  include(FetchContent)
  FetchContent_Declare(juce GIT_REPOSITORY https://github.com/juce-framework/JUCE.git GIT_TAG 8.0.10 GIT_SHALLOW TRUE)
  FetchContent_MakeAvailable(juce)
endif()

# the MPC engine (C): desktop mode (compat.h threads, no MPC core pinning), up to 8 render threads
set_source_files_properties(Source/mpc/render.c Source/mpc/presets.c Source/mpc/analysis.c Source/mpc/vstate.c
  PROPERTIES COMPILE_DEFINITIONS "JV_DESKTOP=1;MAXTH=8")
set(JV_CORE_SOURCES
  Source/Log.cpp
  Source/VizTypes.cpp
  Source/mpc/render.c
  Source/mpc/presets.c
  Source/mpc/analysis.c
  Source/mpc/vstate.c
  Source/VizEngine.cpp
  Source/Analyzer.cpp
  Source/Clip.cpp
  Source/PadBus.cpp
  Source/Recorder.cpp
  Source/VizCore.cpp)

set(JV_LINUX_DEFS "")
if(UNIX AND NOT APPLE)
  include(CheckIncludeFile)
  check_include_file("X11/extensions/Xrandr.h" HAVE_XRANDR)
  check_include_file("X11/extensions/Xinerama.h" HAVE_XINERAMA)
  check_include_file("X11/Xcursor/Xcursor.h" HAVE_XCURSOR)
  check_include_file("alsa/asoundlib.h" HAVE_ALSA)
  if(NOT HAVE_XRANDR)
    list(APPEND JV_LINUX_DEFS JUCE_USE_XRANDR=0)
  endif()
  if(NOT HAVE_XINERAMA)
    list(APPEND JV_LINUX_DEFS JUCE_USE_XINERAMA=0)
  endif()
  if(NOT HAVE_XCURSOR)
    list(APPEND JV_LINUX_DEFS JUCE_USE_XCURSOR=0)
  endif()
  if(NOT HAVE_ALSA)
    list(APPEND JV_LINUX_DEFS JUCE_ALSA=0)
  endif()
endif()

juce_add_binary_data(JFVizData SOURCES
  Resources/BebasNeue.ttf
  Resources/jf_gold.png)

set(JV_COMMON_DEFS
  JUCE_WEB_BROWSER=0
  JUCE_USE_CURL=0
  JUCE_DISPLAY_SPLASH_SCREEN=0
  JUCE_VST3_CAN_REPLACE_VST2=0
  JUCE_MODAL_LOOPS_PERMITTED=1
  JUCE_USE_MP3AUDIOFORMAT=1
  ${JV_LINUX_DEFS})

if(JV_PLUGIN)
  set(JV_FORMATS VST3 Standalone)
  if(APPLE)
    list(APPEND JV_FORMATS AU)
  endif()
  if(JV_VST2 AND (WIN32 OR APPLE OR JV_TESTS))
    juce_set_vst2_sdk_path(${CMAKE_CURRENT_SOURCE_DIR}/vst2abi)
    list(APPEND JV_FORMATS VST)
  endif()

  juce_add_plugin(JFViz
    PRODUCT_NAME "JF VIZ"
    COMPANY_NAME "JJ DA PLUG"
    COMPANY_WEBSITE ""
    BUNDLE_ID "com.jjdaplug.jfviz"
    PLUGIN_MANUFACTURER_CODE JJdp
    PLUGIN_CODE JFvz
    FORMATS ${JV_FORMATS}
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS TRUE
    COPY_PLUGIN_AFTER_BUILD FALSE
    VST3_CATEGORIES Fx Analyzer
    VST2_CATEGORY kPlugCategEffect
    AU_MAIN_TYPE kAudioUnitType_Effect
    MICROPHONE_PERMISSION_ENABLED FALSE
    HARDENED_RUNTIME_ENABLED FALSE
    VERSION ${PROJECT_VERSION})

  target_sources(JFViz PRIVATE
    ${JV_CORE_SOURCES}
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp
    Source/Ui.cpp
    Source/Tabs.cpp)
  target_compile_definitions(JFViz PUBLIC ${JV_COMMON_DEFS})
  target_link_libraries(JFViz
    PRIVATE
      JFVizData
      juce::juce_audio_utils
      juce::juce_audio_formats
    PUBLIC
      juce::juce_recommended_config_flags
      juce::juce_recommended_lto_flags
      juce::juce_recommended_warning_flags)

  # JF VIZ PADS: an instrument that passes the track's notes to JF VIZ (MPC 2 sends MIDI only to instruments)
  juce_add_plugin(JFVizPads
    PRODUCT_NAME "JF VIZ PADS"
    COMPANY_NAME "JJ DA PLUG"
    BUNDLE_ID "com.jjdaplug.jfvizpads"
    PLUGIN_MANUFACTURER_CODE JJdp
    PLUGIN_CODE JFvp
    FORMATS ${JV_FORMATS}
    IS_SYNTH TRUE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD FALSE
    VST3_CATEGORIES Instrument
    VST2_CATEGORY kPlugCategSynth
    AU_MAIN_TYPE kAudioUnitType_MusicDevice
    MICROPHONE_PERMISSION_ENABLED FALSE
    VERSION ${PROJECT_VERSION})
  target_sources(JFVizPads PRIVATE Source/PadsPlugin.cpp Source/PadBus.cpp)
  target_compile_definitions(JFVizPads PUBLIC ${JV_COMMON_DEFS})
  target_link_libraries(JFVizPads
    PRIVATE JFVizData juce::juce_audio_utils
    PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_lto_flags juce::juce_recommended_warning_flags)
  if(UNIX AND NOT APPLE)
    target_link_libraries(JFVizPads PRIVATE rt)
    target_link_libraries(JFViz PRIVATE rt)
  endif()
endif()

if(JV_TESTS)
  # the engine, presets, analyser, clips, recorder and export without a host
  juce_add_console_app(jv_engine_test PRODUCT_NAME "jv_engine_test")
  target_sources(jv_engine_test PRIVATE test/engine_test.cpp ${JV_CORE_SOURCES})
  target_compile_definitions(jv_engine_test PRIVATE ${JV_COMMON_DEFS} JucePlugin_VersionString="1.2.0")
  target_include_directories(jv_engine_test PRIVATE Source)
  target_link_libraries(jv_engine_test PRIVATE JFVizData juce::juce_audio_formats juce::juce_audio_basics juce::juce_graphics juce::juce_core
    PUBLIC juce::juce_recommended_config_flags)
  if(JV_SANITIZE)
    target_compile_options(jv_engine_test PRIVATE -fsanitize=address,undefined -fno-omit-frame-pointer)
    target_link_options(jv_engine_test PRIVATE -fsanitize=address,undefined)
  endif()

  juce_add_console_app(jv_host_test PRODUCT_NAME "jv_host_test")
  target_sources(jv_host_test PRIVATE test/host_test.cpp)
  target_compile_definitions(jv_host_test PRIVATE ${JV_COMMON_DEFS} JUCE_PLUGINHOST_VST3=1 JUCE_PLUGINHOST_VST=0)
  target_link_libraries(jv_host_test PRIVATE juce::juce_audio_processors juce::juce_audio_formats PUBLIC juce::juce_recommended_config_flags)

  add_executable(jv_vst2_test test/vst2_test.c)
  target_link_libraries(jv_vst2_test PRIVATE ${CMAKE_DL_LIBS})
  if(UNIX)
    target_link_libraries(jv_vst2_test PRIVATE m)
  endif()
endif()

if(JV_TESTS AND JV_PLUGIN)
  juce_add_console_app(jv_ui_shot PRODUCT_NAME "jv_ui_shot")
  target_sources(jv_ui_shot PRIVATE test/ui_shot.cpp ${JV_CORE_SOURCES} Source/PluginProcessor.cpp Source/PluginEditor.cpp Source/Ui.cpp Source/Tabs.cpp)
  target_compile_definitions(jv_ui_shot PRIVATE ${JV_COMMON_DEFS} JucePlugin_VersionString="1.2.0" JucePlugin_Name="JF VIZ")
  target_include_directories(jv_ui_shot PRIVATE Source)
  target_link_libraries(jv_ui_shot PRIVATE JFVizData juce::juce_audio_utils juce::juce_audio_formats PUBLIC juce::juce_recommended_config_flags)
endif()
