# A plugin from Theia's scaffold for a build with the target's own SDK (IVX_THEIA); Bazel
# has the scaffold's own BUILD files and bazel/plugin.bzl, and this makes the same:
#
#   ivx_plugin(web-radio PACKAGE web_radio NODE WebRadio QML WebRadio.View
#              SOURCES radio/Mpd.cpp ... IMPORTS ivx_plugin USES ivxaudio)
#
# SERVED: another process has its node (`served_by` in plugin.yaml): it has a view and no process.
# IMPORTS: the packages that its .proto imports. USES: those of others whom its process calls;
# Nina does not have them, and refuses a bounds.options that names their fields.
#
#   <datadir>/ivx/plugins/web-radio/     plugin.yaml, avatar.webp, view/<machine>/<version>/lib<Node>View.so, nina/,
#                                        licenses/ (notices.cmake)
#   <libexecdir>/ivx/web-radio/          the process, and its parameters beside it
#   <prefix>/lib/tmpfiles.d/ivx-plugin-web-radio.conf
#                                        the folders that `system.folders` asks for (plugins/common/Kept.h),
#                                        for the user ivx-web-radio, whom the supervisor runs it as
#   <prefix>/lib/theia/tree.d/ivx-web-radio.json
#                                        what the supervisor starts of it (tree.cmake); ENV: what the image says to it
#
# UNITS: a systemd unit of the plugin's own starts its process in place of the supervisor.
#
# The process, nina/messages.binpb and nina/bounds.options are of one build: the process says the
# hash of the two files when it attaches, and Nina refuses another (bazel/plugin.bzl).
include(${CMAKE_CURRENT_LIST_DIR}/tree.cmake)
include(${CMAKE_CURRENT_LIST_DIR}/notices.cmake)

# <package>_pb, the plugin's messages; and what Nina makes her calls from, with the word of it (model/model.h) for its node.
function(ivx_plugin_messages P_PACKAGE)
    cmake_parse_arguments(P "" "" "IMPORTS;USES" ${ARGN})
    set(here ${CMAKE_CURRENT_SOURCE_DIR})
    set(out ${CMAKE_CURRENT_BINARY_DIR})
    set(message system/${P_PACKAGE}/${P_PACKAGE})

    # Its messages, and those of the packages it imports.
    set(roots)
    set(protos ${here}/proto/${message})
    set(libraries)
    foreach(import IN LISTS P_IMPORTS)
        get_target_property(root ${import}_pb IVX_PROTO_ROOT)
        list(APPEND roots ${root})
        list(APPEND protos ${root}/system/${import}/${import})
        list(APPEND libraries ${import}_pb)
    endforeach()
    foreach(other IN LISTS P_USES)
        list(APPEND libraries ${other}_pb)
    endforeach()
    theia_nanopb(${here}/proto ${message} ${out} ${roots})
    add_library(${P_PACKAGE}_pb STATIC ${message}.pb.c)
    target_include_directories(${P_PACKAGE}_pb PUBLIC ${out})
    target_link_libraries(${P_PACKAGE}_pb PUBLIC ${libraries} theia::view_node)
    set_target_properties(${P_PACKAGE}_pb PROPERTIES POSITION_INDEPENDENT_CODE ON)

    # What Nina makes her calls from.
    set(include -I ${here}/proto -I ${here}/config)
    foreach(root IN LISTS roots)
        list(APPEND include -I ${root})
    endforeach()
    list(TRANSFORM protos APPEND .options OUTPUT_VARIABLE options)
    list(TRANSFORM protos APPEND .proto)
    add_custom_command(OUTPUT ${out}/messages.binpb ${out}/bounds.options ${out}/model/model.h
        COMMAND ${THEIA_PROTOC} ${include} --include_imports --descriptor_set_out=${out}/messages.binpb ${message}.proto operations.proto
        COMMAND sh -euc "cat \"$@\" | sed '/^#/d;/^ *$/d' | LC_ALL=C sort > '${out}/bounds.options'" sh ${options}
        # A package that is not in messages.binpb: she would refuse the whole plugin for it. Where she reads nothing, nobody would.
        COMMAND sh -euc "[ -d '${here}/nina' ] || exit 0; sed -n 's/^\\([a-z0-9_.]*\\)[.][A-Z].*/\\1/p' '${out}/bounds.options' | sort -u | while read -r p; do grep -aqF \"$p\" '${out}/messages.binpb' || { echo \"${P_PACKAGE}: no message has $p in it, so it belongs under USES and not under IMPORTS\" >&2; exit 1; }; done"
        COMMAND sh -euc "mkdir -p '${out}/model'; printf '#pragma once\\nnamespace ivx::plugin {\\ninline constexpr const char* Model = \"%s\";\\n}\\n' $(cat '${out}/messages.binpb' '${out}/bounds.options' | sha256sum | cut -c1-16) > '${out}/model/model.h'"
        DEPENDS ${protos} ${options} ${here}/config/operations.proto ${libraries} VERBATIM)
