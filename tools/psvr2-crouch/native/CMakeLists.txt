cmake_minimum_required(VERSION 3.25)
project(GtavxrBikePose105 LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
add_library(GtavxrBikePose105 SHARED bike_pose_105.cpp)
include(CTest)
if(BUILD_TESTING)
    add_executable(mounted_pose_test ../tests/mounted_pose_test.cpp)
    add_test(NAME mounted_pose COMMAND mounted_pose_test)
    add_library(hand_interop_probe SHARED ../tests/hand_interop_probe.cpp)
    set_target_properties(hand_interop_probe PROPERTIES OUTPUT_NAME GtavxrBikePose105
        RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/interop"
        ARCHIVE_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/interop")
endif()
