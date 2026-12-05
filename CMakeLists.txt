
cmake_minimum_required(VERSION 3.22)
project(VocalBuddy VERSION 1.0.0)

# JUCE is downloaded into a folder named "JUCE" next to this file
add_subdirectory(JUCE)

juce_add_plugin(VocalBuddy
    COMPANY_NAME "YourName"
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    PLUGIN_MANUFACTURER_CODE Ynam
    PLUGIN_CODE Vbdy
    FORMATS VST3
    PRODUCT_NAME "VocalBuddy"
    COPY_PLUGIN_AFTER_BUILD FALSE)

target_sources(VocalBuddy PRIVATE
    Source/PluginProcessor.cpp
    Source/PluginProcessor.h
    Source/PluginEditor.cpp
    Source/PluginEditor.h
    Source/AutoPitch.h
    Source/AutoPitch.cpp)

target_compile_definitions(VocalBuddy PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0)

target_link_libraries(VocalBuddy
    PRIVATE
        juce::juce_audio_utils
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)