endfunction()

# Its version, which its library's and its QML's places have in them (ivx-docs, IVX-HMI-LIVE).
function(ivx_plugin_version out manifest)
    file(STRINGS ${manifest} line REGEX "^version:" LIMIT_COUNT 1)
    if(NOT line MATCHES "^version: *\"?([A-Za-z0-9][A-Za-z0-9.+_-]*)\"? *(#.*)?$")
        message(FATAL_ERROR "${manifest}: a plugin with a view says its version, in one line: version: 0.1.0")
    endif()
    set(${out} ${CMAKE_MATCH_1} PARENT_SCOPE)
endfunction()

set(IVX_LASTING_IN ${CMAKE_CURRENT_LIST_DIR}/lasting.cmake.in CACHE INTERNAL "")
# A library in the view's folder that is linked never to be unloaded (-z nodelete) outlives its plugin's exchange: the plugin says so in its
# plugin.yaml, `  restart: true` in `view:`, and gets a new start of the System UI. Looked at as it is installed, after all of the folder.
function(ivx_plugin_lasting name manifest)
    file(STRINGS ${manifest} said REGEX "^  restart: true *(#.*)?$")
    if(said)
        return()
    endif()
    set(IVX_LASTING_NAME ${name})
    set(IVX_LASTING_FOLDER ${CMAKE_INSTALL_FULL_DATADIR}/ivx/plugins/${name}/view)
    configure_file(${IVX_LASTING_IN} ${CMAKE_CURRENT_BINARY_DIR}/${name}-lasting.cmake @ONLY)
    install(SCRIPT ${CMAKE_CURRENT_BINARY_DIR}/${name}-lasting.cmake)
endfunction()

