cmake_minimum_required(VERSION 3.25)
project(gtavxr_runtime_bridge LANGUAGES CXX)

# Static CRT, like the shipped bridge: no Visual C++ redistributable dependency.
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

find_path(OPENXR_INCLUDE_DIR NAMES openxr/openxr.h REQUIRED)

add_library(gtavxr_native_openxr SHARED bridge.cpp bridge.def bike_audio.cpp)
target_compile_features(gtavxr_native_openxr PRIVATE cxx_std_20)
target_compile_options(gtavxr_native_openxr PRIVATE /utf-8 /W4 /EHsc)
target_compile_definitions(gtavxr_native_openxr PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX)
target_include_directories(gtavxr_native_openxr PRIVATE "${OPENXR_INCLUDE_DIR}")
target_link_libraries(gtavxr_native_openxr PRIVATE d3d11 dxgi gdi32 user32 mmdevapi ole32)

add_library(gtavxr_ngx_forwarder SHARED nr_forwarder.cpp)
set_target_properties(gtavxr_ngx_forwarder PROPERTIES OUTPUT_NAME "nvngx.dll_gtavxr")
target_compile_options(gtavxr_ngx_forwarder PRIVATE /W4 /EHsc)
target_compile_definitions(gtavxr_ngx_forwarder PRIVATE NOMINMAX)
target_link_libraries(gtavxr_ngx_forwarder PRIVATE user32 advapi32)

# Gaze/menu shim for CheekyFoveatedDLSS (cheeky_gaze_shim.cpp): installed as <game>\CheekyFoveatedDLSS\CheekyOpenXRLayer.dll.
add_library(gtavxr_cheeky_gaze_shim SHARED cheeky_gaze_shim.cpp)
set_target_properties(gtavxr_cheeky_gaze_shim PROPERTIES OUTPUT_NAME "CheekyOpenXRLayer")
target_compile_features(gtavxr_cheeky_gaze_shim PRIVATE cxx_std_20)
target_compile_options(gtavxr_cheeky_gaze_shim PRIVATE /W4 /EHsc)
target_compile_definitions(gtavxr_cheeky_gaze_shim PRIVATE NOMINMAX)

add_executable(bike_vehicle_aim_test EXCLUDE_FROM_ALL tests/bike_vehicle_aim_test.cpp bike_audio.cpp)
target_compile_features(bike_vehicle_aim_test PRIVATE cxx_std_20)
target_compile_definitions(bike_vehicle_aim_test PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX)
target_include_directories(bike_vehicle_aim_test PRIVATE "${OPENXR_INCLUDE_DIR}")
target_link_libraries(bike_vehicle_aim_test PRIVATE d3d11 dxgi gdi32 user32 mmdevapi ole32)

add_executable(bike_audio_test EXCLUDE_FROM_ALL tests/bike_audio_test.cpp bike_audio.cpp)
target_compile_features(bike_audio_test PRIVATE cxx_std_20)
target_compile_definitions(bike_audio_test PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX)
target_link_libraries(bike_audio_test PRIVATE mmdevapi ole32)

add_executable(final_world_picture_test EXCLUDE_FROM_ALL tests/final_world_picture_test.cpp bike_audio.cpp)
target_compile_features(final_world_picture_test PRIVATE cxx_std_20)
target_compile_definitions(final_world_picture_test PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX)
target_include_directories(final_world_picture_test PRIVATE "${OPENXR_INCLUDE_DIR}")
target_link_libraries(final_world_picture_test PRIVATE d3d11 dxgi gdi32 user32 mmdevapi ole32)

# Never put the software test double beside the production forwarders.
add_library(stereo_batch_copy SHARED EXCLUDE_FROM_ALL tests/stereo_batch_copy.cpp)
set_target_properties(stereo_batch_copy PROPERTIES OUTPUT_NAME "nvngx.dll_gtavxr_sr"
  RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/test-only")
add_executable(stereo_batch_test EXCLUDE_FROM_ALL tests/stereo_batch_test.cpp bike_audio.cpp)
target_compile_features(stereo_batch_test PRIVATE cxx_std_20)
target_compile_definitions(stereo_batch_test PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX)
target_include_directories(stereo_batch_test PRIVATE "${OPENXR_INCLUDE_DIR}")
target_link_libraries(stereo_batch_test PRIVATE d3d11 dxgi gdi32 user32 mmdevapi ole32)
add_dependencies(stereo_batch_test stereo_batch_copy)
