# Horton Cam Desktop
cmake_minimum_required(VERSION 3.24)
project(HortonCamDesktop VERSION 0.1.0 LANGUAGES C CXX)
set(CMAKE_C_STANDARD 17)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# A program verziója (a naplóban is ez látszik): alapból az app csproj-ából, a kiadáskor a build-scriptek adják át.
file(STRINGS "${CMAKE_CURRENT_SOURCE_DIR}/app/HortonCamDesktop.csproj" _hcd_ver_line REGEX "<Version>")
string(REGEX REPLACE ".*<Version>([^<]+)</Version>.*" "\\1" _hcd_ver_default "${_hcd_ver_line}")
if(NOT HCD_VERSION_STR)
  set(HCD_VERSION_STR "${_hcd_ver_default}")
endif()
if(NOT HCD_VERSION_STR MATCHES "^[0-9]+\\.[0-9]+\\.[0-9]+(-[0-9A-Za-z.]+)?$")
  message(FATAL_ERROR "Érvénytelen verzió: '${HCD_VERSION_STR}'")
endif()
if(NOT WIN32 AND NOT CMAKE_SYSTEM_NAME STREQUAL "Linux")
  message(FATAL_ERROR "A Horton Cam Desktop egyelőre Windowson és Linuxon fordítható")
endif()

# Minden exe/dll egy mappába (így a próbaprogram megtalálja a DLL-eket).
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")
set(CMAKE_LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")

# A mag: a HortonCam-Core repó (git submodule a core mappában: git clone --recursive).
set(HCD_CORE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/core" CACHE PATH "A Horton Cam mag mappája")
if(NOT EXISTS "${HCD_CORE_DIR}/CMakeLists.txt")
  message(FATAL_ERROR "Hiányzik a mag (core): git clone --recursive kell, vagy: git submodule update --init")
endif()

if(WIN32)
  # Függőségek (FFmpeg, jansson, qrcodegen): az OBS hivatalos, előre lefordított csomagja (obs-deps), ellenőrzött
  # SHA-256-tal. Első fordításkor letöltődik a .deps mappába (kb. 67 MB), utána onnan. (Az Mbed TLS-t a mag tölti le.)
  set(HCD_DEPS_VERSION "2026-10-23")
  set(HCD_DEPS_SHA256 "7508972a867a0ef68c26cd8bdba61fd999edd0a92fa9eb9585774de9bf51bfbe")
  set(HCD_DEPS_DIR "${CMAKE_CURRENT_SOURCE_DIR}/.deps/obs-deps-${HCD_DEPS_VERSION}-x64" CACHE PATH "obs-deps mappa")
  if(NOT EXISTS "${HCD_DEPS_DIR}/include/libavcodec/avcodec.h")
    set(_zip "${CMAKE_CURRENT_SOURCE_DIR}/.deps/windows-deps-${HCD_DEPS_VERSION}-x64.zip")
    if(EXISTS "${_zip}")
      file(SHA256 "${_zip}" _have)
      if(NOT _have STREQUAL HCD_DEPS_SHA256)
        file(REMOVE "${_zip}")
      endif()
    endif()
    if(NOT EXISTS "${_zip}")
      message(STATUS "obs-deps ${HCD_DEPS_VERSION} letöltése...")
      file(
        DOWNLOAD
        "https://github.com/obsproject/obs-deps/releases/download/${HCD_DEPS_VERSION}/windows-deps-${HCD_DEPS_VERSION}-x64.zip"
        "${_zip}"
        EXPECTED_HASH SHA256=${HCD_DEPS_SHA256}
        STATUS _st
        TLS_VERIFY ON
      )
      list(GET _st 0 _code)
      if(NOT _code EQUAL 0)
        file(REMOVE "${_zip}")
        message(FATAL_ERROR "Az obs-deps letöltése nem sikerült: ${_st}")
      endif()
    endif()
    file(ARCHIVE_EXTRACT INPUT "${_zip}" DESTINATION "${HCD_DEPS_DIR}")
    if(NOT EXISTS "${HCD_DEPS_DIR}/include/libavcodec/avcodec.h")
      message(FATAL_ERROR "Az obs-deps csomag nem a várt szerkezetű: ${HCD_DEPS_DIR}")
    endif()
  endif()
  set(HCD_DEPS "${HCD_DEPS_DIR}")
  list(PREPEND CMAKE_PREFIX_PATH "${HCD_DEPS}")
else()
  # Linux: a disztribúció csomagjai (libavcodec-dev, libswscale-dev, libjansson-dev, libcairo2-dev, libavahi-client-dev).
  # A mag a saját Mbed TLS-ét maga tölti le.
endif()

add_subdirectory("${HCD_CORE_DIR}" core)
add_subdirectory(native)
if(WIN32)
  add_subdirectory(vcam)
  add_subdirectory(proba)
endif()
