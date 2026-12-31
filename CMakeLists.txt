cmake_minimum_required(VERSION 3.20)
project(GW2HB_Addon)

# also used by the plugin repositories when they are built on their own
include(cmake/Dependencies.cmake)

include(cmake/CardPictures.cmake)

set(FIRST_PARTY_SOURCES
    "src/Globals.cpp"
    "src/Settings.cpp"
    "src/Squad.cpp"
    "src/Render.cpp"
    "src/Fashion.cpp"
    "src/SkinPictures.cpp"
    "src/OutfitCard.cpp"
    "src/BossWheel.cpp"
    "src/SquadRoles.cpp"
    "src/TierList.cpp"
    "src/FightTimer.cpp"
    "src/Replayer.cpp"
    "src/AccountUnlocks.cpp"
    "src/SessionCard.cpp"
    "src/Wheel.cpp"
    "src/KillProof.cpp"
    "src/Wingman.cpp"
    "src/WingmanTab.cpp"
    "src/WingmanContent.cpp"
    "src/WingmanCards.cpp"
    "src/WingmanDeck.cpp"
    "src/WingmanLogs.cpp"
    "src/LogPopup.cpp"
    "src/Picture.cpp"
    "src/RaiderCard.cpp"
    "src/BossPictures.cpp"
    "src/BossCards.cpp"
    "src/BossCutouts.cpp"
    "src/CardPictures.cpp"
    "src/GearDoctor.cpp"
    "src/PluginHost.cpp"
)

add_library(first_party_libs STATIC ${FIRST_PARTY_SOURCES})
target_include_directories(first_party_libs PUBLIC
    "src"
    "resources"
    "${CARD_PICTURE_OUTPUT}"
)
target_link_libraries(first_party_libs PUBLIC addon_common)
target_link_libraries(first_party_libs PRIVATE
    third_party_libs
    bcrypt
    gdiplus
    shlwapi
)

# Checks the detection of fights, build and run the target fight_tracker_tests.
add_executable(fight_tracker_tests EXCLUDE_FROM_ALL "tests/fight_tracker_test.cpp")
target_include_directories(fight_tracker_tests PRIVATE "src")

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

# Optional script outside of this repository, which builds the plugins before the addon
set(GW2HB_PLUGIN_SCRIPT "${CMAKE_SOURCE_DIR}/../build_gw2hb_plugins.bat" CACHE FILEPATH "Script that builds the plugins")
if(EXISTS "${GW2HB_PLUGIN_SCRIPT}")
    file(TO_NATIVE_PATH "${GW2HB_PLUGIN_SCRIPT}" PLUGIN_SCRIPT_NATIVE)
    add_custom_target(GW2HB_Plugins COMMAND cmd /c "${PLUGIN_SCRIPT_NATIVE}" $<CONFIG> VERBATIM)
    add_dependencies(GW2HB GW2HB_Plugins)
endif()

add_custom_command(TARGET GW2HB POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory
        "${CMAKE_SOURCE_DIR}/bin/$<CONFIG>"
        ${GW2_INSTALL_PATH}/addons
    COMMENT "Copying $<CONFIG> files to GW2 addons directory"
)
if(IS_DIRECTORY "${GW2_SECOND_INSTALL_PATH}/addons")
    add_custom_command(TARGET GW2HB POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_directory
            "${CMAKE_SOURCE_DIR}/bin/$<CONFIG>"
            "${GW2_SECOND_INSTALL_PATH}/addons"
        COMMENT "Copying $<CONFIG> files to the second GW2 addons directory"
    )
endif()
