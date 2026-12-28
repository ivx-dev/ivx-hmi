# What Theia's supervisor starts of a plugin, as a file of the plugin's own package beside Theia's tree
# (Theia 0.3.3 or later: contrib/skills/theia/references/manifest-py-syntax.md, "the files of the tree"):
#
#   ivx_plugin_tree(web-radio PACKAGE web_radio MANIFEST plugin.yaml LIBEXECDIR /usr/libexec OUT ivx-web-radio.json
#                   ENV IVX_MPD_SOCKET=/run/mpd/socket)
#
# Its id, version and memory are plugin.yaml's, each on a line of its own, so that no reader of YAML is needed.
# The group is ivx-NAME, never the child's name: Theia refuses a file with both. The process runs as the user ivx-NAME, whom the car's
# installer makes (ivx-docs, IVX-PLT-SUP §5b). A plugin that ends again and
# again gives up alone. ENV: what this image says to it, NAME=VALUE; one without a value is left out.
# Its sockets: unix, inet, inet6 and tipc (it is a Theia node), and netlink when plugin.yaml says
# `  address_families: [netlink]` (a watch of the network, plugins/common/net/NetWatch.h); the supervisor refuses any other.
# The address families a plugin's process may open, in Theia's words (unix inet inet6 tipc, and netlink when plugin.yaml
# asks for it), into the variable OUT.
function(ivx_plugin_families out name manifest)
    set(families unix inet inet6 tipc)
    file(STRINGS ${manifest} line REGEX "^ *address_families:")
    if(line)
        if(NOT line MATCHES "^  address_families: \\[netlink\\] *(#.*)?$")
            message(FATAL_ERROR "${name}: plugin.yaml: the one address family a plugin may add is netlink, as `  address_families: [netlink]`, not: ${line}")
        endif()
        list(APPEND families netlink)
    endif()
    set(${out} ${families} PARENT_SCOPE)
endfunction()

# A plugin that starts its process by systemd units of its own (ivx_plugin's UNITS) and not by the supervisor: every unit
# that starts a process has RestrictAddressFamilies= with the families above, no more and no fewer, on one line; it holds
# for each Exec*= line of the unit (ExecStartPre and the rest too). Without the line a unit may open any family, so a
# missing one is refused as well. Not checked: a unit with no Exec*= line (a .path, a .timer: systemd starts nothing of
# it), and one whose every Exec*= line is systemctl's (`systemctl try-restart ivx-google.service`). A drop-in
# (NAME.service.d/*.conf) could set the line again: UNITS takes none.
#
#   ivx_plugin_units(google MANIFEST plugin.yaml UNITS ivx-google.service ivx-google-again@.service)
function(ivx_plugin_units name)
    cmake_parse_arguments(P "" "MANIFEST" "UNITS" ${ARGN})
    ivx_plugin_families(families ${name} ${P_MANIFEST})
    set(wanted "")
    foreach(f ${families})
        string(TOUPPER "AF_${f}" af)
        list(APPEND wanted ${af})
    endforeach()
    list(SORT wanted)
    list(JOIN wanted " " w)
    foreach(unit ${P_UNITS})
        get_filename_component(file ${unit} NAME)
        if(file MATCHES "[.]conf$" OR unit MATCHES "[.]d/[^/]*$")
            message(FATAL_ERROR "${name}: ${unit}: a drop-in could set what the unit says again; a plugin's UNITS has none")
        endif()
        file(STRINGS ${unit} runs REGEX "^ *Exec[A-Za-z]*=")
        set(others "")
        foreach(run ${runs})
            if(NOT run MATCHES "^ *Exec[A-Za-z]*=[-@:+!|]*(/usr/bin/|/bin/)?systemctl( |$)")
                list(APPEND others "${run}")
            endif()
        endforeach()
        if(NOT others)
            continue()  # it starts nothing, or only systemctl
        endif()
        file(STRINGS ${unit} lines REGEX "^ *RestrictAddressFamilies=")
        list(LENGTH lines n)
        if(NOT n EQUAL 1)
            message(FATAL_ERROR "${name}: ${file} starts a process and needs one line `RestrictAddressFamilies=${w}` (plugin.yaml's system.address_families), it has ${n}")
        endif()
        string(REGEX REPLACE "^ *RestrictAddressFamilies= *" "" said "${lines}")
        string(REGEX REPLACE " +" ";" said "${said}")
        list(SORT said)
        if(NOT said STREQUAL wanted)
            message(FATAL_ERROR "${name}: ${file}: RestrictAddressFamilies= is not what plugin.yaml's system.address_families gives: ${w}")
        endif()
    endforeach()
endfunction()

function(ivx_plugin_tree name)
    cmake_parse_arguments(P "" "PACKAGE;MANIFEST;LIBEXECDIR;OUT" "ENV" ${ARGN})
    foreach(key id version memory_mb)
        file(STRINGS ${P_MANIFEST} line REGEX "^ *${key}:")
        if(key STREQUAL "memory_mb" AND NOT line)
            set(line "  memory_mb: 64")  # as ivi-core/README.md says
        endif()
        if(NOT line MATCHES "^ *${key}: ([0-9][0-9.]*) *(#.*)?$")
            message(FATAL_ERROR "${name}: plugin.yaml: write one line `${key}: NUMBER`, not: ${line}")
        endif()
        set(${key} ${CMAKE_MATCH_1})
    endforeach()
    math(EXPR memory "${memory_mb} * 1048576")
    ivx_plugin_families(families ${name} ${P_MANIFEST})
    list(JOIN families "\", \"" families)
    set(families "\"${families}\"")
    set(at ${P_LIBEXECDIR}/ivx/${name})
    set(env "\"THEIA_CONFIG\": \"${at}/${P_PACKAGE}.json\"")
    foreach(one IN LISTS P_ENV)
        if(NOT one MATCHES "^([A-Z][A-Z0-9_]*)=([^\"\\]*)$")
            message(FATAL_ERROR "${name}: ENV wants NAME=VALUE, without quotes and backslashes, not: ${one}")
        endif()
        if(NOT CMAKE_MATCH_2 STREQUAL "")
            string(APPEND env ",\n        \"${CMAKE_MATCH_1}\": \"${CMAKE_MATCH_2}\"")
        endif()
    endforeach()
    file(WRITE ${P_OUT} "{
  \"name\": \"ivx-${name}\",
  \"version\": \"${version}\",
  \"strategy\": \"one_for_one\",
  \"max_restarts\": 3,
  \"max_seconds\": 5,
  \"on_limit\": \"stop_group\",
  \"children\": [
    {
      \"name\": \"${P_PACKAGE}\",
      \"type\": \"worker\",
      \"user\": \"ivx-${name}\",
      \"restart\": \"permanent\",
      \"shutdown\": 1000,
      \"mem_limit_bytes\": 1073741824,
      \"memory_max_bytes\": ${memory},
      \"address_families\": [${families}],
      \"start_cmd\": [
        \"${at}/${P_PACKAGE}\"
      ],
      \"nodes\": [
        {
          \"name\": \"${P_PACKAGE}_plugin\",
          \"reporting\": true,
          \"tipc_type\": \"0xD0495301\",
          \"tipc_instance\": \"${id}\"
        }
      ],
      \"env\": {
        ${env}
      }
    }
  ]
}
")
endfunction()
