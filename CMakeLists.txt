cmake_minimum_required(VERSION 3.18)
project(PBRRayTracer LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

option(RT_BUILD_GUI "Build the GLFW/OpenGL viewer (downloads GLFW)" ON)
option(RT_BUILD_TESTS "Build unit tests" ON)

include(FetchContent)

# stb_image_write (single header, MIT / public domain dual license; license text
# is at the end of the header). Pinned to a specific commit.
FetchContent_Declare(stb
  URL https://github.com/nothings/stb/archive/21866938dc8288aec83f31bb02e655a0d3847cd7.tar.gz
  DOWNLOAD_EXTRACT_TIMESTAMP TRUE
)
FetchContent_MakeAvailable(stb)  # header-only: just downloads and extracts

# ---------------------------------------------------------------------------
# Core path-tracing library (no windowing dependencies).
add_library(rtcore STATIC
  src/renderer.cpp
  src/scene_loader.cpp
  src/image_io.cpp
)
target_include_directories(rtcore PUBLIC include)
target_include_directories(rtcore PRIVATE ${stb_SOURCE_DIR})
find_package(Threads REQUIRED)
target_link_libraries(rtcore PUBLIC Threads::Threads)
if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
  target_compile_options(rtcore PRIVATE -Wall -Wextra)
endif()

add_executable(raytracer src/main.cpp)
target_link_libraries(raytracer PRIVATE rtcore)

if(RT_BUILD_GUI)
  set(GLFW_BUILD_DOCS OFF CACHE BOOL "" FORCE)
  set(GLFW_BUILD_TESTS OFF CACHE BOOL "" FORCE)
  set(GLFW_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
  set(GLFW_INSTALL OFF CACHE BOOL "" FORCE)
  FetchContent_Declare(glfw
    URL https://github.com/glfw/glfw/releases/download/3.4/glfw-3.4.zip
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE
  )
  FetchContent_MakeAvailable(glfw)
  find_package(OpenGL REQUIRED)
  target_link_libraries(raytracer PRIVATE glfw OpenGL::GL)
  target_compile_definitions(raytracer PRIVATE RT_WITH_GUI=1)
endif()

# ---------------------------------------------------------------------------
if(RT_BUILD_TESTS)
  enable_testing()
  add_executable(rt_tests tests/test_main.cpp)
  target_link_libraries(rt_tests PRIVATE rtcore)
  target_compile_definitions(rt_tests PRIVATE RT_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")

  foreach(group vector ray_sphere quad reflect_refract schlick camera tonemap output_pipeline material_details hollow_glass ggx bsdf_consistency
                furnace nee_mis render_sanity scene_file determinism)
    add_test(NAME ${group} COMMAND rt_tests ${group})
  endforeach()
  set_tests_properties(furnace nee_mis render_sanity PROPERTIES TIMEOUT 600)

  # End-to-end: the CLI renders headlessly, then the output file is validated.
  add_test(NAME cli_headless_render
    COMMAND raytracer --headless --scene cornell --width 96 --height 96 --spp 16 --out cli_cornell.ppm)
  add_test(NAME cli_output_check COMMAND rt_tests check_ppm cli_cornell.ppm 96 96)
  set_tests_properties(cli_headless_render PROPERTIES FIXTURES_SETUP cli_render)
  set_tests_properties(cli_output_check PROPERTIES FIXTURES_REQUIRED cli_render)
  add_test(NAME cli_bad_scene_fails COMMAND raytracer --headless --scene does_not_exist.scene --out x.ppm)
  set_tests_properties(cli_bad_scene_fails PROPERTIES WILL_FAIL TRUE)

  # Argument validation happens before rendering: a huge render with a bad argument
  # must fail immediately (short timeout) with a clear error.
  add_test(NAME cli_rejects_spp_zero COMMAND raytracer --headless --scene cornell --spp 0 --out x.ppm)
  add_test(NAME cli_rejects_spp_negative COMMAND raytracer --headless --scene cornell --spp -5 --out x.ppm)
  add_test(NAME cli_rejects_bad_extension
    COMMAND raytracer --headless --scene cornell --width 4000 --spp 100000 --out x.jpg)
  set_tests_properties(cli_rejects_spp_zero cli_rejects_spp_negative cli_rejects_bad_extension
    PROPERTIES WILL_FAIL TRUE TIMEOUT 15)
  add_test(NAME cli_spp_error_message COMMAND raytracer --headless --spp 0 --out x.ppm)
  set_tests_properties(cli_spp_error_message PROPERTIES PASS_REGULAR_EXPRESSION "error: --spp must be a positive integer")
  add_test(NAME cli_ext_error_message COMMAND raytracer --headless --width 4000 --spp 100000 --out x.jpg)
  set_tests_properties(cli_ext_error_message PROPERTIES PASS_REGULAR_EXPRESSION "error: --out must end in .png or .ppm" TIMEOUT 15)
endif()
