# Her shaders as a plain GLES 2 or GL 2.1 takes them: no GLSL text of a .qsb may require an extension (ivx-image,
# 31 December 2026: textureLod in face.frag made the "100 es" text require GL_EXT_shader_texture_lod, which the car's
# graphics do not offer, and her face was not drawn; the desktop's OpenGL never showed it).
# cmake -DQSB=<qsb> -DDIR=<build>/.qsb -P shaders-plain.cmake
file(GLOB_RECURSE files "${DIR}/*.qsb")
if(NOT files)
  message(FATAL_ERROR "no .qsb under ${DIR}")
endif()
set(bad "")
foreach(f IN LISTS files)
  execute_process(COMMAND "${QSB}" -d "${f}" OUTPUT_VARIABLE dump RESULT_VARIABLE rc)
  if(NOT rc EQUAL 0)
    message(FATAL_ERROR "qsb -d ${f}: ${rc}")
  endif()
  # the dump's texts, each after its "Shader N: KIND VERSION [...]" line; the GLSL ones checked
  string(REGEX MATCHALL "#extension [A-Za-z0-9_]+ *: *require" req "${dump}")
  if(req)
    list(REMOVE_DUPLICATES req)
    get_filename_component(n "${f}" NAME)
    string(APPEND bad "  ${n}: ${req}\n")
  endif()
  get_filename_component(n "${f}" NAME)
  message(STATUS "${n}: no extension required")
endforeach()
if(bad)
  message(FATAL_ERROR "a shader needs an extension a car's GLES 2 may not have:\n${bad}")
endif()
