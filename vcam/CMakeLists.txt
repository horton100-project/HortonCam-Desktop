# Horton Cam Desktop – Windows 11 virtuális kamera (COM DLL, a Frame Server tölti be)
add_library(HortonCamVCam SHARED vcam.h stream.cpp source.cpp activate.cpp shm.cpp hc_vcam_shm.h vcam.def)
target_compile_definitions(HortonCamVCam PRIVATE UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX _WIN32_WINNT=0x0A00 NTDDI_VERSION=0x0A00000B)
target_compile_options(HortonCamVCam PRIVATE /W4 /utf-8 /permissive-)
target_link_libraries(HortonCamVCam PRIVATE mfplat mfuuid runtimeobject advapi32 gdi32)
# Statikus C/C++ futtatókönyvtár: a Frame Server folyamatában ne függjön a VC++ redistributable meglététől.
set_property(TARGET HortonCamVCam PROPERTY MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
