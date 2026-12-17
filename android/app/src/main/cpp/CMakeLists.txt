cmake_minimum_required(VERSION 3.16)
project(HandsUp)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

add_library(native_app_glue STATIC
    ${ANDROID_NDK}/sources/android/native_app_glue/android_native_app_glue.c
)
target_include_directories(native_app_glue PUBLIC
    ${ANDROID_NDK}/sources/android/native_app_glue
)

add_library(main SHARED
    main.cpp
)

target_include_directories(main PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${ANDROID_NDK}/sources/android/native_app_glue
)

target_link_libraries(main PRIVATE
    native_app_glue
    android
    log
    EGL
    GLESv3
    OpenSLES
    z
    m
)

target_compile_options(main PRIVATE
    -fvisibility=hidden
    -fvisibility-inlines-hidden
    -fno-rtti
    -fno-exceptions
    -fstack-protector-strong
    -D_FORTIFY_SOURCE=2
    -ffunction-sections
    -fdata-sections
)

target_link_options(main PRIVATE
    -u ANativeActivity_onCreate
    "-Wl,--version-script=${CMAKE_CURRENT_SOURCE_DIR}/exports.map"
    -Wl,-z,relro,-z,now
    -Wl,-Bsymbolic
    -Wl,--gc-sections
    -Wl,-s
)
