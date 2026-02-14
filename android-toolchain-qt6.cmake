# Android NDK Toolchain with Qt6 Support

# IMPORTANT: Set Android ABI BEFORE including the NDK toolchain
# This ensures the NDK toolchain doesn't default to armeabi-v7a
if(NOT CMAKE_ANDROID_ARCH_ABI)
    set(CMAKE_ANDROID_ARCH_ABI "arm64-v8a" CACHE STRING "Android ABI" FORCE)
endif()

if(NOT ANDROID_ABI)
    set(ANDROID_ABI "arm64-v8a" CACHE STRING "Android ABI (NDK variable)" FORCE)
endif()

# Include the standard NDK toolchain
include("C:\\Android\\android-ndk-r26c\\build\\cmake\\android.toolchain.cmake")

# Map ABI to Qt directory (only arm64-v8a is available in this installation)
set(_ANDROID_ABI_TO_QT_DIR "arm64-v8a:android_arm64_v8a")
string(REPLACE ":" ";" _ANDROID_ABI_MAP "${_ANDROID_ABI_TO_QT_DIR}")

# Find the Qt dir matching our ABI
set(_QT_ANDROID_DIR "")
foreach(_pair ${_ANDROID_ABI_MAP})
    string(REPLACE ":" ";" _pair_list "${_pair}")
    list(GET _pair_list 0 _abi)
    list(GET _pair_list 1 _qt_dir)
    if("${CMAKE_ANDROID_ARCH_ABI}" STREQUAL "${_abi}")
        set(_QT_ANDROID_DIR "${_qt_dir}")
        break()
    endif()
endforeach()

if(NOT _QT_ANDROID_DIR)
    message(FATAL_ERROR "Qt6 for Android is only available for arm64-v8a. CMAKE_ANDROID_ARCH_ABI is set to ${CMAKE_ANDROID_ARCH_ABI}")
endif()

# Set Qt-specific paths AFTER the NDK toolchain
# This overrides any restrictive search paths set by the NDK toolchain
set(CMAKE_PREFIX_PATH "C:/Qt/6.10.2/${_QT_ANDROID_DIR}/lib/cmake" CACHE PATH "Qt6 cmake path" FORCE)
set(Qt6_DIR "C:/Qt/6.10.2/${_QT_ANDROID_DIR}/lib/cmake/Qt6" CACHE PATH "Qt6 directory" FORCE)

# Allow finding packages outside the NDK sysroot
set(CMAKE_FIND_ROOT_PATH_MODE_PACKAGE BOTH CACHE STRING "Allow finding packages" FORCE)
set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY BOTH CACHE STRING "Allow finding libraries" FORCE)
set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE BOTH CACHE STRING "Allow finding includes" FORCE)

# Mark that Qt6 is available
set(Qt6_FOUND TRUE CACHE BOOL "Qt6 available" FORCE)
