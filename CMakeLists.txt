cmake_minimum_required(VERSION 3.16)
project(binary_codec_generator LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# The generator needs PyYAML and Jinja2 (see requirements.txt). Point CMake at a
# suitable interpreter with -DPython3_EXECUTABLE=/path/to/python if needed.
find_package(Python3 REQUIRED COMPONENTS Interpreter)
execute_process(
  COMMAND "${Python3_EXECUTABLE}" -c "import yaml, jinja2"
  RESULT_VARIABLE _py_deps_rc
  OUTPUT_QUIET ERROR_QUIET)
if(NOT _py_deps_rc EQUAL 0)
  message(FATAL_ERROR
    "${Python3_EXECUTABLE} cannot import yaml and jinja2. Install requirements.txt "
    "into it, or pass -DPython3_EXECUTABLE=<python with those packages>.")
endif()

if(MSVC)
  set(CODEC_WARNINGS /W4 /WX /permissive-)
else()
  set(CODEC_WARNINGS
    -Wall -Wextra -Wpedantic -Werror
    -Wshadow -Wconversion -Wsign-conversion -Wold-style-cast -Wcast-qual)
  if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
    list(APPEND CODEC_WARNINGS -Wuseless-cast -Wduplicated-cond -Wlogical-op)
  endif()
endif()

set(GENERATOR "${CMAKE_CURRENT_SOURCE_DIR}/generator.py")
set(TEMPLATES
  "${CMAKE_CURRENT_SOURCE_DIR}/Msgs.h.j2"
  "${CMAKE_CURRENT_SOURCE_DIR}/Encoder.h.j2"
  "${CMAKE_CURRENT_SOURCE_DIR}/Decoder.h.j2")

# codec_generate(<name> <schema>): generates Msgs.h/Encoder.h/Decoder.h from
# <schema> into ${CMAKE_BINARY_DIR}/generated/<name> and defines an INTERFACE
# target codec_<name> whose include path points there. Headers are regenerated
# whenever the schema, a template or the generator changes.
function(codec_generate name schema)
  set(out "${CMAKE_BINARY_DIR}/generated/${name}")
  set(headers "${out}/Msgs.h" "${out}/Encoder.h" "${out}/Decoder.h")
  add_custom_command(
    OUTPUT ${headers}
    COMMAND "${Python3_EXECUTABLE}" "${GENERATOR}" --schema "${schema}" --out-dir "${out}"
    COMMAND "${CMAKE_COMMAND}" -E touch ${headers}
    DEPENDS "${GENERATOR}" ${TEMPLATES} "${schema}"
    COMMENT "Generating C++ codec '${name}' from ${schema}"
    VERBATIM)
  add_custom_target(codec_${name}_headers DEPENDS ${headers})
  add_library(codec_${name} INTERFACE)
  target_include_directories(codec_${name} INTERFACE "${out}")
  add_dependencies(codec_${name} codec_${name}_headers)

  # Each generated header must compile on its own (self-contained includes).
  set(checks)
  foreach(h Msgs.h Encoder.h Decoder.h)
    set(src "${CMAKE_BINARY_DIR}/header_checks/${name}_${h}.cpp")
    file(WRITE "${src}.in" "#include \"${h}\"\n#include \"${h}\"  // include guard check\n")
    configure_file("${src}.in" "${src}" COPYONLY)
    list(APPEND checks "${src}")
  endforeach()
  add_library(header_check_${name} OBJECT ${checks})
  target_link_libraries(header_check_${name} PRIVATE codec_${name})
  target_compile_options(header_check_${name} PRIVATE ${CODEC_WARNINGS})
endfunction()

codec_generate(main "${CMAKE_CURRENT_SOURCE_DIR}/schema.yaml")
codec_generate(features "${CMAKE_CURRENT_SOURCE_DIR}/tests/schemas/features.yaml")
codec_generate(legacy "${CMAKE_CURRENT_SOURCE_DIR}/tests/schemas/legacy.yaml")

add_executable(test_codec tests/test_codec.cpp)
target_link_libraries(test_codec PRIVATE codec_main)
target_include_directories(test_codec PRIVATE tests)
target_compile_options(test_codec PRIVATE ${CODEC_WARNINGS})

add_executable(test_features tests/test_features.cpp)
target_link_libraries(test_features PRIVATE codec_features)
target_include_directories(test_features PRIVATE tests)
target_compile_options(test_features PRIVATE ${CODEC_WARNINGS})

add_executable(test_legacy tests/test_legacy.cpp)
target_link_libraries(test_legacy PRIVATE codec_legacy)
target_include_directories(test_legacy PRIVATE tests)
target_compile_options(test_legacy PRIVATE ${CODEC_WARNINGS})

enable_testing()
add_test(NAME cpp_codec COMMAND test_codec)
add_test(NAME cpp_features COMMAND test_features)
add_test(NAME cpp_legacy COMMAND test_legacy)
add_test(NAME python_generator
  COMMAND "${Python3_EXECUTABLE}" -m unittest discover -s tests -p "test_*.py" -v
  WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}")
