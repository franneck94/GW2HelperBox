# The settings and libraries that the addon and its plugins share. The plugins include it when they are built
# on their own, so all paths start at this repository.
get_filename_component(GW2HB_HOST_DIR "${CMAKE_CURRENT_LIST_DIR}/.." ABSOLUTE)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(MSVC)
    add_compile_options(/MP)
endif()

if(DEFINED ENV{GW2_INSTALL_PATH})
    set(GW2_INSTALL_PATH "$ENV{GW2_INSTALL_PATH}" CACHE PATH "Path to the Guild Wars 2 installation directory" FORCE)
else()
    set(GW2_INSTALL_PATH "D:/GW2" CACHE PATH "Path to the Guild Wars 2 installation directory")
endif()
set(GW2_SECOND_INSTALL_PATH "D:/GW2_2" CACHE PATH "Path to a second Guild Wars 2 installation directory, skipped if it has no addons directory")

include(FetchContent)
FetchContent_Declare(
    imgui
    GIT_REPOSITORY https://github.com/ocornut/imgui.git
    GIT_TAG v1.80
)
FetchContent_MakeAvailable(imgui)

add_library(third_party_libs STATIC)
target_include_directories(third_party_libs PUBLIC
    ${imgui_SOURCE_DIR}
    ${imgui_SOURCE_DIR}/backends
)
file(GLOB IMGUI_SOURCES
    ${imgui_SOURCE_DIR}/*.cpp
    ${imgui_SOURCE_DIR}/backends/imgui_impl_win32.cpp
    ${imgui_SOURCE_DIR}/backends/imgui_impl_dx11.cpp
)
target_sources(third_party_libs PRIVATE ${IMGUI_SOURCES})

add_library(nexus INTERFACE
    "${GW2HB_HOST_DIR}/nexus/Nexus.h"
)
add_library(mumble INTERFACE
    "${GW2HB_HOST_DIR}/mumble/Mumble.h"
)
add_library(rtapi INTERFACE
    "${GW2HB_HOST_DIR}/rtapi/RTAPI.hpp"
)

target_link_libraries(third_party_libs PRIVATE
    d3d11
    d3dcompiler
    nexus
    mumble
    rtapi
)
target_include_directories(third_party_libs PUBLIC
    "${GW2HB_HOST_DIR}"
    "${GW2HB_HOST_DIR}/common"
)

# The code that is shared with GW2_TraderBox
if(NOT EXISTS "${GW2HB_HOST_DIR}/common/CMakeLists.txt")
    message(FATAL_ERROR "The submodule common is missing, run: git submodule update --init common")
endif()
add_subdirectory("${GW2HB_HOST_DIR}/common" "${CMAKE_BINARY_DIR}/common")
