# Rendered Gallery: a small saturator with seven faces, which shows what the shell's optional modules look like and how a plug-in uses
# them (docs/RENDERED_UI.md, MIDI_EDITOR.md, EDIT_HISTORY.md, PEDAL_UI.md, MIDI_LEARN.md, CURVE_EDITOR.md).
cmake_minimum_required(VERSION 3.24)
set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "Minimum macOS version")
project(RenderedGallery VERSION 0.1.0 LANGUAGES C CXX)

# Its own identity, not the ST family's (LICENSE, section 7e)
set(ST_COMPANY_NAME      "Alex"       CACHE STRING "")
set(ST_MANUFACTURER_CODE "Alex"       CACHE STRING "")
set(ST_BUNDLE_PREFIX     "local.alex" CACHE STRING "")
if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
    add_link_options(-flto=auto)    # GCC does link-time optimisation on one core unless told otherwise
endif()

set(ST_SHELL_DIR "${CMAKE_CURRENT_LIST_DIR}/../.." CACHE PATH "Path to st-shell")
add_subdirectory("${ST_SHELL_DIR}" "${CMAKE_BINARY_DIR}/_deps/st-shell-build")

st_add_plugin(RenderedGallery
    PRODUCT_NAME  "Rendered Gallery"
    PLUGIN_CODE   Rgal
    VERSION       ${PROJECT_VERSION}
    NEEDS_MIDI_INPUT                        # controllers
    SOURCES       Source/Processor.cpp Source/Editor.cpp)

target_include_directories(RenderedGallery PUBLIC "${CMAKE_CURRENT_LIST_DIR}/Source")
target_compile_definitions(RenderedGallery PUBLIC ST_UPDATE_CHECK=0)
target_link_libraries(RenderedGallery PRIVATE st::midi_editor st::pedal_ui st::midi_learn st::curve_editor)
st_add_rendered_kit(RenderedGallery)        # all of it; a real plug-in names its ITEMS

option(RENDEREDGALLERY_BUILD_TESTS "Build the plug-in's tests" OFF)
if(RENDEREDGALLERY_BUILD_TESTS)
    add_executable(RenderedGalleryTests Tests/GalleryTests.cpp)
    set_target_properties(RenderedGalleryTests PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/RenderedGalleryTests_artefacts/$<CONFIG>")
    target_include_directories(RenderedGalleryTests PRIVATE $<TARGET_PROPERTY:RenderedGallery,INCLUDE_DIRECTORIES>)
    target_compile_definitions(RenderedGalleryTests PRIVATE $<TARGET_PROPERTY:RenderedGallery,COMPILE_DEFINITIONS>)
    target_link_libraries(RenderedGalleryTests PRIVATE RenderedGallery)
    st_add_rendered_kit(RenderedGalleryTests)
endif()
