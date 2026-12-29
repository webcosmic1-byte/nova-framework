# ============================================================
#  NovaViews.cmake — nova_add_views()
#
#  Ek line me templates ko .cpp me compile karke apne target me add karo:
#
#      include(cmake/NovaViews.cmake)          # ya installed Nova me automatic
#      add_executable(app main.cpp)
#      nova_add_views(app views/home.nova views/about.nova)
#
#  Signature:
#      nova_add_views(<target> <view.nova> [<view2.nova> ...]
#                     [NAMESPACE <ns>] [FUNCTION <name>]
#                     [OUTPUT_DIR <dir>] [TOOL <nova-tpl executable>])
#
#  Har view ke liye:
#      <OUTPUT_DIR>/<name>_tpl.cpp   banta hai (nova-tpl se)
#      wo .cpp target ke sources me add hota hai
#      <OUTPUT_DIR> target ke include dirs me add hota hai
#
#  Defaults:
#      OUTPUT_DIR  ${CMAKE_CURRENT_BINARY_DIR}/nova_views
#      FUNCTION    render
#      NAMESPACE   file ke naam se (jaise nova-tpl karta hai: home.nova -> home)
#      TOOL        nova-tpl target (agar repo ke andar hai) warna installed nova-tpl
# ============================================================

# file ke naam se namespace — nova::CppTemplate::namespaceFromPath() jaisa hi
function(_nova_view_namespace stem out_var)
    string(TOLOWER "${stem}" ns)
    string(REGEX REPLACE "[^a-z0-9]+" "_" ns "${ns}")
    string(REGEX REPLACE "^_+" "" ns "${ns}")
    string(REGEX REPLACE "_+$" "" ns "${ns}")
    if (ns MATCHES "^[0-9]")
        set(ns "tpl_${ns}")
    endif ()
    if (ns STREQUAL "")
        set(ns "nova_tpl")
    endif ()
    set(${out_var} "${ns}" PARENT_SCOPE)
endfunction()

function(nova_add_views target)
    if (NOT TARGET ${target})
        message(FATAL_ERROR "nova_add_views: target '${target}' exist nahi karta (add_executable/add_library pehle karo)")
    endif ()

    cmake_parse_arguments(NV "" "NAMESPACE;FUNCTION;OUTPUT_DIR;TOOL" "" ${ARGN})

    set(views ${NV_UNPARSED_ARGUMENTS})
    if (NOT views)
        message(FATAL_ERROR "nova_add_views: kam se kam ek .nova file do")
    endif ()

    if (NOT NV_OUTPUT_DIR)
        set(NV_OUTPUT_DIR "${CMAKE_CURRENT_BINARY_DIR}/nova_views")
    endif ()
    if (NOT NV_FUNCTION)
        set(NV_FUNCTION "render")
    endif ()

    # tool: user ka diya hua > in-tree nova-tpl target > installed binary
    set(tool_command "")
    set(tool_depends "")
    if (NV_TOOL)
        set(tool_command "${NV_TOOL}")
    elseif (TARGET nova-tpl)
        set(tool_command "$<TARGET_FILE:nova-tpl>")
        set(tool_depends nova-tpl)
    else ()
        find_program(NOVA_TPL_EXECUTABLE NAMES nova-tpl)
        if (NOT NOVA_TPL_EXECUTABLE)
            message(FATAL_ERROR "nova_add_views: nova-tpl nahi mila — TOOL <path> do ya nova-tpl build/install karo")
        endif ()
        set(tool_command "${NOVA_TPL_EXECUTABLE}")
    endif ()

    file(MAKE_DIRECTORY "${NV_OUTPUT_DIR}")

    set(generated "")
    foreach (view IN LISTS views)
        get_filename_component(view_abs "${view}" ABSOLUTE BASE_DIR "${CMAKE_CURRENT_SOURCE_DIR}")
        if (NOT EXISTS "${view_abs}")
            message(FATAL_ERROR "nova_add_views: template nahi mila: ${view_abs}")
        endif ()
        get_filename_component(stem "${view}" NAME_WE)

        if (NV_NAMESPACE)
            set(ns "${NV_NAMESPACE}")
        else ()
            _nova_view_namespace("${stem}" ns)
        endif ()

        set(out_file "${NV_OUTPUT_DIR}/${stem}_tpl.cpp")

        add_custom_command(
                OUTPUT "${out_file}"
                COMMAND ${tool_command} "${view_abs}" -o "${out_file}" -n "${ns}" -f "${NV_FUNCTION}"
                DEPENDS "${view_abs}" ${tool_depends}
                COMMENT "nova-tpl: ${stem}.nova -> ${stem}_tpl.cpp"
                VERBATIM
        )
        list(APPEND generated "${out_file}")
    endforeach ()

    target_sources(${target} PRIVATE ${generated})
    target_include_directories(${target} PRIVATE "${NV_OUTPUT_DIR}")
endfunction()
