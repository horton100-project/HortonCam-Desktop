# Horton Cam Desktop
cmake_minimum_required(VERSION 3.24)
project(HortonCamDesktop VERSION 0.1.0 LANGUAGES C CXX)
set(CMAKE_C_STANDARD 17)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT WIN32)
  message(FATAL_ERROR "A Windows-os Horton Cam Desktop csak Windowson fordítható")
endif()

# Minden exe/dll egy mappába (így a próbaprogram megtalálja a DLL-eket).
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")
set(CMAKE_LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")

# A mag: a HortonCam-Core repó (git submodule a core mappában); ha nincs letöltve, az OBS-plugin mellette lévő példánya.
if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/core/CMakeLists.txt")
  set(_hcd_core "${CMAKE_CURRENT_SOURCE_DIR}/core")
else()
  set(_hcd_core "${CMAKE_CURRENT_SOURCE_DIR}/../horton-cam/core")
endif()
set(HCD_CORE_DIR "${_hcd_core}" CACHE PATH "A Horton Cam mag mappája")
# Függőségek (FFmpeg, jansson, qrcodegen): az OBS függőségcsomagja.
set(HCD_DEPS "${CMAKE_CURRENT_SOURCE_DIR}/../horton-cam/.deps/obs-deps-2026-10-23-x64" CACHE PATH "obs-deps mappa")
set(HC_MBEDTLS_TARBALL "${CMAKE_CURRENT_SOURCE_DIR}/../horton-cam/.deps/mbedtls-3.6.8.tar.bz2" CACHE FILEPATH "")
if(NOT EXISTS "${HCD_DEPS}/include/libavcodec/avcodec.h")
  message(FATAL_ERROR "Nem találom az obs-deps csomagot: ${HCD_DEPS} (előbb az OBS-plugin build.bat-ját kell futtatni)")
endif()
list(PREPEND CMAKE_PREFIX_PATH "${HCD_DEPS}")

add_subdirectory("${HCD_CORE_DIR}" core)
add_subdirectory(vcam)
add_subdirectory(native)
add_subdirectory(proba)
