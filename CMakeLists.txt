cmake_minimum_required(VERSION 3.16)
project(OceanWaveSimulator LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

if(POLICY CMP0135)
    cmake_policy(SET CMP0135 NEW)
endif()

# ---------------------------------------------------------------------------
# Third-party libraries (downloaded on the first configure)
# ---------------------------------------------------------------------------
include(FetchContent)

set(GLFW_BUILD_DOCS     OFF CACHE BOOL "" FORCE)
set(GLFW_BUILD_TESTS    OFF CACHE BOOL "" FORCE)
set(GLFW_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(GLFW_INSTALL        OFF CACHE BOOL "" FORCE)

FetchContent_Declare(glfw
    URL https://github.com/glfw/glfw/archive/refs/tags/3.4.zip)
# glm is header-only; SOURCE_SUBDIR points nowhere so its own CMake is skipped
FetchContent_Declare(glm
    URL https://github.com/g-truc/glm/archive/refs/tags/1.0.1.zip
    SOURCE_SUBDIR not-used)
FetchContent_Declare(imgui
    URL https://github.com/ocornut/imgui/archive/refs/tags/v1.91.8.zip)

FetchContent_MakeAvailable(glfw glm imgui)

find_package(Threads REQUIRED)

# glad (generated for OpenGL 4.1 core, checked into external/)
add_library(glad STATIC external/glad/src/glad.c)
target_include_directories(glad PUBLIC external/glad/include)

# Dear ImGui with the GLFW + OpenGL3 backends
add_library(imgui STATIC
    ${imgui_SOURCE_DIR}/imgui.cpp
    ${imgui_SOURCE_DIR}/imgui_draw.cpp
    ${imgui_SOURCE_DIR}/imgui_tables.cpp
    ${imgui_SOURCE_DIR}/imgui_widgets.cpp
    ${imgui_SOURCE_DIR}/backends/imgui_impl_glfw.cpp
    ${imgui_SOURCE_DIR}/backends/imgui_impl_opengl3.cpp)
target_include_directories(imgui PUBLIC ${imgui_SOURCE_DIR} ${imgui_SOURCE_DIR}/backends)
target_link_libraries(imgui PUBLIC glfw)

# ---------------------------------------------------------------------------
# The simulator
# ---------------------------------------------------------------------------
add_executable(OceanSim
    src/main.cpp
    src/Shader.cpp
    src/OceanGrid.cpp
    src/Waves.cpp
    src/FFTOcean.cpp
    src/Sky.cpp
    src/Buoys.cpp
    src/Film.cpp)

target_include_directories(OceanSim PRIVATE src external/stb ${glm_SOURCE_DIR})
target_link_libraries(OceanSim PRIVATE glad glfw imgui Threads::Threads ${CMAKE_DL_LIBS})
target_compile_definitions(OceanSim PRIVATE
    OCEAN_SHADER_DIR="${CMAKE_SOURCE_DIR}/shaders"
    OCEAN_ASSET_DIR="${CMAKE_SOURCE_DIR}/assets"
    GLM_ENABLE_EXPERIMENTAL)

if(MSVC)
    target_compile_options(OceanSim PRIVATE /W3 /MP)
    target_compile_definitions(OceanSim PRIVATE _CRT_SECURE_NO_WARNINGS)
    set_property(DIRECTORY ${CMAKE_SOURCE_DIR} PROPERTY VS_STARTUP_PROJECT OceanSim)
    set_target_properties(OceanSim PROPERTIES VS_DEBUGGER_WORKING_DIRECTORY "$<TARGET_FILE_DIR:OceanSim>")
else()
    target_compile_options(OceanSim PRIVATE -Wall -Wno-unused-parameter)
endif()

# Copy shaders and film data next to the executable so the build folder can be zipped and run anywhere
add_custom_command(TARGET OceanSim POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory
            ${CMAKE_SOURCE_DIR}/shaders $<TARGET_FILE_DIR:OceanSim>/shaders
    COMMAND ${CMAKE_COMMAND} -E copy_directory
            ${CMAKE_SOURCE_DIR}/assets $<TARGET_FILE_DIR:OceanSim>/assets)
