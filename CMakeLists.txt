cmake_minimum_required(VERSION 3.10)
project(RayTracer LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED True)

message(STATUS "CXX Standard: ${CMAKE_CXX_STANDARD}")

# Include directories for project headers
include_directories(include)

# GLAD library
# Assumes glad.c is in lib/glad/src and glad.h is in lib/glad/include/glad
# khrplatform.h is in lib/glad/include/KHR
add_library(glad lib/glad/src/glad.c)
target_include_directories(glad PUBLIC lib/glad/include) # Allows #include "glad/glad.h"

# Find required packages
find_package(OpenGL REQUIRED)
find_package(glfw3 REQUIRED) # GLFW3 should be findable by CMake (e.g. installed via package manager)

# Executable
add_executable(RayTracer src/main.cpp)

# ImGui
# Add the ImGui source files directly
file(GLOB IMGUI_SOURCES
    "lib/imgui/*.cpp"
    "lib/imgui/backends/imgui_impl_glfw.cpp"
    "lib/imgui/backends/imgui_impl_opengl3.cpp"
)
add_library(imgui ${IMGUI_SOURCES})
target_include_directories(imgui PUBLIC lib/imgui lib/imgui/backends) # Allows #include "imgui.h" and #include "imgui_impl_glfw.h"

# Link libraries
# The order can be important: typically application sources, then libraries like glad, then glfw, then OpenGL.
if(OPENGL_FOUND AND GLFW3_FOUND)
    target_link_libraries(RayTracer PRIVATE glad glfw OpenGL::GL imgui) # Added imgui here
    message(STATUS "OpenGL, GLFW3, GLAD, and ImGui configured for linking.")
else()
    message(WARNING "OpenGL or GLFW3 not found. Please ensure they are installed and findable by CMake. ImGui linking might also fail.")
endif()

# If using MSVC, you might need to add this for older GLFW versions or specific setups
# if(MSVC)
#   target_link_libraries(RayTracer PRIVATE opengl32 glfw3dll)
# endif()
