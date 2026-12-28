# Tests of the modules that don't need st_shell (edit_history, midi_editor, rendered_ui, pedal_ui). With ST_SHELL_BUILD_TESTS=ON, only when
# the shell itself is the project. They use Catch2, from ../.st-deps/Catch2-3.5.2 if that is there, else fetched.

if(NOT TARGET Catch2::Catch2)
    include(FetchContent)
    if(EXISTS "${ST_SHELL_ROOT}/../.st-deps/Catch2-3.5.2/CMakeLists.txt")
        FetchContent_Declare(Catch2 SOURCE_DIR "${ST_SHELL_ROOT}/../.st-deps/Catch2-3.5.2")
    else()
        FetchContent_Declare(Catch2 GIT_REPOSITORY https://github.com/catchorg/Catch2.git GIT_TAG v3.5.2 GIT_SHALLOW TRUE)
    endif()
    FetchContent_MakeAvailable(Catch2)
endif()

# Undo and everything about notes that needs no window: plain C++, without JUCE
file(GLOB model CONFIGURE_DEPENDS "${ST_SHELL_ROOT}/modules/midi_editor/model/*.cpp")
juce_add_console_app(StModelTests PRODUCT_NAME "StModelTests")
target_sources(StModelTests PRIVATE bindings_test.cpp chain_order_test.cpp curve_model_test.cpp history_test.cpp midi_model_test.cpp midi_session_test.cpp ${model})
target_include_directories(StModelTests PRIVATE "${ST_SHELL_ROOT}/modules")
target_link_libraries(StModelTests PRIVATE Catch2::Catch2WithMain)

juce_add_console_app(StEditorTests PRODUCT_NAME "StEditorTests")
target_sources(StEditorTests PRIVATE midi_editor_test.cpp)
target_link_libraries(StEditorTests PRIVATE st::midi_editor juce::juce_data_structures Catch2::Catch2)

juce_add_console_app(StKitTests PRODUCT_NAME "StKitTests")
target_sources(StKitTests PRIVATE kit_test.cpp)
target_link_libraries(StKitTests PRIVATE Catch2::Catch2)
st_add_rendered_kit(StKitTests)

juce_add_console_app(StPedalTests PRODUCT_NAME "StPedalTests")
target_sources(StPedalTests PRIVATE pedal_test.cpp midi_learn_test.cpp curve_editor_test.cpp)
target_compile_definitions(StPedalTests PRIVATE JUCE_MODAL_LOOPS_PERMITTED=1)    # lets timers and clicks run
target_link_libraries(StPedalTests PRIVATE st::pedal_ui st::midi_learn st::curve_editor Catch2::Catch2)

target_link_libraries(StPedalTests PUBLIC juce::juce_recommended_warning_flags)
target_link_libraries(StEditorTests PUBLIC juce::juce_recommended_warning_flags)
target_link_libraries(StKitTests PUBLIC juce::juce_recommended_warning_flags)
foreach(t StModelTests StEditorTests StKitTests StPedalTests)
    target_compile_features(${t} PRIVATE cxx_std_20)
    target_compile_definitions(${t} PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
    target_link_libraries(${t} PUBLIC juce::juce_recommended_config_flags)
    if(MSVC)
        target_compile_options(${t} PRIVATE /utf-8)
    endif()
endforeach()
