# Horton Cam Desktop – próbaeszközök (konzolos)
add_executable(vcam-proba vcam-proba.cpp)
target_compile_definitions(vcam-proba PRIVATE UNICODE _UNICODE)
target_compile_options(vcam-proba PRIVATE /W4 /utf-8 /permissive-)
target_link_libraries(vcam-proba PRIVATE mfplat mfsensorgroup ole32 winmm)

# A natív réteg próbája: párosítás QR-kóddal a konzolban, majd telefonkép a virtuális kamerára.
find_library(HCD_QRCODEGEN_LIBRARY qrcodegencpp REQUIRED)
add_executable(hcd-proba hcd-proba.cpp)
target_compile_definitions(hcd-proba PRIVATE UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX)
target_compile_options(hcd-proba PRIVATE /W4 /utf-8 /permissive-)
target_include_directories(hcd-proba PRIVATE "${HCD_DEPS}/include/qrcodegencpp" "${CMAKE_CURRENT_SOURCE_DIR}/../native")
target_link_libraries(hcd-proba PRIVATE hortoncam-desktop "${HCD_QRCODEGEN_LIBRARY}" shell32)