function(ivx_plugin name)
    cmake_parse_arguments(P "SERVED" "PACKAGE;NODE;QML" "SOURCES;INCLUDES;IMPORTS;USES;ENV;UNITS" ${ARGN})
    set(here ${CMAKE_CURRENT_SOURCE_DIR})
    set(out ${CMAKE_CURRENT_BINARY_DIR})
    ivx_plugin_messages(${P_PACKAGE} IMPORTS ${P_IMPORTS} USES ${P_USES})

    # The process.
    if(NOT P_SERVED)
        set(app ${here}/apps/${P_NODE}Plugin)
        file(GLOB handlers ${app}/impl/*.cc)
        add_executable(${P_PACKAGE} ${app}/main/main.cc ${handlers} ${P_SOURCES} ${out}/model/model.h)
        target_include_directories(${P_PACKAGE} PRIVATE ${app} ${here}/config ${out}/model ${P_INCLUDES})
        target_link_libraries(${P_PACKAGE} PRIVATE ${P_PACKAGE}_pb plugin_process theia::runtime theia::tombstone)
        install(TARGETS ${P_PACKAGE} RUNTIME DESTINATION ${CMAKE_INSTALL_LIBEXECDIR}/ivx/${name})
        install(FILES ${here}/config/${P_PACKAGE}.json DESTINATION ${CMAKE_INSTALL_LIBEXECDIR}/ivx/${name})
        if(P_UNITS)
            ivx_plugin_units(${name} MANIFEST ${here}/plugin.yaml UNITS ${P_UNITS})
            install(FILES ${P_UNITS} DESTINATION lib/systemd/system)
            foreach(unit ${P_UNITS})  # its log (IVX_PLUGIN_LOG): the generator's drop-in, never the plugin's
                ivx_plugin_unit_log(log ${name} ${unit})
                if(log)
                    get_filename_component(file ${unit} NAME)
                    file(WRITE ${out}/${file}.d/ivx-log.conf "${log}")
                    install(FILES ${out}/${file}.d/ivx-log.conf DESTINATION lib/systemd/system/${file}.d)
                endif()
            endforeach()
        else()
            ivx_plugin_tree(${name} PACKAGE ${P_PACKAGE} MANIFEST ${here}/plugin.yaml LIBEXECDIR ${CMAKE_INSTALL_FULL_LIBEXECDIR}
                            OUT ${out}/ivx-${name}.json ENV ${P_ENV})
            install(FILES ${out}/ivx-${name}.json DESTINATION lib/theia/tree.d)
        endif()
    endif()

    # The view: it brings no runtime of its own, and nothing that keeps it in the process
    # after an unload. The same two checks as Theia's node_library.bzl.
    ivx_plugin_version(version ${here}/plugin.yaml)
    set(app ${here}/apps/${P_NODE}View)
    file(GLOB handlers ${app}/impl/*.cc)
    set(view ${P_NODE}View)
    add_library(${view} MODULE ${app}/library/library.cc ${handlers})
    target_include_directories(${view} PRIVATE ${app} ${here}/config)
    target_link_libraries(${view} PRIVATE ${P_PACKAGE}_pb plugin_view theia::view_node Qt6::Core)
    if(P_QML)  # else its panels are a page
        string(REPLACE . / prefix ${P_QML})
        file(GLOB qml ${here}/qml/*.qml ${here}/qml/qmldir)
        qt_add_resources(${view} ${P_PACKAGE}_qml PREFIX /qt/qml/${prefix}/${version} BASE ${here}/qml FILES ${qml})
    endif()
    add_custom_command(TARGET ${view} POST_BUILD VERBATIM COMMAND sh -euc
        "syms=$('${CMAKE_READELF}' -W --dyn-syms \"$1\"); bad=$(echo \"$syms\" | awk '($5 == \"GLOBAL\" && $7 != \"UND\" && $8 ~ /^_ZN5theia7runtime/) || $5 == \"UNIQUE\" {print $8}' | head -n 3); [ -z \"$bad\" ] || { echo \"$1 has a runtime of its own or could never be unloaded: $bad\" >&2; exit 1; }"
        sh $<TARGET_FILE:${view}>)

    cmake_language(EVAL CODE "cmake_language(DEFER CALL ivx_plugin_lasting [[${name}]] [[${here}/plugin.yaml]])")

    set(folder ${CMAKE_INSTALL_DATADIR}/ivx/plugins/${name})
    install(FILES ${here}/plugin.yaml DESTINATION ${folder})
    ivx_plugin_notices(${here} ${folder}/licenses)
    install(FILES ${here}/avatar.webp DESTINATION ${folder} OPTIONAL)  # its small picture, if it has one (protocol/README.md)
    install(TARGETS ${view} LIBRARY DESTINATION ${folder}/view/${CMAKE_SYSTEM_PROCESSOR}/${version})
    if(EXISTS ${here}/web)  # its panels are a page
        install(DIRECTORY ${here}/web/ DESTINATION ${folder}/web)
    endif()
    if(EXISTS ${here}/nina)  # else Nina does not take it
        install(DIRECTORY ${here}/nina/ DESTINATION ${folder}/nina)
        install(FILES ${out}/messages.binpb ${out}/bounds.options DESTINATION ${folder}/nina)
    endif()

    # In this one form, so that no reader of YAML is needed; IVI Core checks the rest.
    file(STRINGS ${here}/plugin.yaml folders REGEX "^ *folders:")
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${here}/plugin.yaml)
    set(lines "")
    if(NOT P_SERVED AND NOT P_UNITS)  # its log's folder (tree.cmake): its own, read by Theia's group
        ivx_plugin_log_folder(lines ${name})
    endif()
    if(folders)
        if(NOT folders MATCHES "^  folders: \\[((run|state)(, (run|state))?)\\] *(#.*)?$")
            message(FATAL_ERROR "${name}: plugin.yaml: write it as `  folders: [run, state]`, not: ${folders}")
        endif()
        string(REPLACE ", " ";" folders "${CMAKE_MATCH_1}")
        string(APPEND lines "# What ${name}'s plugin.yaml asks for in system.folders.\n")
        set(run /run/ivx-plugins)
        set(state /var/lib/ivx-plugin-state)
        foreach(folder IN LISTS folders)
            string(APPEND lines "d ${${folder}} 0755 root root -\n")
            string(APPEND lines "d ${${folder}}/${name} 0750 ivx-${name} ivx-${name} -\n")
        endforeach()
    endif()
    if(lines)
        file(WRITE ${out}/tmpfiles.conf "${lines}")
        install(FILES ${out}/tmpfiles.conf DESTINATION lib/tmpfiles.d RENAME ivx-plugin-${name}.conf)
    endif()
endfunction()
