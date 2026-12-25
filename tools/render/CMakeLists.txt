# Outil hors plugin : compile le processeur + la fenêtre d'OCTOPUS sous Linux (chaîne simulée) et exporte des captures PNG
cmake_minimum_required(VERSION 3.22)
project(OctopusRender VERSION 1.0.0)
set(CMAKE_CXX_STANDARD 17)
add_subdirectory(${JUCE_DIR} JUCE)
set(W ${CMAKE_CURRENT_SOURCE_DIR}/../..)
file(STRINGS ${W}/CMakeLists.txt OCTO_PRJ REGEX "^project\\(WigaOctopus VERSION")
string(REGEX MATCH "[0-9]+\\.[0-9]+\\.[0-9]+" OCTO_VER "${OCTO_PRJ}")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${W}/CMakeLists.txt)
juce_add_binary_data(OctopusAssets SOURCES
  ${W}/background.png ${W}/fs_off.png ${W}/fs_on.png ${W}/design/logo_octopus_blanc.png
  ${W}/fonts/Poppins-Regular.ttf ${W}/fonts/Poppins-Medium.ttf ${W}/fonts/Poppins-Bold.ttf ${W}/fonts/IBMPlexMono-SemiBold.ttf
  ${W}/reaper/NH_Midi_Vue.lua ${W}/reaper/NH_Pedales_CC.lua ${W}/reaper/NH_Mode_Drum.lua ${W}/reaper/NH_Mode_Piano.lua
  ${W}/reaper/nh_pedales_cc.png ${W}/reaper/nh_pedales_cc_150.png ${W}/reaper/nh_pedales_cc_200.png ${W}/reaper/nh_mode_drum.png ${W}/reaper/nh_mode_drum_150.png ${W}/reaper/nh_mode_drum_200.png ${W}/reaper/nh_mode_piano.png ${W}/reaper/nh_mode_piano_150.png ${W}/reaper/nh_mode_piano_200.png)
juce_add_console_app(OctopusRender PRODUCT_NAME "OctopusRender")
target_sources(OctopusRender PRIVATE main.cpp ${W}/PluginProcessor.cpp ${W}/PluginEditor.cpp ${W}/OctopusEngine.cpp ${W}/WindowMinSize.cpp)
target_include_directories(OctopusRender PRIVATE ${W})
target_compile_definitions(OctopusRender PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_ALSA=0 JUCE_JACK=0
  JUCE_USE_XRANDR=0 JUCE_USE_XINERAMA=0 JUCE_USE_XCURSOR=0 JucePlugin_Name="Octopus" JucePlugin_VersionString="${OCTO_VER}" JucePlugin_Build_VST3=0
  JUCE_STANDALONE_APPLICATION=1 JUCE_MODAL_LOOPS_PERMITTED=1 OCTOPUS_DEMO_ONLY=1)
target_link_libraries(OctopusRender PRIVATE OctopusAssets juce::juce_audio_utils juce::juce_recommended_config_flags)

# captures de la notice : OctopusNotice <dossier> (design/shots), puis python3 tools/manual.py
juce_add_console_app(OctopusNotice PRODUCT_NAME "OctopusNotice")
target_sources(OctopusNotice PRIVATE notice.cpp ${W}/PluginProcessor.cpp ${W}/PluginEditor.cpp ${W}/OctopusEngine.cpp ${W}/WindowMinSize.cpp)
target_include_directories(OctopusNotice PRIVATE ${W})
target_compile_definitions(OctopusNotice PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_ALSA=0 JUCE_JACK=0
  JUCE_USE_XRANDR=0 JUCE_USE_XINERAMA=0 JUCE_USE_XCURSOR=0 JucePlugin_Name="Octopus" JucePlugin_VersionString="${OCTO_VER}" JucePlugin_Build_VST3=0
  JUCE_STANDALONE_APPLICATION=1 JUCE_MODAL_LOOPS_PERMITTED=1 OCTOPUS_DEMO_ONLY=1)
target_link_libraries(OctopusNotice PRIVATE OctopusAssets juce::juce_audio_utils juce::juce_recommended_config_flags)
