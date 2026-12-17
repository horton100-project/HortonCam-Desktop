# Horton Cam Desktop – natív réteg (Windowson DLL, Linuxon .so a C# felületnek)
if(WIN32)
  add_library(
    hortoncam-desktop
    SHARED
    hcd.h
    hcd-port.h
    hcd.c
    hcd-out-win.c
    hcd-status-win.c
    hcd-vcam.cpp
  )
  target_compile_definitions(
    hortoncam-desktop
    PRIVATE
      HCD_VERSION="${HCD_VERSION_STR}"
      WIN32_LEAN_AND_MEAN
      NOMINMAX
      UNICODE
      _UNICODE
      _WIN32_WINNT=0x0A00
      NTDDI_VERSION=0x0A00000B
      _CRT_SECURE_NO_WARNINGS
  )
  target_compile_options(hortoncam-desktop PRIVATE /W4 /utf-8 $<$<COMPILE_LANGUAGE:CXX>:/permissive->)
  find_library(HCD_SWSCALE_LIBRARY swscale REQUIRED)
  target_include_directories(hortoncam-desktop PRIVATE "${HC_FFMPEG_INCLUDE_DIR}")
  target_link_libraries(
    hortoncam-desktop
    PRIVATE hortoncam-core "${HCD_SWSCALE_LIBRARY}" mfplat mfsensorgroup ole32 gdi32 user32
  )
else()
  # Linux: v4l2loopback a virtuális kamerákhoz, cairo az állapotképekhez, a rendszer FFmpeg-je.
  find_package(PkgConfig REQUIRED)
  pkg_check_modules(HCD_LNX REQUIRED IMPORTED_TARGET libswscale libavutil cairo)
  add_library(
    hortoncam-desktop
    SHARED
    hcd.h
    hcd-port.h
    hcd.c
    hcd-out-v4l2.c
    hcd-status-cairo.c
    hcd-vcam-linux.c
  )
  target_compile_definitions(hortoncam-desktop PRIVATE HCD_VERSION="${HCD_VERSION_STR}" _GNU_SOURCE)
  target_compile_options(hortoncam-desktop PRIVATE -Wall -Wextra -fvisibility=hidden -fstack-protector-strong)
  target_link_options(hortoncam-desktop PRIVATE -Wl,-z,relro,-z,now -Wl,--no-undefined -Wl,--exclude-libs,ALL)
  target_link_libraries(hortoncam-desktop PRIVATE hortoncam-core PkgConfig::HCD_LNX)
  set_target_properties(hortoncam-desktop PROPERTIES C_VISIBILITY_PRESET hidden POSITION_INDEPENDENT_CODE ON)
endif()
# A mag (és a saját mbedTLS) fejlécei előzzék meg a rendszerben / obs-deps-ben lévő régebbi mbedTLS-t.
target_include_directories(
  hortoncam-desktop
  BEFORE
  PRIVATE "$<TARGET_PROPERTY:hortoncam-core,INTERFACE_INCLUDE_DIRECTORIES>"
)

# A futáshoz kellő FFmpeg-DLL-ek a kimeneti mappába.
set(_hcd_dlls avcodec-62.dll avutil-60.dll swscale-9.dll swresample-6.dll libx264-164.dll zlib.dll)
foreach(_d IN LISTS _hcd_dlls)
  if(NOT WIN32)
    break()
  endif()
  if(EXISTS "${HCD_DEPS}/bin/${_d}")
    add_custom_command(
      TARGET hortoncam-desktop
      POST_BUILD
      COMMAND "${CMAKE_COMMAND}" -E copy_if_different "${HCD_DEPS}/bin/${_d}" "$<TARGET_FILE_DIR:hortoncam-desktop>"
    )
  endif()
endforeach()
