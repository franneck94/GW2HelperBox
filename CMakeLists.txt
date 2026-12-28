cmake_minimum_required(VERSION 3.20)
project(GW2HB_Addon)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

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

FetchContent_Declare(
    nlohmann_json
    GIT_REPOSITORY https://github.com/nlohmann/json.git
    GIT_SHALLOW TRUE)
FetchContent_MakeAvailable(nlohmann_json)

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

add_library(httpclient STATIC
    "httpclient/httpclient.h"
    "httpclient/httpclient.cpp"
)

add_library(nexus INTERFACE
    "nexus/Nexus.h"
)
add_library(mumble INTERFACE
    "mumble/Mumble.h"
)
add_library(rtapi INTERFACE
    "rtapi/RTAPI.hpp"
)

target_link_libraries(third_party_libs PRIVATE
    d3d11
    d3dcompiler
    nexus
    mumble
    rtapi
    httpclient
    nlohmann_json::nlohmann_json
)
target_include_directories(third_party_libs PUBLIC
    "."
)

include(cmake/CardPictures.cmake)

set(FIRST_PARTY_SOURCES
    "src/Shared.cpp"
    "src/Settings.cpp"
    "src/SquadNotes.cpp"
    "src/SquadNotesSync.cpp"
    "src/FileDialog.cpp"
    "src/Render.cpp"
    "src/RenderUI.cpp"
    "src/Theme.cpp"
    "src/Data.cpp"
    "src/KeyboardCapture.cpp"
    "src/ItemPrices.cpp"
    "src/Conversions.cpp"
    "src/Professions.cpp"
    "src/Icons.cpp"
    "src/Popup.cpp"
    "src/Fashion.cpp"
    "src/SkinPictures.cpp"
    "src/OutfitCard.cpp"
    "src/BossWheel.cpp"
    "src/SquadRoles.cpp"
    "src/Wheel.cpp"
    "src/KillProof.cpp"
    "src/Wingman.cpp"
    "src/WingmanTab.cpp"
    "src/WingmanContent.cpp"
    "src/WingmanCards.cpp"
    "src/WingmanDeck.cpp"
    "src/WingmanLogs.cpp"
    "src/Picture.cpp"
    "src/RaiderCard.cpp"
    "src/BossPictures.cpp"
    "src/BossCards.cpp"
    "src/BossCutouts.cpp"
    "src/CardPictures.cpp"
    "src/GearDoctor.cpp"
    "src/Trading.cpp"
    "src/TradeHistory.cpp"
)

# The private version and the public one are both built, each from its own objects.
foreach(library IN ITEMS first_party_libs first_party_libs_public)
    add_library(${library} STATIC ${FIRST_PARTY_SOURCES})
    target_include_directories(${library} PUBLIC
        "src"
        "resources"
        "${CARD_PICTURE_OUTPUT}"
    )
    target_link_libraries(${library} PRIVATE
        third_party_libs
        bcrypt
        gdiplus
        shlwapi
    )
endforeach()

# For the version that everybody can download, code for it is inside an #ifdef PUBLIC_COMPILE.
# - Without the tabs Prices, Orders, Calculators, and Squad Notes, and without their settings and popups
# - No external programs are downloaded or started, so there is no forge script, no auto clicker, and no price server.
# - No players of the squad are saved, and GW2_RE is not used.
# It is written to bin/public/GW2HelperBoxPublic.dll. Both versions are copied to the addons directory of the game,
# it has its own entry, src/entry_public.cpp, with another addon signature and settings folder.
target_compile_definitions(first_party_libs_public PUBLIC PUBLIC_COMPILE)

# Private submodule, never used in the public version, for the "Add Blocked Players" button and the Memory Reader tab, everything else works without it.
# GW2HB_WITH_GW2_RE is only defined if it is there, GW2HB_WITH_MEMORY_READER also only in debug builds.
# All code that needs it is inside an #ifdef.
option(GW2HB_USE_GW2_RE "Use the private GW2_RE submodule if it is there" ON)
if(NOT GW2HB_USE_GW2_RE)
    message(STATUS "GW2_RE is not used, there is no block list import and no Memory Reader tab")
