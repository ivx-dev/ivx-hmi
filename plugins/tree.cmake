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
    file(STRINGS ${manifest} line REGEX "^  address_families:")  # system's own; system.units' are deeper
    if(line)
        if(NOT line MATCHES "^  address_families: \\[netlink\\] *(#.*)?$")
            message(FATAL_ERROR "${name}: plugin.yaml: the one address family a plugin may add is netlink, as `  address_families: [netlink]`, not: ${line}")
        endif()
        list(APPEND families netlink)
    endif()
    set(${out} ${families} PARENT_SCOPE)
endfunction()

# What plugin.yaml's system.units lets one unit open beyond the plugin's own families, into the variable OUT (netlink,
# bluetooth: the closed list). It names the plugin's own units only (ivx-NAME.service, ivx-NAME-*, ivx-NAME@*). Its one form, each unit on a line and its families on the next:
#
#   system:
#     units:
#       ivx-phone-obex.service:
#         address_families: [bluetooth]
function(ivx_plugin_unit_extras out name manifest unit)
    file(STRINGS ${manifest} lines ENCODING UTF-8)  # without it a line is cut at its first byte that is not ASCII (a "§")
    set(where "") # "", system, units, or the unit's name
    set(extras "")
    foreach(line IN LISTS lines)
        if(line MATCHES "^ *(#.*)?$")
            continue()
        elseif(line MATCHES "^system: *(#.*)?$")
            set(where system)
        elseif(line MATCHES "^[^ ]")
            set(where "")
        elseif(where STREQUAL "")
        elseif(line MATCHES "^  units: *(#.*)?$")
            set(where units)
        elseif(line MATCHES "^  [^ ]")
            set(where system)
        elseif(where STREQUAL "system")
        elseif(line MATCHES "^    ([A-Za-z0-9@._-]+[.](service|socket|path|timer)): *(#.*)?$")
            set(where ${CMAKE_MATCH_1})
            if(NOT where MATCHES "^ivx-${name}([-@][a-z0-9@._-]*)?[.](service|socket)$")
                message(FATAL_ERROR "${name}: plugin.yaml: system.units: ${where} is not a unit of ${name}'s own (ivx-${name}.service, ivx-${name}-*, ivx-${name}@*)")
            endif()
        elseif(NOT where STREQUAL "units" AND line MATCHES "^      address_families: \\[([a-z, ]*)\\] *(#.*)?$")
            string(REGEX REPLACE "[ ,]+" ";" these "${CMAKE_MATCH_1}")
            foreach(f IN LISTS these)
                if(NOT f MATCHES "^(netlink|bluetooth)$")
                    message(FATAL_ERROR "${name}: plugin.yaml: system.units.${where}: the families a unit may add are netlink and bluetooth, not ${f}")
                endif()
            endforeach()
            if(where STREQUAL unit)
                set(extras ${these})
            endif()
        else()
            message(FATAL_ERROR "${name}: plugin.yaml: system.units is a unit's name on a line of its own and `      address_families: [...]` under it, not: ${line}")
        endif()
    endforeach()
    set(${out} ${extras} PARENT_SCOPE)
endfunction()

# A plugin that starts its process by systemd units of its own (ivx_plugin's UNITS) and not by the supervisor: every unit
# that starts a process has one line RestrictAddressFamilies= that opens no more than its ceiling, and may open fewer
# (revisor, 28 Dec: narrower, never wider). The ceiling: unix inet inet6 tipc, the plugin's own (system.address_families)
# and the unit's (system.units). The unit of the plugin's program, ivx-NAME.service, has the plugin's own extras: netlink
# declared and not opened is a unit that forgot it. It holds for each Exec*= line (ExecStartPre and the
# rest). Without the line, with an empty one or with a list of what not (~AF_...), a unit may open any family: refused.
# Not checked: a unit with no Exec*= line (a .path, a .timer: systemd starts nothing of it), and one whose every Exec*=
# line is systemctl's (`systemctl try-restart ivx-google.service`). A drop-in (NAME.service.d/*.conf) could set the line
# again: UNITS takes none. Bluetooth only in a package of the car's bundle: ivx's scripts/check_bundle_units says that.
#
#   ivx_plugin_units(google MANIFEST plugin.yaml UNITS ivx-google.service ivx-google-again@.service)
function(ivx_plugin_units name)
    cmake_parse_arguments(P "" "MANIFEST" "UNITS" ${ARGN})
    ivx_plugin_families(families ${name} ${P_MANIFEST})
    set(own ${families})
    list(REMOVE_ITEM own unix inet inet6 tipc)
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
        ivx_plugin_unit_extras(extras ${name} ${P_MANIFEST} ${file})
        set(ceiling ${families} ${extras})
        list(REMOVE_DUPLICATES ceiling)
        set(allowed "")
        foreach(f ${ceiling})
            string(TOUPPER "AF_${f}" af)
            list(APPEND allowed ${af})
        endforeach()
        list(SORT allowed)
        list(JOIN allowed " " a)
        file(STRINGS ${unit} lines REGEX "^ *RestrictAddressFamilies=")
        list(LENGTH lines n)
        if(NOT n EQUAL 1)
            message(FATAL_ERROR "${name}: ${file} starts a process and needs one line `RestrictAddressFamilies=` with what it opens, of ${a} at most (plugin.yaml's system.address_families and system.units), it has ${n}")
        endif()
        string(REGEX REPLACE "^ *RestrictAddressFamilies= *" "" said "${lines}")
        string(STRIP "${said}" said)
        if(said STREQUAL "" OR said MATCHES "~")
            message(FATAL_ERROR "${name}: ${file}: RestrictAddressFamilies= empty or with ~ lets it open any other family: name those it opens, of ${a} at most")
        endif()
        string(REGEX REPLACE " +" ";" said "${said}")
        foreach(af ${said})
            list(FIND allowed ${af} i)
            if(i EQUAL -1)
                message(FATAL_ERROR "${name}: ${file}: RestrictAddressFamilies= is wider than plugin.yaml lets it be: ${af} is not of ${a}")
            endif()
        endforeach()
        if(file STREQUAL "ivx-${name}.service")
            foreach(f ${own})
                string(TOUPPER "AF_${f}" af)
                list(FIND said ${af} i)
                if(i EQUAL -1)
                    message(FATAL_ERROR "${name}: ${file} runs the plugin's program and lacks ${af}, which plugin.yaml's system.address_families declares")
                endif()
            endforeach()
        endif()
    endforeach()
