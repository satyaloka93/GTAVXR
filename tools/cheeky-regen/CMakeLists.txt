cmake_minimum_required(VERSION 3.21)
project(CheekyRegen LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 17)
set(REGEN_DEPS "" CACHE PATH "Extracted ONNX Runtime and DirectML packages")
set(ort "${REGEN_DEPS}/ort/runtimes/win-x64/native")
set(dml "${REGEN_DEPS}/dml/bin/x64-win")
add_library(CheekyRegen SHARED regen.cpp)
target_include_directories(CheekyRegen PRIVATE
    "${REGEN_DEPS}/ort/build/native/include" "${REGEN_DEPS}/dml/include")
target_compile_definitions(CheekyRegen PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX)
target_link_libraries(CheekyRegen PRIVATE d3d12 d3dcompiler
    "${ort}/onnxruntime.lib" "${dml}/DirectML.lib")
foreach(lib IN ITEMS "${ort}/onnxruntime.dll" "${ort}/onnxruntime_providers_shared.dll" "${dml}/DirectML.dll")
    add_custom_command(TARGET CheekyRegen POST_BUILD COMMAND "${CMAKE_COMMAND}"
        -E copy_if_different "${lib}" "$<TARGET_FILE_DIR:CheekyRegen>")
endforeach()
add_executable(regen_probe probe.cpp)
target_compile_definitions(regen_probe PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX)
target_link_libraries(regen_probe PRIVATE CheekyRegen d3d11 d3d12 dxgi)
