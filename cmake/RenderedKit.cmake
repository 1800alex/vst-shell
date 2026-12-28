# st_add_rendered_kit(<target> [ITEMS knob_brass vu_meter ...])
#
# Ships rendered controls (resources/rendered, see docs/RENDERED_UI.md) with a program: the pictures of these items, or of all
# of them (34 MB) without ITEMS, go where rui::Kit::findFolder() looks for them. <target> is a plug-in made with
# st_add_plugin() / juce_add_plugin() (each format gets them, inside its bundle) or any executable (a folder next to it).
# Also links the module. Call it after the target exists.
function(st_add_rendered_kit target)
    cmake_parse_arguments(KIT "" "" "ITEMS" ${ARGN})
    set(from "${ST_SHELL_ROOT}/resources/rendered")
    file(GLOB known RELATIVE "${from}" CONFIGURE_DEPENDS "${from}/*.json")
    list(TRANSFORM known REPLACE "\\.json$" "")
    if(NOT KIT_ITEMS)
        set(KIT_ITEMS ${known})
    endif()
    set(files "")
    foreach(item IN LISTS KIT_ITEMS)
        if(NOT item IN_LIST known)
            message(FATAL_ERROR "st_add_rendered_kit(${target}): there is no item \"${item}\". There are: ${known}")
        endif()
        file(GLOB parts CONFIGURE_DEPENDS "${from}/${item}.json" "${from}/${item}.png" "${from}/${item}.*.png")
        list(APPEND files ${parts})
    endforeach()

    get_target_property(programs ${target} JUCE_ACTIVE_PLUGIN_TARGETS)
    if(NOT programs)
        set(programs ${target})
    endif()
    foreach(program IN LISTS programs)
        get_target_property(kind ${program} JUCE_TARGET_KIND_STRING)
        get_target_property(bundle ${program} JUCE_PLUGIN_ARTEFACT_FILE)
        if(bundle AND NOT kind STREQUAL "App")
            set(to "${bundle}/Contents/Resources/kit")
        elseif(APPLE AND kind STREQUAL "App")
            set(to "$<TARGET_BUNDLE_DIR:${program}>/Contents/Resources/kit")
        else()
            set(to "$<TARGET_FILE_DIR:${program}>/kit")
        endif()
        # before the program is linked: signing and copying the bundle come right after that
        add_custom_target(${program}_kit
            COMMAND ${CMAKE_COMMAND} "-DTO=${to}" "-DFILES=${files}" -P "${ST_SHELL_ROOT}/cmake/CopyRenderedKit.cmake"
            DEPENDS ${files}
            COMMENT "Rendered controls for ${program}"
            VERBATIM)
        add_dependencies(${program} ${program}_kit)
    endforeach()
    target_link_libraries(${target} PRIVATE st::rendered_ui)
endfunction()