endfunction()

# Where the plugin's process logs, through Theia's logger (the owner, 28 December 2026: every process logs through Theia's log
# service): a build's choice, off unless IVX_PLUGIN_LOG names the folder of the logs (the emulator's /var/log/ivx; the Pi has
# none until its logs have a limit). IVX_PLUGIN_LOG_LIMIT is what follows the file's path for Theia's file logger, as
# ";max=1M;keep=4" (Theia 0.3.10). Read as variables, not arguments: an argument would be cut at its semicolons. The supervisor
# gives the child's "logger" to the process as THEIA_LOGGER; the folder is made by the plugin's tmpfiles.d (plugin.cmake).
# The tmpfiles line of a plugin's log folder (IVX_PLUGIN_LOG, as ivx_plugin_logger names it): its own user's, read by
# Theia's group; "" without IVX_PLUGIN_LOG. Not IVX_PLUGIN_LOG itself: that is the image's (on the emulator a link to
# /data, which a line of ours met with a notice for every plugin), and tmpfiles makes it if it is missing.
function(ivx_plugin_log_folder out name)
    set(text "")
    if(IVX_PLUGIN_LOG)
        set(text "# Its log (IVX_PLUGIN_LOG).\nd ${IVX_PLUGIN_LOG}/ivx-${name} 2750 ivx-${name} theia -\n")
    endif()
    set(${out} "${text}" PARENT_SCOPE)
endfunction()

# The drop-in that gives a plugin's own unit its log (IVX_PLUGIN_LOG; revisor's ruling, 28 December 2026): systemd makes
# the folder the unit's user's, root's to read alone (a DynamicUser's in /var/log/private), no group of Theia's, and Theia's
# logger writes there. These three lines alone, for a .service that starts the plugin's program (not one that only runs
# systemctl); "" otherwise. A plugin brings no drop-in of its own (ivx_plugin_units refuses one): this is the generator's.
function(ivx_plugin_unit_log out name unit)
    set(text "")
    get_filename_component(file ${unit} NAME)
    if(IVX_PLUGIN_LOG AND file MATCHES "[.]service$")
        file(STRINGS ${unit} runs REGEX "^ *ExecStart=")
        set(starts "")
        foreach(run ${runs})
            if(NOT run MATCHES "^ *ExecStart=[-@:+!|]*(/usr/bin/|/bin/)?systemctl( |$)")
                set(starts yes)
            endif()
        endforeach()
        if(starts)
            set(text "[Service]\nLogsDirectory=ivx-${name}\nLogsDirectoryMode=0750\nEnvironment=\"THEIA_LOGGER=file:/var/log/ivx-${name}/ivx-${name}.log${IVX_PLUGIN_LOG_LIMIT}\"\n")
        endif()
    endif()
    set(${out} "${text}" PARENT_SCOPE)
endfunction()

function(ivx_plugin_logger out name)
    set(text "")
    if(IVX_PLUGIN_LOG)
        if(NOT IVX_PLUGIN_LOG MATCHES "^(/[a-z0-9._-]+)+$")
            message(FATAL_ERROR "IVX_PLUGIN_LOG: an absolute folder of lower-case letters, digits, . _ and -, not: ${IVX_PLUGIN_LOG}")
        endif()
        if(NOT "${IVX_PLUGIN_LOG_LIMIT}" MATCHES "^(;[a-z]+=[0-9A-Za-z]+)*$")
            message(FATAL_ERROR "IVX_PLUGIN_LOG_LIMIT: what follows the log's path, as ;max=1M;keep=4, not: ${IVX_PLUGIN_LOG_LIMIT}")
        endif()
        set(text "\n      \"logger\": \"file:${IVX_PLUGIN_LOG}/ivx-${name}/ivx-${name}.log${IVX_PLUGIN_LOG_LIMIT}\",")
    endif()
    set(${out} "${text}" PARENT_SCOPE)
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
    ivx_plugin_logger(logger ${name})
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
      ],${logger}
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
