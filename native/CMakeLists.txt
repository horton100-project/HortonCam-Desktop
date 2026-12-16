# Horton Cam Desktop – natív réteg (DLL a C# felületnek)
add_library(hortoncam-desktop SHARED hcd.h hcd-internal.h hcd.c hcd-status-win.c hcd-vcam.cpp)
target_compile_definitions(
  hortoncam-desktop
  PRIVATE
    HCD_VERSION="${PROJECT_VERSION}"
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
# A mag (és a saját mbedTLS) fejlécei előzzék meg az obs-deps-ben lévő régebbi mbedTLS-t.
target_include_directories(
  hortoncam-desktop
  BEFORE
  PRIVATE "$<TARGET_PROPERTY:hortoncam-core,INTERFACE_INCLUDE_DIRECTORIES>"
)
target_include_directories(hortoncam-desktop PRIVATE "${HC_FFMPEG_INCLUDE_DIR}")
target_link_libraries(
  hortoncam-desktop
  PRIVATE hortoncam-core "${HCD_SWSCALE_LIBRARY}" mfplat mfsensorgroup ole32 gdi32 user32
)

# A futáshoz kellő FFmpeg-DLL-ek a kimeneti mappába.
set(_hcd_dlls avcodec-62.dll avutil-60.dll swscale-9.dll swresample-6.dll libx264-164.dll zlib.dll)
foreach(_d IN LISTS _hcd_dlls)
  if(EXISTS "${HCD_DEPS}/bin/${_d}")
    add_custom_command(
      TARGET hortoncam-desktop
      POST_BUILD
      COMMAND "${CMAKE_COMMAND}" -E copy_if_different "${HCD_DEPS}/bin/${_d}" "$<TARGET_FILE_DIR:hortoncam-desktop>"
    )
  endif()
endforeach()
