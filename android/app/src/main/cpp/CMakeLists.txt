# The game as the library the Android app loads: the engine's SDL frontend with its entry point, and what the app hands it.
cmake_minimum_required(VERSION 3.25)
project(XenogearsDS LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

set(ENGINE "${CMAKE_CURRENT_SOURCE_DIR}/../../../../../engine/Source/WeltallSdl")
add_subdirectory("${ENGINE}" "${CMAKE_CURRENT_BINARY_DIR}/engine" EXCLUDE_FROM_ALL)

add_library(main SHARED "${ENGINE}/Private/Main.cpp" "${CMAKE_CURRENT_SOURCE_DIR}/GivenDiscs.cpp")
target_link_libraries(main PRIVATE WeltallSdlFrontend)
# Pages of 16 KiB, which newer devices have, and no symbol left to be found missing as the game starts.
target_link_options(main PRIVATE "-Wl,-z,max-page-size=16384" "-Wl,--no-undefined" "-Wl,--gc-sections")

# The licences the frontend gathers of what is linked in, where the app's build takes them from (app/build.gradle).
if(NOTICES_FOLDER)
	set(NOTICES "${CMAKE_CURRENT_BINARY_DIR}/engine/NOTICES.txt")
	add_custom_command(OUTPUT "${NOTICES_FOLDER}/NOTICES.txt" DEPENDS "${NOTICES}" VERBATIM
		COMMAND "${CMAKE_COMMAND}" -E make_directory "${NOTICES_FOLDER}"
		COMMAND "${CMAKE_COMMAND}" -E copy "${NOTICES}" "${NOTICES_FOLDER}/NOTICES.txt")
	add_custom_target(notices DEPENDS "${NOTICES_FOLDER}/NOTICES.txt")
	add_dependencies(main notices)
endif()
