cmake_minimum_required(VERSION 3.22)
project(quell C)
set(CMAKE_C_STANDARD 11)
set(ROOT ${CMAKE_CURRENT_SOURCE_DIR}/../../../..)
# The software renderer is CPU-bound: ALWAYS optimise, even in Gradle "debug" builds (which default to -O0 = very laggy).
set(CMAKE_C_FLAGS_DEBUG "-O3 -g0")
set(CMAKE_C_FLAGS_RELEASE "-O3")
# core/database.c (SQLite) is intentionally NOT built: the app persists via core/model.c (text file).
set(SRC ${ROOT}/core/queue.c ${ROOT}/core/progress.c ${ROOT}/core/links.c ${ROOT}/core/sessions.c ${ROOT}/core/model.c
        ${ROOT}/ui/gfx.c ${ROOT}/ui/app.c main.c)
add_library(native_app_glue STATIC ${ANDROID_NDK}/sources/android/native_app_glue/android_native_app_glue.c)
target_include_directories(native_app_glue PUBLIC ${ANDROID_NDK}/sources/android/native_app_glue)
add_library(quell SHARED ${SRC})
target_include_directories(quell PRIVATE ${ROOT}/core ${ROOT}/ui)
# QUELL_ABGR: render straight into the window's RGBA_8888 byte order (no per-pixel swizzle).
target_compile_definitions(quell PRIVATE QUELL_ABGR=1)
target_compile_options(quell PRIVATE -O3 -fno-math-errno -fno-trapping-math)
target_link_libraries(quell native_app_glue android log m)
set_target_properties(quell PROPERTIES LINK_FLAGS "-u ANativeActivity_onCreate")
