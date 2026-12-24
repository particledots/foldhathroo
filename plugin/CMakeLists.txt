# The foldathroo plugin wrapper: what Logic sees (AU, and VST3), the controls and the panel.
# The sound itself lives in ../engine.
#
# The identifiers below were chosen once, for the first build (0.1.0), and must never change
# (Logic finds saved projects' plugins by them). Plugin code Fldh is used by no other particledots plugin
# (checked on 2026-12-24 against the 66 codes in the CMakeLists.txt files of all public particledots repos).

juce_add_plugin(Foldathroo
    COMPANY_NAME                "particledots"
    BUNDLE_ID                   com.particledots.foldathroo
    PLUGIN_MANUFACTURER_CODE    Pdot
    PLUGIN_CODE                 Fldh
    FORMATS                     AU VST3
    PRODUCT_NAME                "Foldathroo"
    PLUGIN_NAME                 "foldathroo"
    DESCRIPTION                 "Stereo wavefolder (inspired by the Instruo athru; not affiliated)"
    IS_SYNTH                    FALSE
    NEEDS_MIDI_INPUT            TRUE
    NEEDS_MIDI_OUTPUT           FALSE
    IS_MIDI_EFFECT              FALSE
    COPY_PLUGIN_AFTER_BUILD     FALSE
    VST3_CATEGORIES             Fx Distortion
    # A MIDI-controlled effect: Logic lists it in Audio FX slots (Audio Units > particledots) and in the instrument slot
    # (AU MIDI-controlled Effects > particledots), as with Resona 0-47.
    AU_MAIN_TYPE                kAudioUnitType_MusicEffect
)

target_sources(Foldathroo PRIVATE
    Source/Parameters.h
    Source/Parameters.cpp
    Source/PluginProcessor.h
    Source/PluginProcessor.cpp
    Source/PluginEditor.h
    Source/PluginEditor.cpp
    Source/Controls.h
    Source/Controls.cpp
    Source/Style.h
)

target_compile_definitions(Foldathroo PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
)

target_link_libraries(Foldathroo
    PRIVATE
        foldathroo_engine
        FoldathrooFonts
        juce::juce_audio_processors
        juce::juce_gui_basics
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_warning_flags
)
