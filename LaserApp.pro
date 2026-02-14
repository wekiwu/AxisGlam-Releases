# QMake project for Android build
TEMPLATE = app
TARGET = LaserApp
CONFIG += qt thread c++17 warn_on precompile_header

QT += core gui widgets svg svgwidgets network concurrent sql

# Android-specific settings
android {
    ANDROID_PACKAGE_SOURCE_DIR = $$PWD/android
    DEFINES += __ANDROID__
}

# Resource files
RESOURCES += \
    $$PWD/resources.qrc \
    $$PWD/materials.qrc

# Precompiled header (optional)
PRECOMPILED_HEADER = $$PWD/pch.h

# Collect sources and headers recursively
SOURCES = $$files($$PWD/*.cpp, true)
HEADERS = $$files($$PWD/*.h, true)

# Remove build artifacts and test files from the build
for (file, SOURCES) {
    contains(file, "/build-") { SOURCES -= $$file }
    contains(file, "build-") { SOURCES -= $$file }
    contains(file, "/build/") { SOURCES -= $$file }
    contains(file, "/.git/") { SOURCES -= $$file }
    contains(file, "/.venv/") { SOURCES -= $$file }
    contains(file, "/test_") { SOURCES -= $$file }
    contains(file, "/tests/") { SOURCES -= $$file }
    contains(file, "auto_connect_impl.cpp") { SOURCES -= $$file }
    contains(file, "apply_futuristic_theme.cpp") { SOURCES -= $$file }
    contains(file, "zint-src") { SOURCES -= $$file }
}
for (file, HEADERS) {
    contains(file, "/build-") { HEADERS -= $$file }
    contains(file, "build-") { HEADERS -= $$file }
    contains(file, "/build/") { HEADERS -= $$file }
    contains(file, "/.git/") { HEADERS -= $$file }
    contains(file, "/.venv/") { HEADERS -= $$file }
}

# Remove sources that are not part of the CMake build
SOURCES -= \
    $$PWD/auto_connect_impl.cpp \
    $$PWD/apply_futuristic_theme.cpp \
    $$PWD/easyset_import.cpp \
    $$PWD/inspection_diagnostics_compartment.cpp \
    $$PWD/main_window.cpp \
    $$PWD/zint_bridge.cpp \
    $$PWD/tool_compartments_impl.cpp \
    $$PWD/samples/internalpiniongear.cpp \
    $$PWD/build-android-arm64/_deps/zint-src/frontend_qt/main.cpp \
    $$PWD/build-android/_deps/zint-src/frontend_qt/main.cpp \
    $$PWD/build/_deps/zint-src/frontend_qt/main.cpp

# Match CMake Android exclusions for OpenGL-dependent sources
android {
    SOURCES -= \
        $$PWD/gl_3d_preview.cpp \
        $$PWD/gl_3d_preview_window.cpp \
        $$PWD/material_preview_3d.cpp \
        $$PWD/mesh_slicer.cpp
    HEADERS -= \
        $$PWD/gl_3d_preview.h \
        $$PWD/gl_3d_preview_window.h \
        $$PWD/material_preview_3d.h \
        $$PWD/mesh_slicer.h
}

# Include paths
INCLUDEPATH += $$PWD \
    D:/Github/LaserApp/build-android/_deps/clipper2-src/CPP/Clipper2Lib/include \
    D:/Github/LaserApp/build-android/_deps/tinyobjloader-src \
    D:/Github/LaserApp/third_party/qrcodegen
