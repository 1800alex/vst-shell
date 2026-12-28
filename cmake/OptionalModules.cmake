# The modules that don't need st_shell, as st::<name>, for a project with its own JUCE (8 or 9):
#
#     FetchContent_MakeAvailable(JUCE)
#     include(<vst-shell>/cmake/OptionalModules.cmake)
#     target_link_libraries(MyPlugin PRIVATE st::pedal_ui)
#
# Pictures for rendered_ui: include RenderedKit.cmake as well. The shell's own CMakeLists.txt uses this file, too.
get_filename_component(ST_OPTIONAL_ROOT "${CMAKE_CURRENT_LIST_DIR}/.." ABSOLUTE)
foreach(module curve_editor edit_history midi_editor midi_learn pedal_ui rendered_ui)
    if(NOT TARGET ${module})
        juce_add_module("${ST_OPTIONAL_ROOT}/modules/${module}" ALIAS_NAMESPACE st)
        if(MSVC)
            target_compile_options(${module} INTERFACE /utf-8)      # sources are UTF-8 without a BOM
        endif()
    endif()
endforeach()
