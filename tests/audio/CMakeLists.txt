# FxmeToolsAudioTests: EmbeddedAudio (its storage formats) and
# WaveformMarkerEditor (its gestures). No test framework to fetch: plain
# checks, exit code 0 when everything passes.
#
# Added from a consumer that has already registered JUCE, the FxmeTools
# module (target FxmeTools) and FxmeCore, on request only. Mango:
#     cmake -B build -DMANGO_BUILD_TESTS=ON
#     cmake --build build --target FxmeToolsAudioTests

juce_add_console_app(FxmeToolsAudioTests
    PRODUCT_NAME "FxmeToolsAudioTests"
)

target_sources(FxmeToolsAudioTests PRIVATE main.cpp)

target_compile_definitions(FxmeToolsAudioTests
    PRIVATE
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
)

target_link_libraries(FxmeToolsAudioTests
    PRIVATE
        FxmeTools
        FxmeCore
        juce::juce_audio_basics
        juce::juce_audio_formats
        juce::juce_audio_processors
        juce::juce_audio_utils
        juce::juce_core
        juce::juce_data_structures
        juce::juce_dsp
        juce::juce_events
        juce::juce_graphics
        juce::juce_gui_basics
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_warning_flags
)

juce_generate_juce_header(FxmeToolsAudioTests)
