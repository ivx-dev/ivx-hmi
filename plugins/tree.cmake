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
    set(families "\"unix\", \"inet\", \"inet6\", \"tipc\"")
    file(STRINGS ${P_MANIFEST} line REGEX "^ *address_families:")
    if(line)
        if(NOT line MATCHES "^  address_families: \\[netlink\\] *(#.*)?$")
            message(FATAL_ERROR "${name}: plugin.yaml: the one address family a plugin may add is netlink, as `  address_families: [netlink]`, not: ${line}")
        endif()
        string(APPEND families ", \"netlink\"")
    endif()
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