elseif(EXISTS "${CMAKE_SOURCE_DIR}/GW2_RE/CMakeLists.txt" AND EXISTS "${CMAKE_SOURCE_DIR}/GW2_RE/scanner/CMakeLists.txt")
    message(STATUS "GW2_RE found, private builds have the block list import and debug builds the Memory Reader tab")
    set(GW2_RE_UI_LIBRARIES third_party_libs)
    add_subdirectory(GW2_RE)
    target_compile_definitions(first_party_libs PRIVATE
        GW2HB_WITH_GW2_RE
        $<$<CONFIG:Debug>:GW2HB_WITH_MEMORY_READER>
    )
    target_link_libraries(first_party_libs PRIVATE
        gw2_re_ui
    )
else()
    message(STATUS "GW2_RE not found or incomplete, there is no block list import and no Memory Reader tab. With access to it, run: git submodule update --init --recursive --checkout GW2_RE")
endif()

add_executable(GW2HB_App
    "src/main.cpp"
)
target_sources(GW2HB_App PRIVATE "${CARD_PICTURE_OUTPUT}/CardPictures.rc")
target_link_libraries(GW2HB_App PRIVATE
    third_party_libs
    first_party_libs
)

add_library(GW2HB SHARED
    "src/entry.cpp"
)
target_link_libraries(GW2HB PRIVATE
    third_party_libs
    first_party_libs
)
target_sources(GW2HB PRIVATE "${CARD_PICTURE_OUTPUT}/CardPictures.rc")
set_target_properties(GW2HB PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${CMAKE_SOURCE_DIR}/bin/debug"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${CMAKE_SOURCE_DIR}/bin/release"
)

add_library(GW2HBPublic SHARED
    "src/entry_public.cpp"
)
target_link_libraries(GW2HBPublic PRIVATE
    third_party_libs
    first_party_libs_public
)
target_sources(GW2HBPublic PRIVATE "${CARD_PICTURE_OUTPUT}/CardPictures.rc")
set_target_properties(GW2HBPublic PROPERTIES
    OUTPUT_NAME "GW2HelperBoxPublic"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${CMAKE_SOURCE_DIR}/bin/public_debug"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${CMAKE_SOURCE_DIR}/bin/public"
)

add_custom_command(TARGET GW2HB POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "${CMAKE_SOURCE_DIR}/scripts/merge_squad_notes.ps1"
        "${CMAKE_SOURCE_DIR}/bin/$<LOWER_CASE:$<CONFIG>>/merge_squad_notes.ps1"
    COMMENT "Copying merge_squad_notes.ps1 to bin/$<LOWER_CASE:$<CONFIG>>"
)
add_custom_command(TARGET GW2HB POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory
        "${CMAKE_SOURCE_DIR}/bin/$<CONFIG>"
        ${GW2_INSTALL_PATH}/addons
    COMMENT "Copying $<CONFIG> files to GW2 addons directory"
)
add_custom_command(TARGET GW2HBPublic POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "$<TARGET_FILE:GW2HBPublic>"
        "${GW2_INSTALL_PATH}/addons"
    COMMENT "Copying the public DLL to GW2 addons directory"
)
if(IS_DIRECTORY "${GW2_SECOND_INSTALL_PATH}/addons")
    add_custom_command(TARGET GW2HB POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_directory
            "${CMAKE_SOURCE_DIR}/bin/$<CONFIG>"
            "${GW2_SECOND_INSTALL_PATH}/addons"
        COMMENT "Copying $<CONFIG> files to the second GW2 addons directory"
    )
    add_custom_command(TARGET GW2HBPublic POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "$<TARGET_FILE:GW2HBPublic>"
            "${GW2_SECOND_INSTALL_PATH}/addons"
        COMMENT "Copying the public DLL to the second GW2 addons directory"
    )
endif()
