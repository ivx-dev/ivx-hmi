# What Theia's supervisor starts for the dials on USB, as a file beside Theia's tree, and the folders it needs, as a file of
# systemd-tmpfiles (README.md, "In the image"). Into the folder OUT: dials.json and dials.conf.
#
#   dials_tree(OUT /build/dials LIBEXECDIR /usr/libexec)
#
# It is no plugin: the group, its user and its folders are called dials, without ivx-, by which the image and the updater know a plugin's.
# Theia takes the user because it is called like its group. IVX_PLUGIN_LOG and IVX_PLUGIN_LOG_LIMIT are plugins/tree.cmake's: where
# every process of an image logs; without them there is no file.
include(${CMAKE_CURRENT_LIST_DIR}/../../plugins/tree.cmake)
function(dials_tree)
    cmake_parse_arguments(P "" "OUT;LIBEXECDIR" "" ${ARGN})
    set(logger "")
    set(folders "# The dials' own folder: the file that says which one is left.\nd /var/lib/dials 0750 dials dials -\n")
    if(IVX_PLUGIN_LOG)
        ivx_plugin_logger(logger dials)  # it also refuses what is no such folder, or no such limit
        string(REPLACE "/ivx-dials/ivx-dials.log" "/dials/dials.log" logger "${logger}")
        string(APPEND folders "# Its log (IVX_PLUGIN_LOG).\nd ${IVX_PLUGIN_LOG}/dials 2750 dials theia -\n")
    endif()
    file(WRITE ${P_OUT}/dials.conf "${folders}")
    file(WRITE ${P_OUT}/dials.json "{
  \"name\": \"dials\",
  \"version\": \"0.1.0\",
  \"strategy\": \"one_for_one\",
  \"max_restarts\": 3,
  \"max_seconds\": 5,
  \"on_limit\": \"stop_group\",
  \"retry_after_s\": 5,
  \"children\": [
    {
      \"name\": \"dials_usb\",
      \"type\": \"worker\",
      \"user\": \"dials\",
      \"restart\": \"permanent\",
      \"shutdown\": 1000,
      \"memory_max_bytes\": 33554432,
      \"address_families\": [\"unix\", \"tipc\"],
      \"needs_path\": \"/dev/ivx-dials\",
      \"start_cmd\": [
        \"${P_LIBEXECDIR}/ivx/dials-usb\"
      ],${logger}
      \"nodes\": [
        {
          \"name\": \"dial_source\",
          \"reporting\": true,
          \"tipc_type\": \"0xD0495307\",
          \"tipc_instance\": \"0\"
        }
      ],
      \"env\": {
        \"IVX_DIALS_USB_FROM\": \"/dev/ivx-dials\",
        \"IVX_DIALS_USB_KEPT\": \"/var/lib/dials/sides\"
      }
    }
  ]
}
")
endfunction()
