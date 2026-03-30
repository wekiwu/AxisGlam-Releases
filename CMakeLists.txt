cmake_minimum_required(VERSION 3.21)

project(LaserApp LANGUAGES C CXX)

# Detect Qt for WebAssembly / Emscripten toolchain early so feature toggles
# can safely use this value throughout the file.
set(_WASM_BUILD FALSE)
if(CMAKE_SYSTEM_NAME STREQUAL "Emscripten" OR EMSCRIPTEN)
    set(_WASM_BUILD TRUE)
    message(STATUS "Configuring for WebAssembly (Emscripten)")
endif()

# Force MSVC Qt6 path to avoid MinGW/MSYS2 Qt linkage issues.
# If an MSVC build directory accidentally picks up an MSYS/MinGW Qt6_DIR from cache,
# AUTOUIC (uic.exe) will fail or produce incompatible artifacts.
if(MSVC AND NOT ANDROID)
    set(_laserapp_default_qt6_dir "C:/Qt/6.10.2/msvc2022_64/lib/cmake/Qt6")
    set(_laserapp_default_qt_prefix "C:/Qt/6.10.2/msvc2022_64")
    if(NOT Qt6_DIR OR Qt6_DIR MATCHES "msys64" OR Qt6_DIR MATCHES "mingw")
        set(Qt6_DIR "${_laserapp_default_qt6_dir}" CACHE PATH "Qt6 CMake directory" FORCE)
    endif()

    # If tool packages were cached from an MSYS/MinGW Qt, force them back to the MSVC Qt install.
    foreach(_qt_tool_var IN ITEMS Qt6CoreTools_DIR Qt6GuiTools_DIR Qt6WidgetsTools_DIR)
        if(DEFINED ${_qt_tool_var} AND (${_qt_tool_var} MATCHES "msys64" OR ${_qt_tool_var} MATCHES "mingw"))
            string(REPLACE "_DIR" "" _qt_tool_pkg "${_qt_tool_var}")
            set(${_qt_tool_var} "${_laserapp_default_qt_prefix}/lib/cmake/${_qt_tool_pkg}" CACHE PATH "Qt tool package directory" FORCE)
        endif()
    endforeach()

    # Prevent MSVC builds from accidentally picking up MSYS/MinGW Vulkan headers/tools.
    # This can happen if a build directory was configured with the MSYS CMake or if cache vars
    # were contaminated, and it breaks compilation by mixing CRT headers.
    foreach(_vulkan_var IN ITEMS Vulkan_INCLUDE_DIR Vulkan_LIBRARY Vulkan_GLSLC_EXECUTABLE Vulkan_GLSLANG_VALIDATOR_EXECUTABLE)
        if(DEFINED ${_vulkan_var} AND (${_vulkan_var} MATCHES "msys64" OR ${_vulkan_var} MATCHES "mingw"))
            message(WARNING "Sanitizing ${_vulkan_var}='${${_vulkan_var}}' (MSYS/MinGW path) for MSVC build")
            if(_vulkan_var STREQUAL "Vulkan_INCLUDE_DIR")
                set(${_vulkan_var} "" CACHE PATH "" FORCE)
            else()
                set(${_vulkan_var} "" CACHE FILEPATH "" FORCE)
            endif()
        endif()
    endforeach()

    # Make CMake's find_* logic ignore MSYS/MinGW paths in MSVC builds.
    # (Does not affect manually-added include dirs, only discovery.)
    list(APPEND CMAKE_IGNORE_PATH
        "C:/msys64/mingw64/include"
        "C:/msys64/mingw64/lib"
        "C:/msys64/mingw64/bin"
    )
    list(REMOVE_DUPLICATES CMAKE_IGNORE_PATH)
    set(CMAKE_IGNORE_PATH "${CMAKE_IGNORE_PATH}" CACHE STRING "" FORCE)
endif()

# Work around sporadic AutoMoc failures on some Windows/MinGW setups where
# generating compiler predefines via the C++ compiler returns a non-zero exit
# code (breaks moc_predefs.h generation).
set(CMAKE_AUTOMOC_COMPILER_PREDEFINES OFF)

# On Android, pass __ANDROID__ to MOC so it respects #if !defined(__ANDROID__) guards
if(ANDROID)
    set(CMAKE_AUTOMOC_MOC_OPTIONS "-D__ANDROID__")
endif()

# Ensure Qt resource files (.qrc) are compiled into the executable.
set(CMAKE_AUTORCC ON)

# Helps IDEs (VS Code IntelliSense, clangd, etc.) discover the exact compiler flags
# and include paths (especially important for Qt and generated headers).
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Enable precompiled headers to reduce build time
set(CMAKE_PCH_INSTANTIATE_TEMPLATES ON)

# Add Release build optimizations if not explicitly set
if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Choose the type of build." FORCE)
endif()

# Add optimizations for non-Debug configs.
# MSVC Debug uses /RTC1 by default, which is incompatible with /O2.
if(MSVC)
    add_compile_options(/FS)  # Use shared PDB file to avoid concurrency issues
    add_compile_options($<$<OR:$<CONFIG:Release>,$<CONFIG:RelWithDebInfo>,$<CONFIG:MinSizeRel>>:/O2>)
    # Generate PDB even for Release so crash dumps can resolve symbols.
    add_compile_options($<$<CONFIG:Release>:/Zi>)
    add_link_options($<$<CONFIG:Release>:/DEBUG> $<$<CONFIG:Release>:/OPT:REF> $<$<CONFIG:Release>:/OPT:ICF>)
else()
    add_compile_options($<$<OR:$<CONFIG:Release>,$<CONFIG:RelWithDebInfo>,$<CONFIG:MinSizeRel>>:-O3>)
    # Don't use -march=native for cross-compilation targets like Android/iOS/WASM
    if(NOT ANDROID AND NOT (CMAKE_SYSTEM_NAME STREQUAL "iOS" OR IOS) AND NOT _WASM_BUILD)
        add_compile_options($<$<OR:$<CONFIG:Release>,$<CONFIG:RelWithDebInfo>,$<CONFIG:MinSizeRel>>:-march=native>)
    endif()
endif()

include(FetchContent)

# All FetchContent static libraries must match the Qt application's DLL CRT (/MD).
# Set this before every FetchContent call so CMake's Visual Studio generator writes
# RuntimeLibrary=MultiThreadedDLL into each dependency's vcxproj.  Without this
# MSVC defaults to the static CRT (/MT) for static libs, producing LNK2038/LNK2005
# RuntimeLibrary mismatches at link time.  Setting it as a FORCE cache entry makes it
# visible inside each FetchContent subdirectory.
if(MSVC)
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreadedDLL" CACHE STRING
        "MSVC CRT variant — MultiThreadedDLL matches Qt6's /MD DLL-linked CRT." FORCE)
endif()

# External deps (downloaded at configure time)
set(CLIPPER2_UTILS OFF CACHE BOOL "" FORCE)
set(CLIPPER2_EXAMPLES OFF CACHE BOOL "" FORCE)
set(CLIPPER2_TESTS OFF CACHE BOOL "" FORCE)
set(CLIPPER2_USINGZ "OFF" CACHE STRING "" FORCE)
set(BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)

FetchContent_Declare(
    Clipper2
    GIT_REPOSITORY https://github.com/AngusJohnson/Clipper2.git
    GIT_TAG Clipper2_2.0.1
    SOURCE_SUBDIR CPP
)
FetchContent_MakeAvailable(Clipper2)

# Clipper2's upstream CMake enables -Werror on GCC/Clang; disable it for this app.
if(TARGET Clipper2)
    if(NOT MSVC)
        target_compile_options(Clipper2 PRIVATE -Wno-error)
    endif()
endif()

FetchContent_Declare(
    tinyobjloader
    GIT_REPOSITORY https://github.com/tinyobjloader/tinyobjloader.git
    GIT_TAG v2.0.0rc13
)
FetchContent_MakeAvailable(tinyobjloader)

# Manifold geometry library (Apache-2.0). CSG booleans, primitives, mesh operations for 3D printing.
option(LASERAPP_USE_MANIFOLD "Enable Manifold 3D geometry operations" ON)
if(LASERAPP_USE_MANIFOLD)
    set(MANIFOLD_TEST OFF CACHE BOOL "" FORCE)
    set(MANIFOLD_PYBIND OFF CACHE BOOL "" FORCE)
    set(MANIFOLD_CBIND OFF CACHE BOOL "" FORCE)
    set(MANIFOLD_JSBIND OFF CACHE BOOL "" FORCE)
    set(MANIFOLD_PAR OFF CACHE BOOL "" FORCE)
    set(MANIFOLD_CROSS_SECTION OFF CACHE BOOL "" FORCE)
    set(MANIFOLD_DEBUG OFF CACHE BOOL "" FORCE)
    set(MANIFOLD_DOWNLOADS ON CACHE BOOL "" FORCE)

    FetchContent_Declare(
        manifold
        GIT_REPOSITORY https://github.com/elalish/manifold.git
        GIT_TAG        v3.0.1
    )
    FetchContent_MakeAvailable(manifold)
endif()

# Zint barcode backend (BSD-3-Clause). Used for broad barcode/2D symbology generation.
option(LASERAPP_USE_ZINT "Enable Zint barcode generation" ON)
if(LASERAPP_USE_ZINT)
    set(ZINT_DEBUG OFF CACHE BOOL "" FORCE)
    set(ZINT_TEST OFF CACHE BOOL "" FORCE)
    set(ZINT_SHARED OFF CACHE BOOL "" FORCE)
    set(ZINT_STATIC ON CACHE BOOL "" FORCE)
    set(ZINT_FRONTEND OFF CACHE BOOL "" FORCE)
    set(ZINT_USE_QT OFF CACHE BOOL "" FORCE)
    set(ZINT_USE_PNG OFF CACHE BOOL "" FORCE)
    set(ZINT_USE_GS1SE OFF CACHE BOOL "" FORCE)
    set(ZINT_UNINSTALL OFF CACHE BOOL "" FORCE)

    FetchContent_Declare(
        zint
        GIT_REPOSITORY https://github.com/zint/zint.git
        GIT_TAG master
    )
    FetchContent_MakeAvailable(zint)
endif()

if(LASERAPP_USE_ZINT)
    set(LASERAPP_ZINT_SOURCES zint_bridge.cpp)
else()
    set(LASERAPP_ZINT_SOURCES "")
endif()

option(LASERAPP_USE_ONNXRUNTIME "Enable ONNX Runtime AI features" ON)
if(CMAKE_SYSTEM_NAME STREQUAL "iOS" OR IOS OR _WASM_BUILD)
    set(LASERAPP_USE_ONNXRUNTIME OFF CACHE BOOL "" FORCE)
endif()
if(LASERAPP_USE_ONNXRUNTIME)
    if(WIN32)
        set(ONNXRUNTIME_VERSION "1.17.3")
        set(ONNXRUNTIME_URL "https://github.com/microsoft/onnxruntime/releases/download/v${ONNXRUNTIME_VERSION}/onnxruntime-win-x64-${ONNXRUNTIME_VERSION}.zip")
        FetchContent_Declare(
            onnxruntime
            URL ${ONNXRUNTIME_URL}
            DOWNLOAD_EXTRACT_TIMESTAMP TRUE
        )
        FetchContent_MakeAvailable(onnxruntime)

        set(ONNXRUNTIME_ROOT "${onnxruntime_SOURCE_DIR}")
        if(EXISTS "${ONNXRUNTIME_ROOT}/onnxruntime-win-x64-${ONNXRUNTIME_VERSION}")
            set(ONNXRUNTIME_ROOT "${ONNXRUNTIME_ROOT}/onnxruntime-win-x64-${ONNXRUNTIME_VERSION}")
        endif()

        if(EXISTS "${ONNXRUNTIME_ROOT}/include/onnxruntime_cxx_api.h")
            add_library(onnxruntime SHARED IMPORTED)
            set_target_properties(onnxruntime PROPERTIES
                IMPORTED_LOCATION "${ONNXRUNTIME_ROOT}/lib/onnxruntime.dll"
                IMPORTED_IMPLIB "${ONNXRUNTIME_ROOT}/lib/onnxruntime.lib"
                INTERFACE_INCLUDE_DIRECTORIES "${ONNXRUNTIME_ROOT}/include"
            )
        else()
            message(WARNING "LASERAPP_USE_ONNXRUNTIME requested, but ONNX Runtime headers not found at ${ONNXRUNTIME_ROOT}")
        endif()
    elseif(_ANDROID_BUILD)
        # ── ONNX Runtime for Android (arm64-v8a) ──────────────────────────
        # Headers are platform-independent; download from the Linux x64 release.
        # The Android native .so comes from the official AAR (which is a ZIP).
        set(ONNXRUNTIME_VERSION "1.17.3")

        # 1. Headers (from Linux release — identical C++ API headers across platforms)
        FetchContent_Declare(
            onnxruntime_headers
            URL "https://github.com/microsoft/onnxruntime/releases/download/v${ONNXRUNTIME_VERSION}/onnxruntime-linux-x64-${ONNXRUNTIME_VERSION}.tgz"
            DOWNLOAD_EXTRACT_TIMESTAMP TRUE
        )
        FetchContent_MakeAvailable(onnxruntime_headers)

        set(ONNXRUNTIME_INCLUDE_DIR "${onnxruntime_headers_SOURCE_DIR}/include")
        if(EXISTS "${onnxruntime_headers_SOURCE_DIR}/onnxruntime-linux-x64-${ONNXRUNTIME_VERSION}/include")
            set(ONNXRUNTIME_INCLUDE_DIR "${onnxruntime_headers_SOURCE_DIR}/onnxruntime-linux-x64-${ONNXRUNTIME_VERSION}/include")
        endif()

        # 2. Android native library (AAR is a ZIP containing jni/<ABI>/libonnxruntime.so)
        set(ONNXRUNTIME_AAR_DIR "${CMAKE_BINARY_DIR}/_deps/onnxruntime-android")
        set(ONNXRUNTIME_AAR_FILE "${ONNXRUNTIME_AAR_DIR}/onnxruntime.zip")
        set(ONNXRUNTIME_ANDROID_LIB "${ONNXRUNTIME_AAR_DIR}/jni/${ANDROID_ABI}/libonnxruntime.so")

        if(NOT EXISTS "${ONNXRUNTIME_ANDROID_LIB}")
            file(MAKE_DIRECTORY "${ONNXRUNTIME_AAR_DIR}")
            message(STATUS "Downloading ONNX Runtime Android AAR v${ONNXRUNTIME_VERSION}...")
            file(DOWNLOAD
                "https://github.com/microsoft/onnxruntime/releases/download/v${ONNXRUNTIME_VERSION}/onnxruntime-android-${ONNXRUNTIME_VERSION}.aar"
                "${ONNXRUNTIME_AAR_FILE}"
                SHOW_PROGRESS
            )
            execute_process(
                COMMAND "${CMAKE_COMMAND}" -E tar xzf "${ONNXRUNTIME_AAR_FILE}"
                WORKING_DIRECTORY "${ONNXRUNTIME_AAR_DIR}"
            )
        endif()

        if(EXISTS "${ONNXRUNTIME_INCLUDE_DIR}/onnxruntime_cxx_api.h" AND EXISTS "${ONNXRUNTIME_ANDROID_LIB}")
            add_library(onnxruntime SHARED IMPORTED)
            set_target_properties(onnxruntime PROPERTIES
                IMPORTED_LOCATION "${ONNXRUNTIME_ANDROID_LIB}"
                INTERFACE_INCLUDE_DIRECTORIES "${ONNXRUNTIME_INCLUDE_DIR}"
            )
            message(STATUS "ONNX Runtime ${ONNXRUNTIME_VERSION} for Android ${ANDROID_ABI} — enabled")
        else()
            message(WARNING "ONNX Runtime Android: headers or native library not found, disabling")
            set(LASERAPP_USE_ONNXRUNTIME OFF CACHE BOOL "" FORCE)
        endif()
    else()
        message(WARNING "LASERAPP_USE_ONNXRUNTIME is only wired for Windows and Android right now.")
    endif()
endif()

# ── Optional: OpenCV for full SfM photogrammetry ──────────────────────────────
# Enabled on Android (arm64-v8a NDK r26 + OpenCV 4.9 cross-compiled via FetchContent)
# and all desktop targets.  iOS is excluded — static link budget and App Store size
# limits make a 30 MB+ OpenCV impractical; use a thin/server-side path there instead.
if(NOT _WASM_BUILD AND NOT (CMAKE_SYSTEM_NAME STREQUAL "iOS") AND NOT IOS)
    find_package(OpenCV QUIET COMPONENTS core imgproc features2d calib3d)
    if(OpenCV_FOUND)
        message(STATUS "OpenCV ${OpenCV_VERSION} found — full SfM photogrammetry enabled")
    else()
        message(STATUS "OpenCV not found via find_package — building minimal OpenCV from source (FetchContent)...")
        include(FetchContent)
        # Build only the 5 modules needed for SfM. Everything else is disabled to keep
        # build times reasonable (~5-10 min first time, then CMake cache keeps it).
        set(BUILD_LIST            "core,imgproc,features2d,calib3d,flann" CACHE STRING "" FORCE)
        set(BUILD_opencv_apps     OFF CACHE BOOL "" FORCE)
        set(BUILD_opencv_tests    OFF CACHE BOOL "" FORCE)
        set(BUILD_EXAMPLES        OFF CACHE BOOL "" FORCE)
        set(BUILD_DOCS            OFF CACHE BOOL "" FORCE)
        set(BUILD_PERF_TESTS      OFF CACHE BOOL "" FORCE)
        set(WITH_FFMPEG           OFF CACHE BOOL "" FORCE)
        set(WITH_1394             OFF CACHE BOOL "" FORCE)
        set(WITH_GSTREAMER        OFF CACHE BOOL "" FORCE)
        set(WITH_GTK              OFF CACHE BOOL "" FORCE)
        set(WITH_IPP              OFF CACHE BOOL "" FORCE)
        set(WITH_JASPER           OFF CACHE BOOL "" FORCE)
        set(WITH_JPEG             OFF CACHE BOOL "" FORCE)
        set(WITH_OPENEXR          OFF CACHE BOOL "" FORCE)
        set(WITH_PNG              OFF CACHE BOOL "" FORCE)
        set(WITH_QT               OFF CACHE BOOL "" FORCE)
        set(WITH_TIFF             OFF CACHE BOOL "" FORCE)
        set(WITH_WEBP             OFF CACHE BOOL "" FORCE)
        set(OPENCV_GENERATE_PKGCONFIG OFF CACHE BOOL "" FORCE)
        set(BUILD_SHARED_LIBS     OFF CACHE BOOL "" FORCE)
        # Never let OpenCV's configure step find our FetchContent Eigen3.
        # Eigen3Targets.cmake is only generated during the *build* phase, so any
        # find_package(Eigen3) inside OpenCV's CMakeLists fails at configure time
        # with "Eigen3Targets.cmake not found".  We don't need Eigen acceleration
        # inside OpenCV for our 5-module SfM build.
        set(WITH_EIGEN            OFF CACHE BOOL "" FORCE)
        # Ensure a stale Eigen3_DIR from a previous run can't sneak into OpenCV.
        unset(Eigen3_DIR CACHE)
        set(WITH_ADE                 OFF CACHE BOOL "" FORCE)
        set(BUILD_opencv_gapi        OFF CACHE BOOL "" FORCE)
        set(BUILD_opencv_highgui     OFF CACHE BOOL "" FORCE)
        set(BUILD_opencv_ml          OFF CACHE BOOL "" FORCE)
        set(BUILD_opencv_objdetect   OFF CACHE BOOL "" FORCE)
        set(BUILD_opencv_photo       OFF CACHE BOOL "" FORCE)
        set(BUILD_opencv_stitching   OFF CACHE BOOL "" FORCE)
        set(BUILD_opencv_video       OFF CACHE BOOL "" FORCE)
        set(BUILD_opencv_videoio     OFF CACHE BOOL "" FORCE)
        set(BUILD_opencv_dnn         OFF CACHE BOOL "" FORCE)
        set(BUILD_TESTS              OFF CACHE BOOL "" FORCE)
        set(BUILD_PERF_TESTS         OFF CACHE BOOL "" FORCE)
        set(BUILD_EXAMPLES           OFF CACHE BOOL "" FORCE)
        set(BUILD_ANDROID_EXAMPLES   OFF CACHE BOOL "" FORCE)
        set(BUILD_ANDROID_PROJECTS   OFF CACHE BOOL "" FORCE)
        set(BUILD_opencv_apps        OFF CACHE BOOL "" FORCE)
        set(BUILD_JAVA               OFF CACHE BOOL "" FORCE)
        set(BUILD_opencv_python3     OFF CACHE BOOL "" FORCE)
        set(BUILD_opencv_python2     OFF CACHE BOOL "" FORCE)
        set(WITH_LAPACK              OFF CACHE BOOL "" FORCE)
        set(WITH_OPENCL              OFF CACHE BOOL "" FORCE)
        set(WITH_CUDA                OFF CACHE BOOL "" FORCE)
        set(OPENCV_GENERATE_PKGCONFIG OFF CACHE BOOL "" FORCE)
        # OpenCVCRTLinkage.cmake: when BUILD_WITH_STATIC_CRT=ON (the MSVC default)
        # OpenCV explicitly sets CMAKE_MSVC_RUNTIME_LIBRARY="MultiThreaded..." (/MT),
        # overriding the parent project's MultiThreadedDLL setting.  Force it OFF so
        # OpenCV respects the parent's CMAKE_MSVC_RUNTIME_LIBRARY=MultiThreadedDLL (/MD).
        set(BUILD_WITH_STATIC_CRT    OFF CACHE BOOL "" FORCE)
        FetchContent_Declare(opencv
            GIT_REPOSITORY https://github.com/opencv/opencv.git
            GIT_TAG        4.9.0
            GIT_SHALLOW    TRUE
            DOWNLOAD_EXTRACT_TIMESTAMP TRUE
        )
        FetchContent_MakeAvailable(opencv)
        set(OpenCV_FOUND TRUE)
        set(OpenCV_LIBS    opencv_core opencv_imgproc opencv_features2d opencv_calib3d)
        # Module headers live in modules/{name}/include/ in the source tree.
        # Generated headers (cvconfig.h, opencv_modules.hpp) land in CMAKE_BINARY_DIR/opencv2/
        # when built via FetchContent (the outer build dir, not opencv_BINARY_DIR).
        set(OpenCV_INCLUDE_DIRS
            "${opencv_SOURCE_DIR}/include"
            "${opencv_SOURCE_DIR}/modules/core/include"
            "${opencv_SOURCE_DIR}/modules/imgproc/include"
            "${opencv_SOURCE_DIR}/modules/features2d/include"
            "${opencv_SOURCE_DIR}/modules/calib3d/include"
            "${opencv_SOURCE_DIR}/modules/flann/include"
            "${CMAKE_BINARY_DIR}")
        message(STATUS "OpenCV 4.9.0 built from source via FetchContent — full SfM photogrammetry enabled")
    endif()

    if(NOT _WASM_BUILD AND NOT ANDROID)
    # ── Eigen 3.4.0 (MPL-2.0) + Ceres Solver 2.2.0 (BSD 3-Clause) for LM BA ──
    # True Levenberg–Marquardt bundle adjustment (Schönberger & Frahm, CVPR 2016 /
    # COLMAP). Eigen provides sparse Cholesky backend — no SuiteSparse (LGPL) needed.
    # Both licenses permit commercial closed-source distribution.
    # Android uses the fast alternating-solvePnP fallback BA instead — Ceres's
    # heavyweight C++ template machinery adds ~8 MB to the APK for marginal gain
    # on constrained hardware.
    FetchContent_Declare(eigen3
        GIT_REPOSITORY https://gitlab.com/libeigen/eigen.git
        GIT_TAG        3.4.0
        GIT_SHALLOW    TRUE
    )
    set(EIGEN_BUILD_DOC        OFF CACHE BOOL "" FORCE)
    set(EIGEN_BUILD_PKGCONFIG  OFF CACHE BOOL "" FORCE)
    # Use FetchContent_Populate + manual add_subdirectory so we can patch Eigen3's
    # CMakeLists.txt to guard its "uninstall" custom target.  Eigen 3.4 defines the
    # target unconditionally; tinyobjloader already claimed it first, causing a fatal
    # CMake 4.x CMP0002 error when both are present via FetchContent.
    FetchContent_GetProperties(eigen3)
    if(NOT eigen3_POPULATED)
        FetchContent_Populate(eigen3)   # downloads source; sets eigen3_SOURCE_DIR
        file(READ "${eigen3_SOURCE_DIR}/CMakeLists.txt" _eigen3_cml)
        string(REPLACE
[=[# Add uninstall target
add_custom_target ( uninstall
    COMMAND ${CMAKE_COMMAND} -P ${CMAKE_CURRENT_SOURCE_DIR}/cmake/EigenUninstall.cmake)]=]
[=[# Add uninstall target — guarded so FetchContent multi-package builds don't clash
if(NOT TARGET uninstall)
add_custom_target ( uninstall
    COMMAND ${CMAKE_COMMAND} -P ${CMAKE_CURRENT_SOURCE_DIR}/cmake/EigenUninstall.cmake)
endif() # NOT TARGET uninstall]=]
            _eigen3_cml "${_eigen3_cml}")
        file(WRITE "${eigen3_SOURCE_DIR}/CMakeLists.txt" "${_eigen3_cml}")
        message(STATUS "Eigen3: patched duplicate-uninstall guard")
    endif()
    add_subdirectory("${eigen3_SOURCE_DIR}" "${eigen3_BINARY_DIR}" EXCLUDE_FROM_ALL)
    # Point Ceres's find_package(Eigen3) at our FetchContent build
    set(Eigen3_DIR "${eigen3_BINARY_DIR}" CACHE PATH "" FORCE)

    FetchContent_Declare(ceres
        GIT_REPOSITORY https://github.com/ceres-solver/ceres-solver.git
        GIT_TAG        2.2.0
        GIT_SHALLOW    TRUE
    )
    # MINIGLOG  ON  — Ceres's bundled minimal logger (no glog/gflags on Windows).
    # EIGENSPARSE ON — Eigen sparse Cholesky (avoids SuiteSparse — zero LGPL code).
    # All tests, examples and Schur specialisations off for a fast first build.
    set(MINIGLOG              ON  CACHE BOOL "" FORCE)
    set(SUITESPARSE           OFF CACHE BOOL "" FORCE)
    set(CXSPARSE              OFF CACHE BOOL "" FORCE)
    set(ACCELERATESPARSE      OFF CACHE BOOL "" FORCE)
    set(LAPACK                OFF CACHE BOOL "" FORCE)
    set(EIGENSPARSE           ON  CACHE BOOL "" FORCE)
    set(SCHUR_SPECIALIZATIONS OFF CACHE BOOL "" FORCE)
    set(CERES_BUILD_TESTING   OFF CACHE BOOL "" FORCE)
    set(CERES_BUILD_EXAMPLES  OFF CACHE BOOL "" FORCE)
    set(GFLAGS                OFF CACHE BOOL "" FORCE)
    # Prevent Ceres from creating an "uninstall" target that duplicates the one
    # already created by tinyobjloader.  CMake 4.x (CMP0002 NEW) hard-errors on
    # duplicate logical target names, so we must disable Ceres's copy here.
    set(PROVIDE_UNINSTALL_TARGET OFF CACHE BOOL "" FORCE)
    FetchContent_MakeAvailable(ceres)
    set(LASERAPP_HAVE_CERES TRUE)
    message(STATUS "Ceres Solver 2.2.0 ready — true LM bundle adjustment enabled")
    endif() # NOT ANDROID (Ceres/Eigen)
endif()

# Determine if we're building for Android with proper toolchain
set(_ANDROID_BUILD FALSE)
if(ANDROID)
    set(_ANDROID_BUILD TRUE)
    message(STATUS "Configuring for Android...")
    message(STATUS "CMAKE_ANDROID_ARCH_ABI: ${CMAKE_ANDROID_ARCH_ABI}")
    
    # Ensure ABI is explicitly set to arm64-v8a (only supported architecture with Qt installed)
    if(NOT CMAKE_ANDROID_ARCH_ABI OR NOT CMAKE_ANDROID_ARCH_ABI STREQUAL "arm64-v8a")
        if(CMAKE_ANDROID_ARCH_ABI)
            message(FATAL_ERROR "Qt6 for Android is only built for arm64-v8a. You requested ${CMAKE_ANDROID_ARCH_ABI}. Please reconfigure with: -DCMAKE_ANDROID_ARCH_ABI=arm64-v8a")
        else()
            message(WARNING "CMAKE_ANDROID_ARCH_ABI not set, defaulting to arm64-v8a")
            set(CMAKE_ANDROID_ARCH_ABI "arm64-v8a" CACHE STRING "Android ABI" FORCE)
        endif()
    endif()
    
    # Prefer externally provided Qt6 paths (CI/toolchain), then fall back to local default.
    set(_ANDROID_QT6_DIR "")
    if(DEFINED Qt6_DIR AND EXISTS "${Qt6_DIR}/Qt6Config.cmake")
        get_filename_component(_ANDROID_QT6_DIR "${Qt6_DIR}" DIRECTORY)
    elseif(CMAKE_PREFIX_PATH)
        foreach(_qt_prefix IN LISTS CMAKE_PREFIX_PATH)
            if(EXISTS "${_qt_prefix}/Qt6/Qt6Config.cmake")
                set(_ANDROID_QT6_DIR "${_qt_prefix}")
                break()
            endif()
        endforeach()
    endif()
    if(NOT _ANDROID_QT6_DIR)
        set(_ANDROID_QT6_DIR "C:/Qt/6.10.2/android_arm64_v8a/lib/cmake")
    endif()
    
    # Check if Android Qt6 is available
    if(NOT EXISTS "${_ANDROID_QT6_DIR}/Qt6/Qt6Config.cmake")
        message(WARNING "Qt6 for Android not found at ${_ANDROID_QT6_DIR}/Qt6/Qt6Config.cmake")
        message(WARNING "Falling back to desktop build. To build for Android:")
        message(WARNING "  1. Install Qt6 for Android (arm64-v8a) from Qt Installer")
        message(WARNING "  2. Run: cmake -DCMAKE_TOOLCHAIN_FILE=<ndk>/build/cmake/android.toolchain.cmake ...")
        set(_ANDROID_BUILD FALSE)
    else()
        # Set CMAKE_PREFIX_PATH to include Qt6 for Android
        list(PREPEND CMAKE_PREFIX_PATH "${_ANDROID_QT6_DIR}")
        
        # Explicitly set Qt6_DIR and suppress version check errors
        set(Qt6_DIR "${_ANDROID_QT6_DIR}/Qt6" CACHE PATH "Qt6 directory for Android" FORCE)

        # Ensure cross-compiled Qt can find required host-side tools.
        if(NOT DEFINED QT_HOST_PATH AND DEFINED ENV{QT_HOST_PATH} AND EXISTS "$ENV{QT_HOST_PATH}")
            set(QT_HOST_PATH "$ENV{QT_HOST_PATH}" CACHE PATH "Qt host tools path" FORCE)
        endif()
        if(DEFINED QT_HOST_PATH AND EXISTS "${QT_HOST_PATH}/lib/cmake")
            set(QT_HOST_PATH_CMAKE_DIR "${QT_HOST_PATH}/lib/cmake" CACHE PATH "Qt host CMake path" FORCE)
            message(STATUS "Using QT_HOST_PATH=${QT_HOST_PATH}")
        else()
            message(WARNING "QT_HOST_PATH is not set or invalid. Android Qt configure may fail.")
        endif()
        
        # Disable Qt6 package version checking to avoid false incompatibility errors
        set(QT_NO_PACKAGE_VERSION_CHECK TRUE)
        
        # Suppress Qt policy warnings about Android paths in generator expressions
        if(COMMAND qt_policy)
            qt_policy(SET QTP0002 NEW)
        endif()
        
        message(STATUS "Loading Qt6 for Android...")
        
        # Find Qt6 core package first - required for all other components
        find_package(Qt6 6.0 REQUIRED COMPONENTS Core CONFIG)
        find_package(Qt6 6.0 REQUIRED COMPONENTS Gui Widgets Svg SvgWidgets Network OpenGL OpenGLWidgets Concurrent Sql PrintSupport WebSockets CONFIG)
        find_package(Qt6 6.0 QUIET COMPONENTS SerialPort CONFIG)
        
        if(NOT Qt6SerialPort_FOUND)
            set(Qt6SerialPort_FOUND FALSE)
        endif()
        set(Qt6Multimedia_FOUND FALSE)  # Not available on Android - using custom implementation
        set(Qt6Charts_FOUND FALSE)      # Not available on Android
    endif()
endif()

# Determine if we're building for iOS
set(_IOS_BUILD FALSE)
if(CMAKE_SYSTEM_NAME STREQUAL "iOS" OR IOS)
    set(_IOS_BUILD TRUE)
endif()

if(_IOS_BUILD)
    message(STATUS "Configuring for iOS...")

    find_package(Qt6 REQUIRED COMPONENTS Core Gui Widgets Svg SvgWidgets Network OpenGL OpenGLWidgets Concurrent PrintSupport Sql)
    find_package(Qt6 QUIET COMPONENTS Charts)
    find_package(Qt6 QUIET COMPONENTS SerialPort)
    find_package(Qt6 QUIET COMPONENTS Multimedia)
    find_package(Qt6 QUIET COMPONENTS Qml)
    find_package(Qt6 QUIET COMPONENTS WebSockets)
elseif(_WASM_BUILD)
    message(STATUS "Configuring for WebAssembly...")

    find_package(Qt6 REQUIRED COMPONENTS Core Gui Widgets Svg SvgWidgets Network Concurrent Sql)
    find_package(Qt6 QUIET COMPONENTS OpenGL OpenGLWidgets)
    set(Qt6SerialPort_FOUND FALSE)
    set(Qt6Multimedia_FOUND FALSE)
    set(Qt6Charts_FOUND FALSE)
elseif(NOT _ANDROID_BUILD)
    # Desktop build: clear Android Qt6 settings and find system Qt6
    if(DEFINED _ANDROID_QT6_DIR)
        list(REMOVE_ITEM CMAKE_PREFIX_PATH "${_ANDROID_QT6_DIR}")
    endif()
    
    message(STATUS "Configuring for desktop (Windows/Linux)...")
    
    find_package(Qt6 QUIET COMPONENTS Core Gui Widgets Svg SvgWidgets Network OpenGL OpenGLWidgets Concurrent PrintSupport Sql)
    if(NOT Qt6_FOUND)
        find_package(Qt6 REQUIRED COMPONENTS Core Gui Widgets Svg SvgWidgets Network OpenGL OpenGLWidgets Concurrent PrintSupport Sql)
    endif()
    find_package(Qt6 QUIET COMPONENTS Charts)
    find_package(Qt6 QUIET COMPONENTS SerialPort)
    find_package(Qt6 QUIET COMPONENTS Multimedia)
    find_package(Qt6 QUIET COMPONENTS Qml)
    find_package(Qt6 QUIET COMPONENTS WebSockets)
    find_package(Qt6 QUIET COMPONENTS CorePrivate)
find_package(Qt6 QUIET COMPONENTS LinguistTools)
endif()

# Serial port feature detection
if(_ANDROID_BUILD)
    if(Qt6SerialPort_FOUND)
        set(LASERAPP_USE_QT_SERIALPORT ON)
        add_compile_definitions(LASERAPP_USE_QT_SERIALPORT=1)
    else()
        # Fallback to custom Android USB serial implementation
        set(LASERAPP_USE_QT_SERIALPORT OFF)
        add_compile_definitions(LASERAPP_USE_ANDROID_SERIAL=1)
    endif()
elseif(_WASM_BUILD)
    set(LASERAPP_USE_QT_SERIALPORT OFF)
elseif(Qt6SerialPort_FOUND OR Qt${Qt6_VERSION_MAJOR}SerialPort_FOUND)
    set(LASERAPP_USE_QT_SERIALPORT ON)
    add_compile_definitions(LASERAPP_USE_QT_SERIALPORT=1)
else()
    set(LASERAPP_USE_QT_SERIALPORT OFF)
    message(WARNING "Qt SerialPort not found; serial controllers will be disabled")
endif()

if(NOT TARGET Qt6::Core)
    message(FATAL_ERROR "Qt6 is required but was not found. Please install Qt6 or set Qt6_DIR to its installation directory.")
endif()

# qt_standard_project_setup() is provided by Qt6 CMake modules. Call if available.
if(COMMAND qt_standard_project_setup)
    qt_standard_project_setup()
else()
    message(WARNING "qt_standard_project_setup not available - Qt6 CMake infrastructure may not be fully loaded")
endif()

if(WIN32)
    set(LASERAPP_WIN32_FLAG WIN32)
endif()

# Define source files list
set(LASERAPP_SOURCES
    main_new.cpp
    #main.cpp
    mainwindow_helper_widgets.h
    mainwindow_init.cpp
    mainwindow_docks_grbl.cpp
    mainwindow_compartments.cpp
    mainwindow_startup.cpp
    mainwindow_menus.cpp
    mainwindow_toolbars.cpp
    mainwindow_docks_camera.cpp
    mainwindow_camera_alignment.cpp
    mainwindow_docks_job.cpp
    mainwindow_docks_transform.cpp
    mainwindow_docks_layers.cpp
    mainwindow_docks_materials.cpp
    mainwindow_selection.cpp
    mainwindow_transform.cpp
    array_dialog.h
    array_dialog.cpp
    mainwindow_alignment.cpp
    mainwindow_image_ops.cpp
    mainwindow_ai_features.cpp
    mainwindow_autosave.cpp
    mainwindow_3d_print.cpp
    mainwindow_3d_design.cpp
    mainwindow_3d_generators.cpp
    mesh_ops.h
    mesh_ops.cpp
    design_3d_dialog.h
    design_3d_dialog.cpp
    design_3d_dialog_ui.cpp
    scene_3d_document.h
    scene_3d_document.cpp
    sketch_3d_document.h
    sketch_3d_document.cpp
    stress_overlay_simulator.h
    stress_overlay_simulator.cpp
    canvas_3d_widget.h
    canvas_3d_widget.cpp
    canvas_3d_drawing.cpp
    canvas_3d_interaction.cpp
    canvas_3d_navigation.cpp
    canvas_3d_gizmo.cpp
    canvas_3d_selection.cpp
    canvas_3d_overlays.cpp
    canvas_3d_sculpt.cpp
    design_3d_dock.h
    design_3d_dock.cpp
    design_3d_dock_sketch.cpp
    design_3d_dock_modeling.cpp
    primitive_params_dialog.h
    primitive_params_dialog.cpp
    design_3d_timeline_widget.h
    design_3d_timeline_widget.cpp
    design_3d_timeline_helpers.h
    design_3d_timeline_helpers.cpp
    design_3d_manufacture_widget.h
    design_3d_manufacture_widget.cpp
    hedge_mesh.h
    hedge_mesh.cpp
    hedge_mesh_ops.cpp
    extrude_ops.h
    extrude_ops.cpp
    subdivision.h
    subdivision.cpp
    sculpt_engine.h
    sculpt_engine.cpp
    procedural_noise.h
    procedural_noise.cpp
    matcap_material.h
    matcap_material.cpp
    tool_3d_compartment.h
    tool_3d_compartment.cpp
    compartment_style.h
    onboarding_tour.h
    onboarding_tour.cpp
    mainwindow_path_ops.cpp
    mainwindow_boolean_ops.cpp
    mainwindow_grbl_jobs.cpp
    mainwindow_process_job.cpp
    mainwindow_gcode_export.cpp
    mainwindow_machine_dialogs.cpp
    mainwindow_machine_wizards.cpp
    mainwindow_machine_connect.cpp
    mainwindow_framing_mode.cpp
    mainwindow_framing_ops.cpp
    mainwindow_run_job_dock.cpp
    mainwindow_wifi_comms.cpp
    mainwindow_document.cpp
    mainwindow_events.cpp
    mainwindow_generators.cpp
    mainwindow_helpers.cpp
    mainwindow_image.cpp
    mainwindow_status.cpp
    mainwindow_ui.cpp
    mainwindow_cross_tab_viewer.cpp
    mainwindow_tabs.cpp
    mainwindow_preview.cpp
    resources.qrc
    crash_handler.cpp
    app_utils.cpp
    main_helpers.cpp
    license_manager.cpp
    license_dialog.cpp
    tool_palette_widget.cpp
    welcome_dialog.cpp
    shortcut_overlay.cpp
    extract_double_param.cpp
    tool_icon_for.cpp
    image_to_png_data_url.cpp
    load_image_from_href.cpp
    apply_futuristic_theme_impl.cpp
    easyset_helpers.cpp
    crop_helpers.cpp
    image_crop_helpers.cpp
    geometry_helpers.cpp
    autosave_helpers.cpp
    cloud_library_client.cpp
    cloud_library_client.h
    cloud_ai_client.cpp
    cloud_ai_client.h
    asset_library_panel.cpp
    asset_library_panel.h
    hpgl_import.cpp
    clipboard_helpers.cpp
    generator_ui_helpers.cpp
    machine_helpers.cpp
    machine_category.cpp
    gcode_dialect.cpp
    gcode_post_processor.cpp
    tool_library.cpp
    tool_change_handler.cpp
    tool_library_compartment.cpp
    work_offset_manager.cpp
    probe_workflow.cpp
    work_offset_compartment.cpp
    probe_compartment.cpp
    dro_widget.cpp
    cnc_controls_widget.cpp
    printer_controls_widget.cpp
    machine_control_compartment.cpp
    kinematics_engine.cpp
    kinematics_delta.cpp
    kinematics_scara.cpp
    kinematics_robot.cpp
    cam_operation.cpp
    cam_project.cpp
    slicer_bridge.cpp
    builtin_asset_browser.cpp
    builtin_asset_browser.h
    builtin_slicer.cpp
    print_3d_dialog.cpp
    print_3d_dialog_ui.cpp
    cam_compartment.cpp
    job_history.cpp
    monitoring_dashboard.cpp
    remote_monitor_server.cpp
    remote_monitor_compartment.cpp
    grbl_controller_adapter.cpp
    chained_controller.cpp
    chained_controller.h
    machine_session.cpp
    fleet_manager.cpp
    plasma_thc_controller.cpp
    vacuum_table_controller.cpp
    dust_collection_controller.cpp
    enclosure_controller.cpp
    variable_air_assist_controller.cpp
    plasma_controls_widget.cpp
    accessory_controls_widget.cpp
    fleet_dashboard_compartment.cpp
    barcode_scanner.cpp
    production_batch.cpp
    production_compartment.cpp
    fleet_job_router.cpp
    fleet_job_router_compartment.cpp
    automation_pipeline.cpp
    automation_compartment.cpp
    transport_manager.cpp
    transport_manager.h
    robot_unit.cpp
    robot_unit.h
    robot_fleet_controller.cpp
    robot_fleet_controller.h
    drone_unit.cpp
    drone_unit.h
    drone_fleet_controller.cpp
    drone_fleet_controller.h
    mavlink_parser.cpp
    mavlink_parser.h
    facility_graph.cpp
    facility_graph.h
    facility_map_widget.cpp
    facility_map_widget.h
    facility_station_dialog.cpp
    facility_station_dialog.h
    ai_task_planner.cpp
    ai_task_planner.h
    pcb_design_types.cpp
    pcb_design_types.h
    pcb_prompt_planner.cpp
    pcb_prompt_planner.h
    pcb_visual_planner_dialog.cpp
    pcb_visual_planner_dialog.h
    pcb_autorouter.h
    pcb_autorouter.cpp
    parametric_feature_engine.h
    parametric_feature_engine.cpp
    assembly_document.h
    assembly_document.cpp
    collaboration_engine.h
    collaboration_engine.cpp
    canvas_2d_advanced_ops.h
    canvas_2d_advanced_ops.cpp
    mesh_boolean_ops.h
    mesh_boolean_ops.cpp
    pcb_schematic.h
    pcb_schematic.cpp
    schematic_canvas.h
    schematic_canvas.cpp
    pcb_layout_canvas.h
    pcb_layout_canvas.cpp
    gerber_exporter.h
    gerber_exporter.cpp
    engineering_helpers.h
    engineering_helpers.cpp
    design_configurations.h
    design_configurations.cpp
    mass_properties.h
    mass_properties.cpp
    design_template_system.h
    design_template_system.cpp
    snap_engine.h
    snap_engine.cpp
    pcb_zone_fill.h
    pcb_zone_fill.cpp
    collab_offline_sync.h
    collab_offline_sync.cpp
    motion_study.h
    motion_study.cpp
    magic_resize.h
    magic_resize.cpp
    sheet_metal_ops.h
    sheet_metal_ops.cpp
    photo_filters.h
    photo_filters.cpp
    pdf_export_advanced.h
    pdf_export_advanced.cpp
    accessibility_checker.h
    accessibility_checker.cpp
    comment_overlay.h
    comment_overlay.cpp
    marketplace_asset_exporter.h
    marketplace_asset_exporter.cpp
    marketplace_export_dialog.h
    marketplace_export_dialog.cpp
    feature_script_engine.h
    feature_script_engine.cpp
    video_timeline.h
    video_timeline.cpp
    version_manager.h
    version_manager.cpp
    content_planner.h
    content_planner.cpp
    smart_mockup.h
    smart_mockup.cpp
    team_workspace.h
    team_workspace.cpp
    in_context_editor.h
    in_context_editor.cpp
    mainwindow_docks_engineering.cpp
    transport_dock_compartment.cpp
    transport_dock_compartment.h
    mainwindow_docks_transport.cpp
    machine_library_compartment.cpp
    discovered_machines_compartment.cpp
    machine_editor_compartment.cpp
    machine_profile_editor.cpp
    machine_profile_dialog.cpp
    machine_discovery_dialog.cpp
    slider_helpers.cpp
    map_helpers.cpp
    csv_helpers.cpp
    svg_style_helpers.cpp
    misc_helpers.cpp
    icons_helpers.cpp
    start_screen_helpers.cpp
    tool_button_helpers.cpp
    network_helpers.cpp
    grbl_settings_parser.cpp
    machine_database.cpp
    signed_area.cpp
    preview_helpers.cpp
    pbr_material_manager.cpp
    pbr_material_profile.cpp
    zip_extractor.cpp
    canvas_compartment_manager.cpp
    canvas_compartment.cpp
    right_rail_compartment.cpp
    right_rail_ai_panel.cpp
    generator_panel_widget.cpp
    blueprint_types.cpp
    blueprint_expression.cpp
    blueprint_constraint_solver.cpp
    blueprint_editor_overlay.cpp
    order_cutting_dialog.cpp
    generator_overlay.cpp
    box_generator_overlay.cpp
    kerf_test_overlay.cpp
    puzzle_overlay.cpp
    bearing_overlay.cpp
    shaft_overlay.cpp
    living_hinge_overlay.cpp
    mounting_plate_overlay.cpp
    material_test_overlay.cpp
    cardboard_box_overlay.cpp
    planetary_gears_overlay.cpp
    qr_code_overlay.cpp
    barcode_overlay.cpp
    map_sign_overlay.cpp
    ornament_overlay.cpp
    slices_3d_overlay.cpp
    gear_train_overlay.cpp
    gear_animator_overlay.cpp
    spirograph_overlay.cpp
    honeycomb_overlay.cpp
    wave_lattice_overlay.cpp
    voronoi_overlay.cpp
    celtic_knot_overlay.cpp
    coaster_overlay.cpp
    ruler_scale_overlay.cpp
    maze_overlay.cpp
    fractal_overlay.cpp
    mandala_overlay.cpp
    layered_wall_art_overlay.cpp
    mandala_silhouette_overlay.cpp
    stencil_text_overlay.cpp
    dovetail_joint_overlay.cpp
    slot_tab_joint_overlay.cpp
    phone_stand_overlay.cpp
    divider_tray_overlay.cpp
    hinged_lid_box_overlay.cpp
    sliding_lid_box_overlay.cpp
    electronics_enclosure_overlay.cpp
    shelf_overlay.cpp
    nameplate_overlay.cpp
    picture_frame_overlay.cpp
    easel_overlay.cpp
    laptop_stand_overlay.cpp
    clock_face_overlay.cpp
    lamp_box_overlay.cpp
    pegboard_overlay.cpp
    storage_bin_overlay.cpp
    console_panel_overlay.cpp
    spool_overlay.cpp
    wall_hook_overlay.cpp
    cam_profile_overlay.cpp
    flexure_spring_overlay.cpp
    cross_lap_joint_overlay.cpp
    gridfinity_overlay.cpp
    dice_tower_overlay.cpp
    pulley_overlay.cpp
    squigglecam_overlay.cpp
    soundwave_overlay.cpp
    snowflake_overlay.cpp
    interlocking_bauble_overlay.cpp
    shadow_box_ornament_overlay.cpp
    name_ornament_overlay.cpp
    geometric_star_overlay.cpp
    christmas_tree_3d_overlay.cpp
    articulated_figure_overlay.cpp
    wreath_overlay.cpp
    nesting_ornament_overlay.cpp
    geodesic_ornament_overlay.cpp
    earring_overlay.cpp
    pendant_overlay.cpp
    ring_overlay.cpp
    bracelet_overlay.cpp
    brooch_overlay.cpp
    hair_comb_overlay.cpp
    charm_set_overlay.cpp
    tiara_overlay.cpp
    bolo_tie_overlay.cpp
    collar_necklace_overlay.cpp
    lampshade_overlay.cpp
    tea_light_overlay.cpp
    lantern_overlay.cpp
    light_box_overlay.cpp
    night_light_overlay.cpp
    chandelier_overlay.cpp
    candle_wrap_overlay.cpp
    chess_set_overlay.cpp
    tangram_overlay.cpp
    tic_tac_toe_overlay.cpp
    card_box_overlay.cpp
    fidget_spinner_overlay.cpp
    math_tiles_overlay.cpp
    board_game_overlay.cpp
    mainwindow_generator_overlays.cpp
    advanced_layer_properties_compartment.cpp
    materials_library_compartment.cpp
    machine_manager_compartment.cpp
    ai_tools_compartment.cpp
    menu_compartment.cpp
    main_parts/dialogs_chunk1.cpp
    main_parts/offset_helpers.cpp
    main_parts/offset_selection_helpers.cpp
    main_parts/http_job_uploader.cpp
    cross2.cpp
    easyset_parse.cpp
    svg_image_utils.cpp
    camera_overlay_item.cpp
    camera_source.cpp
    camera_manager.cpp
    usb_camera_source.cpp
    ip_camera_source.cpp
    phone_camera_source.cpp
    csi_camera_source.cpp
    sensor_source.cpp
    sensor_manager.cpp
    serial_tof_sensor.cpp
    mcu_bridge_sensor.cpp
    height_map.cpp
    height_map_scanner.cpp
    height_map_compensator.cpp
    camera_dock_widget.cpp
    camera_config_dialog.cpp
    multi_camera_overlay.cpp
    height_map_overlay.cpp
    height_map_compartment.cpp
    sensor_readout_widget.cpp
    bed_level_indicator.cpp
    ai/ai_model_runner.cpp
    ai/ai_model_loaders.cpp
    ai/ai_model_fallbacks.cpp
    ai/ai_inference_imaging.cpp
    ai/ai_inference_advanced.cpp
    ai/potrace_vectorizer.cpp
    ai/ai_laser_features.cpp
    ai/ai_nesting.cpp
    offset_closed_polygon.cpp
    ai/ai_tools_panel.cpp
    third_party/qrcodegen/qrcodegen.cpp
    ${LASERAPP_ZINT_SOURCES}
    cardboard_box_generator.cpp
    gear_generator.cpp
    gear_accessories.cpp
    shape_library_panel.cpp
    gear_material.cpp
    map_sign_generator.cpp
    gear_animation.cpp
    gear_animator_dialog.cpp
    helical_gears.cpp
    data_uri_utils.cpp
    raster_toolchain.cpp
    raster_toolchain_preprocess.cpp
    potrace_curve_fit.cpp
    image_split_preview.cpp
    image_item.cpp
    gcode_export.cpp
    gcode_parser.cpp
    gcode_path_optimizer.cpp
    gcode_raster_optimizer.cpp
    gcode_preview_view.cpp
    gcode_raster_export.cpp
    gcode_raster_modes.cpp
    gcode_vector_export.cpp
)

if(COMMAND qt_add_executable)
    qt_add_executable(LaserApp ${LASERAPP_WIN32_FLAG} ${LASERAPP_SOURCES}
)
else()
    # Fallback if qt_add_executable is not available
    add_executable(LaserApp ${LASERAPP_WIN32_FLAG} ${LASERAPP_SOURCES}
    )
endif()

if(_WASM_BUILD)
    target_compile_definitions(LaserApp PRIVATE LASERAPP_WASM_BUILD=1)
endif()

# Include 3D preview and material preview source files
# On Android, the files have internal guards that stub out OpenGL-specific code
target_sources(LaserApp PRIVATE
    gl_3d_preview.cpp
    gl_3d_preview_window.cpp
    material_preview_3d.cpp
    mesh_slicer.cpp
)
if(NOT _ANDROID_BUILD AND NOT _WASM_BUILD)
    target_sources(LaserApp PRIVATE
        src/3d_preview/3d_preview_desktop.cpp
        src/material_preview/material_preview_impl.cpp
    )
else()
    target_sources(LaserApp PRIVATE
        src/3d_preview/3d_preview_android_stub.cpp
        src/material_preview/material_preview_android_stub.cpp
    )
endif()

target_sources(LaserApp PRIVATE
    mesh_import.cpp
    tsdf_volume.h
    tsdf_volume.cpp
    spatial_hash_tsdf.h
    spatial_hash_tsdf.cpp
    gaussian_splat.h
    gaussian_splat.cpp
    iso_splat_fusion.h
    iso_splat_fusion.cpp
    marching_cubes_surface.h
    marching_cubes_surface.cpp
    photogrammetry_pipeline.h
    photogrammetry_pipeline.cpp
    patchmatch_mvs.h
    patchmatch_mvs.cpp
    rig_calibration.h
    rig_calibration.cpp
    mesh_texture.h
    mesh_texture.cpp
    js_generator_canvas.h
    js_generator_canvas.cpp
    js_generator_dialog.h
    js_generator_dialog.cpp
    photo_scan_dialog.h
    photo_scan_dialog.cpp
    photo_scan_dialog_advanced.cpp
    photo_scan_dialog_rig.cpp
    photo_scan_dialog_reconstruct.cpp
    photo_scan_dialog_sensors.cpp
    capture_source.h
    network_camera_source.h
    network_camera_source.cpp
    scan_illuminator.h
    scan_illuminator.cpp
    scan_orchestrator.h
    scan_orchestrator.cpp
    multi_camera_session.h
    multi_camera_session.cpp
    camera_utils.h
    photo_scan_camera_panel.h
    photo_scan_camera_panel.cpp
    mainwindow_photogrammetry.cpp
    svg_view.cpp
    svg_view_mouse.cpp
    svg_view_mouse_dblclick.cpp
    svg_view_keys.cpp
    svg_view_transform.cpp
    svg_view_rendering.cpp
    svg_view_overlays.cpp
    svg_view_node_edit.cpp
    svg_view_fillet.cpp
    svg_view_structured.cpp
    svg_view_structured_raster.cpp
    svg_view_snapping.cpp
    svg_view_camera.cpp
    svg_view_preview.cpp
    svg_view_drawing.cpp
    svg_structured.cpp
    project_serializer.cpp
    cairo_renderer.cpp
    lightburn_import.cpp
    xcs_import.cpp
    dxf_import.cpp
        pdf_import.cpp
        ai_import.cpp
    # gcode_export.cpp, gcode_parser.cpp, gcode_preview_view.cpp — already in LASERAPP_SOURCES
    laser_controller.cpp
    grbl_controller.cpp
    grbl_auto_detector.cpp
    ruida_controller.cpp
    galvo_controller.cpp
    smoothie_controller.cpp
    industrial_controller.cpp
    gweike_controller.cpp
    k40_controller.cpp
    moshi_controller.cpp
    newly_controller.cpp
    marlin_controller.cpp
    klipper_controller.cpp
    ruida_emulator.cpp
    auxiliary_controller.cpp
    text_protocol_controller.cpp
    conveyor_controller.cpp
    auxiliary_manager.cpp
    auxiliary_dock_widget.cpp
    auxiliary_io_controls_widget.cpp
    auxiliary_event_bindings_widget.cpp
    aux_script_engine.cpp
    js_scripting_engine.cpp
    script_editor_dialog.cpp
    auxiliary_script_widget.cpp
    firmware_uploader.cpp
    fill_algorithms.cpp
    wobble_effects.cpp
    cutcode.cpp
    cylinder_correction.cpp
    living_hinge.cpp
    material_test_generator.cpp
    sleep_guard.cpp
    penbox.cpp
    profiles_manager.cpp
    fiducial_detector.cpp
    easyset_crypto.cpp
    reorderable_operations_table.cpp
    layer_item_delegate.cpp
    ruler_widget.cpp
    ssle_point_cloud.cpp
    ssle_point_cloud.h
    ssle_path_planner.cpp
    ssle_path_planner.h
    ssle_gcode_export.cpp
    ssle_gcode_export.h
    ssle_dialog.cpp
    ssle_dialog.h
    mainwindow_ssle.cpp
)

if(_ANDROID_BUILD)
    set_property(TARGET LaserApp PROPERTY QT_ANDROID_PACKAGE_SOURCE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/android")
    target_sources(LaserApp PRIVATE
        android_orientation_bridge.cpp
        android_orientation_bridge.h
        android_camera_fov_bridge.cpp
        android_camera_fov_bridge.h
        android_usb_bridge.cpp
        android_usb_bridge.h
        android_serial_port.cpp
        android_serial_port.h
    )

    # ── Android OpenSSL (required for HTTPS / QSslSocket) ──────────────────────
    include(${CMAKE_CURRENT_SOURCE_DIR}/third_party/android_openssl/android_openssl.cmake)
    add_android_openssl_libraries(LaserApp)
endif()

# Optional app icon (Windows):
# - If AxisGlam/AxisGlam128x128.ico exists, embed it into AxisGlam.exe (Explorer + pinned shortcut icon)
# - If resources/windows/app_icon.png exists, copy it next to the executable (used by runtime window icon fallback)
set(_USE_LAUNCHER FALSE)
if(NOT _ANDROID_BUILD AND NOT _WASM_BUILD AND NOT _IOS_BUILD AND NOT APPLE)
    set(_USE_LAUNCHER TRUE)
endif()

if(_USE_LAUNCHER)
    # Main app gets a suffixed name; the launcher takes the user-facing name.
    set_target_properties(LaserApp PROPERTIES OUTPUT_NAME "AxisGlam_app")

    # Lightweight splash-screen launcher — links only Qt6::Core/Gui/Widgets
    # so it starts in milliseconds before the heavy app loads.
    add_executable(AxisGlamLauncher launcher_main.cpp resources.qrc)
    target_link_libraries(AxisGlamLauncher PRIVATE Qt6::Core Qt6::Gui Qt6::Widgets)
    set_target_properties(AxisGlamLauncher PROPERTIES
        OUTPUT_NAME "AxisGlam"
        RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
    )
    if(WIN32)
        # Embed the same icon into the launcher so Explorer shows the right icon
        set(_launcher_icon_rc "${CMAKE_CURRENT_SOURCE_DIR}/resources/windows/laserapp.rc")
        if(EXISTS "${_launcher_icon_rc}")
            target_sources(AxisGlamLauncher PRIVATE "${_launcher_icon_rc}")
        endif()
    endif()
else()
    # No launcher: the main app IS the user-facing binary.
    set_target_properties(LaserApp PROPERTIES OUTPUT_NAME "AxisGlam")
endif()

if(WIN32)
    set(_laserapp_icon_ico "${CMAKE_CURRENT_SOURCE_DIR}/AxisGlam.ico")
    set(_laserapp_icon_rc  "${CMAKE_CURRENT_SOURCE_DIR}/resources/windows/laserapp.rc")
    set(_laserapp_icon_png "${CMAKE_CURRENT_SOURCE_DIR}/resources/windows/app_icon.png")

    if(EXISTS "${_laserapp_icon_ico}" AND EXISTS "${_laserapp_icon_rc}")
        target_sources(LaserApp PRIVATE "${_laserapp_icon_rc}")
        add_custom_command(TARGET LaserApp POST_BUILD
            COMMAND "${CMAKE_COMMAND}" -E copy_if_different
                    "${_laserapp_icon_ico}"
                    "$<TARGET_FILE_DIR:LaserApp>/AxisGlam.ico"
            VERBATIM
        )
    endif()

    if(EXISTS "${_laserapp_icon_png}")
        add_custom_command(TARGET LaserApp POST_BUILD
            COMMAND "${CMAKE_COMMAND}" -E copy_if_different
                    "${_laserapp_icon_png}"
                    "$<TARGET_FILE_DIR:LaserApp>/app_icon.png"
            VERBATIM
        )
    endif()
endif()

message(STATUS "CMake diagnostics: CMAKE_CURRENT_SOURCE_DIR=${CMAKE_CURRENT_SOURCE_DIR}")
message(STATUS "CMake diagnostics: CMAKE_CURRENT_BINARY_DIR=${CMAKE_CURRENT_BINARY_DIR}")
if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/xcs_import.cpp")
    message(STATUS "CMake diagnostics: xcs_import.cpp exists in source dir")
else()
    message(WARNING "CMake diagnostics: xcs_import.cpp NOT found in ${CMAKE_CURRENT_SOURCE_DIR}")
endif()

# Allow includes like "commands.h" to work from any subfolder.
target_include_directories(LaserApp PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/src
    ${CMAKE_CURRENT_SOURCE_DIR}/src/3d_preview
    ${CMAKE_CURRENT_SOURCE_DIR}/src/material_preview
    ${CMAKE_CURRENT_SOURCE_DIR}/third_party/qrcodegen
)

# Use precompiled headers for MSVC (faster builds); skip for GCC 15.2.0 which has issues
    # Precompiled headers disabled - use incremental builds instead

if(Qt6_FOUND OR (TARGET Qt6::Core))
    target_link_libraries(LaserApp PRIVATE
        Qt6::Core
        Qt6::Gui
        Qt6::Widgets
        Qt6::Svg
        Qt6::SvgWidgets
        Qt6::Network
    )

    if(TARGET Qt6::OpenGL)
        target_link_libraries(LaserApp PRIVATE Qt6::OpenGL)
    endif()
    if(TARGET Qt6::OpenGLWidgets)
        target_link_libraries(LaserApp PRIVATE Qt6::OpenGLWidgets)
    endif()
else()
    message(FATAL_ERROR "Qt6 libraries not found. Cannot link LaserApp target.")
endif()

if(TARGET Qt6::CorePrivate)
    target_link_libraries(LaserApp PRIVATE Qt6::CorePrivate)
endif()

if(TARGET onnxruntime)
    target_link_libraries(LaserApp PRIVATE onnxruntime)
    target_compile_definitions(LaserApp PRIVATE LASERAPP_USE_ONNXRUNTIME=1)
    if(WIN32)
        add_custom_command(TARGET LaserApp POST_BUILD
            COMMAND "${CMAKE_COMMAND}" -E copy_if_different
                    "$<TARGET_PROPERTY:onnxruntime,IMPORTED_LOCATION>"
                    "$<TARGET_FILE_DIR:LaserApp>/onnxruntime.dll"
            VERBATIM
        )
    elseif(_ANDROID_BUILD)
        # Tell androiddeployqt to bundle libonnxruntime.so in the APK
        # Use APPEND so we don't overwrite OpenSSL libs added earlier
        get_target_property(_ort_lib onnxruntime IMPORTED_LOCATION)
        set_property(TARGET LaserApp APPEND PROPERTY
            QT_ANDROID_EXTRA_LIBS "${_ort_lib}"
        )
    endif()
endif()

if(LASERAPP_USE_ZINT)
    if(TARGET zint-static)
        target_link_libraries(LaserApp PRIVATE zint-static)
    endif()
    target_compile_definitions(LaserApp PRIVATE LASERAPP_USE_ZINT=1)
endif()

if(OpenCV_FOUND)
    target_link_libraries(LaserApp PRIVATE ${OpenCV_LIBS})
    target_include_directories(LaserApp PRIVATE ${OpenCV_INCLUDE_DIRS})
    target_compile_definitions(LaserApp PRIVATE LASERAPP_USE_PHOTOGRAMMETRY=1)
    if(ANDROID)
        # Signals mobile-optimised code paths: lower resolution, no dense MVS by
        # default, no Ceres BA (handled in photogrammetry_pipeline.cpp).
        target_compile_definitions(LaserApp PRIVATE LASERAPP_PHOTOGRAMMETRY_MOBILE=1)
    endif()
endif()

if(LASERAPP_HAVE_CERES)
    target_link_libraries(LaserApp PRIVATE Ceres::ceres)
    target_include_directories(LaserApp PRIVATE "${eigen3_SOURCE_DIR}")
    target_compile_definitions(LaserApp PRIVATE LASERAPP_USE_CERES_BA=1)
endif()

# Explicitly link the C++ standard library for MinGW GCC 15.2.0
if(MINGW)
    target_link_libraries(LaserApp PRIVATE stdc++)
endif()

if(TARGET Clipper2)
    target_link_libraries(LaserApp PRIVATE Clipper2)
endif()
if(TARGET tinyobjloader)
    target_link_libraries(LaserApp PRIVATE tinyobjloader)
endif()

if(LASERAPP_USE_MANIFOLD AND TARGET manifold)
    target_link_libraries(LaserApp PRIVATE manifold)
    target_compile_definitions(LaserApp PRIVATE LASERAPP_USE_MANIFOLD=1)
endif()

if(TARGET Qt6::Multimedia AND NOT ANDROID)
    target_link_libraries(LaserApp PRIVATE Qt6::Multimedia)
    target_compile_definitions(LaserApp PRIVATE LASERAPP_USE_QT_MULTIMEDIA=1)
endif()

# Developer-only tests for GrblController (skip on Android)
if(NOT _ANDROID_BUILD AND NOT _WASM_BUILD)
    if(COMMAND qt_add_executable)
        qt_add_executable(GrblControllerTests
            tools/grbl_controller_tests.cpp
            grbl_controller.cpp
        )
    else()
        add_executable(GrblControllerTests
            tools/grbl_controller_tests.cpp
            grbl_controller.cpp
        )
    endif()
    target_include_directories(GrblControllerTests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
    if(TARGET Qt6::Core AND TARGET Qt6::Network)
        target_link_libraries(GrblControllerTests PRIVATE Qt6::Core Qt6::Network Qt6::Gui Qt6::Widgets)
    endif()

    # Developer-only tests for G-code parser
    if(COMMAND qt_add_executable)
        qt_add_executable(GcodeParserTests
            tools/gcode_parser_tests.cpp
            gcode_parser.cpp
            gcode_preview_view.cpp
        )
    else()
        add_executable(GcodeParserTests
            tools/gcode_parser_tests.cpp
            gcode_parser.cpp
            gcode_preview_view.cpp
        )
    endif()
    target_include_directories(GcodeParserTests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
    if(TARGET Qt6::Core AND TARGET Qt6::Widgets)
        target_link_libraries(GcodeParserTests PRIVATE Qt6::Core Qt6::Widgets)
    endif()
endif()

if(WIN32)
    # Used for EasySet AES-CFB decryption (Windows CNG / BCrypt).
    target_link_libraries(LaserApp PRIVATE bcrypt)

    add_library(AxisGlamThumbnailProvider SHARED
        axisglam_thumbnail_provider.cpp
    )
    target_link_libraries(AxisGlamThumbnailProvider PRIVATE
        Ole32
        Windowscodecs
        Crypt32
        Gdi32
    )
    set_target_properties(AxisGlamThumbnailProvider PROPERTIES
        OUTPUT_NAME "AxisGlamThumbnailProvider"
    )

    add_dependencies(LaserApp AxisGlamThumbnailProvider)
    add_custom_command(TARGET LaserApp POST_BUILD
        COMMAND "${CMAKE_COMMAND}" -E copy_if_different
                "$<TARGET_FILE:AxisGlamThumbnailProvider>"
                "$<TARGET_FILE_DIR:LaserApp>/AxisGlamThumbnailProvider.dll"
        VERBATIM
    )
endif()

# Small developer-only CLI to sanity check G-code generation without the GUI (skip on Android/WASM)
if(NOT _ANDROID_BUILD AND NOT _WASM_BUILD)
    if(COMMAND qt_add_executable)
        qt_add_executable(SanityExport
            sanity_export.cpp
            data_uri_utils.cpp
            raster_toolchain.cpp
            raster_toolchain_preprocess.cpp
            svg_structured.cpp
            project_serializer.cpp
            cairo_renderer.cpp
            lightburn_import.cpp
            xcs_import.cpp
            dxf_import.cpp
            gcode_export.cpp
            gcode_vector_export.cpp
            gcode_raster_export.cpp
            gcode_raster_modes.cpp
            gcode_path_optimizer.cpp
            gcode_raster_optimizer.cpp
            height_map.cpp
            height_map_compensator.cpp
            app_utils.cpp
            wobble_effects.cpp
            cylinder_correction.cpp
            penbox.cpp
        )
    else()
        add_executable(SanityExport
            sanity_export.cpp
            data_uri_utils.cpp
            raster_toolchain.cpp
            raster_toolchain_preprocess.cpp
            svg_structured.cpp
            project_serializer.cpp
            cairo_renderer.cpp
            lightburn_import.cpp
            xcs_import.cpp
            dxf_import.cpp
            gcode_export.cpp
            gcode_vector_export.cpp
            gcode_raster_export.cpp
            gcode_raster_modes.cpp
            gcode_path_optimizer.cpp
            gcode_raster_optimizer.cpp
            height_map.cpp
            height_map_compensator.cpp
            app_utils.cpp
            wobble_effects.cpp
            cylinder_correction.cpp
            penbox.cpp
        )
    endif()
    target_include_directories(SanityExport PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})

    if(TARGET Qt6::Core AND TARGET Qt6::Gui AND TARGET Qt6::Widgets AND TARGET Qt6::Svg AND TARGET Qt6::SvgWidgets)
        target_link_libraries(SanityExport PRIVATE
            Qt6::Core
            Qt6::Gui
            Qt6::Widgets
            Qt6::Svg
            Qt6::SvgWidgets
        )
    endif()

    if(TARGET Clipper2)
        target_link_libraries(SanityExport PRIVATE Clipper2)
    endif()

    if(COMMAND qt_add_executable)
        qt_add_executable(MarketplaceAssetExporter
            marketplace_export_main.cpp
            marketplace_asset_exporter.cpp
            map_sign_generator.cpp
            network_helpers.cpp
            smart_mockup.cpp
            svg_structured.cpp
            app_utils.cpp
            main_helpers.cpp
        )
    else()
        add_executable(MarketplaceAssetExporter
            marketplace_export_main.cpp
            marketplace_asset_exporter.cpp
            map_sign_generator.cpp
            network_helpers.cpp
            smart_mockup.cpp
            svg_structured.cpp
            app_utils.cpp
            main_helpers.cpp
        )
    endif()

    target_include_directories(MarketplaceAssetExporter PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
    if(TARGET Qt6::Core AND TARGET Qt6::Gui AND TARGET Qt6::Widgets AND TARGET Qt6::Svg AND TARGET Qt6::Network)
        target_link_libraries(MarketplaceAssetExporter PRIVATE
            Qt6::Core
            Qt6::Gui
            Qt6::Widgets
            Qt6::Svg
            Qt6::Network
        )
    endif()
    if(TARGET Clipper2)
        target_link_libraries(MarketplaceAssetExporter PRIVATE Clipper2)
    endif()
endif()

# Developer-only tool: analyze a crash minidump without WinDbg.
# MSVC-only (MinGW headers/toolchain differ and this is intended for MSVC builds).
if(WIN32 AND MSVC)
    add_executable(DumpAnalyze
        tools/dump_analyzer/dump_analyzer.cpp
    )
    set_target_properties(DumpAnalyze PROPERTIES
        AUTOMOC OFF
        AUTOUIC OFF
        AUTORCC OFF
    )
    target_link_libraries(DumpAnalyze PRIVATE dbghelp)

    add_executable(Addr2Sym
        tools/addr2sym/addr2sym.cpp
    )
    set_target_properties(Addr2Sym PROPERTIES
        AUTOMOC OFF
        AUTOUIC OFF
        AUTORCC OFF
    )
    target_link_libraries(Addr2Sym PRIVATE dbghelp)
endif()

if(NOT _ANDROID_BUILD AND NOT _WASM_BUILD)
    if(TARGET tinyobjloader)
        target_link_libraries(SanityExport PRIVATE tinyobjloader)
    endif()
endif()

if(MSVC)
    target_compile_options(LaserApp PRIVATE /Zc:__cplusplus /permissive- /bigobj)
    if(TARGET SanityExport)
        target_compile_options(SanityExport PRIVATE /Zc:__cplusplus /permissive- /bigobj)
    endif()
endif()

if(TARGET Qt6::Concurrent AND TARGET Qt6::Sql)
    target_link_libraries(LaserApp PRIVATE Qt6::Concurrent Qt6::Sql)
endif()

if(NOT _ANDROID_BUILD AND NOT _WASM_BUILD)
    if(TARGET Qt6::PrintSupport)
        target_link_libraries(LaserApp PRIVATE Qt6::PrintSupport)
    endif()
    if(TARGET Qt6::Charts)
        target_link_libraries(LaserApp PRIVATE Qt6::Charts)
        target_compile_definitions(LaserApp PRIVATE LASERAPP_HAS_CHARTS=1)
    endif()
endif()

if(TARGET Qt6::SerialPort)
    target_link_libraries(LaserApp PRIVATE Qt6::SerialPort)
    target_compile_definitions(LaserApp PRIVATE LASERAPP_USE_QT_SERIALPORT=1)
endif()

if(TARGET Qt6::Qml)
    target_link_libraries(LaserApp PRIVATE Qt6::Qml)
    target_compile_definitions(LaserApp PRIVATE LASERAPP_USE_QT_QML=1)
endif()

if(TARGET Qt6::WebSockets)
    target_link_libraries(LaserApp PRIVATE Qt6::WebSockets)
    target_compile_definitions(LaserApp PRIVATE LASERAPP_USE_QT_WEBSOCKETS=1)
endif()

option(LASERAPP_USE_LIBRSVG "Enable librsvg + cairo renderer support" OFF)

if(LASERAPP_USE_LIBRSVG)
    find_package(PkgConfig REQUIRED)
    pkg_check_modules(RSVG REQUIRED IMPORTED_TARGET librsvg-2.0)
    pkg_check_modules(CAIRO REQUIRED IMPORTED_TARGET cairo)

    if(RSVG_FOUND AND CAIRO_FOUND)
        target_compile_definitions(LaserApp PRIVATE LASERAPP_USE_LIBRSVG=1)
        target_include_directories(LaserApp PRIVATE ${RSVG_INCLUDE_DIRS} ${CAIRO_INCLUDE_DIRS})
        target_link_libraries(LaserApp PRIVATE ${RSVG_LIBRARIES} ${CAIRO_LIBRARIES} gthread-2.0)
        if(MSVC)
            target_link_options(LaserApp PRIVATE "/DEFAULTLIB:gthread-2.0.lib")
        endif()

        target_compile_definitions(SanityExport PRIVATE LASERAPP_USE_LIBRSVG=1)
        target_include_directories(SanityExport PRIVATE ${RSVG_INCLUDE_DIRS} ${CAIRO_INCLUDE_DIRS})
        target_link_libraries(SanityExport PRIVATE ${RSVG_LIBRARIES} ${CAIRO_LIBRARIES} gthread-2.0)
        if(MSVC)
            target_link_options(SanityExport PRIVATE "/DEFAULTLIB:gthread-2.0.lib")
        endif()

        message(STATUS "LASERAPP: Enabled librsvg + cairo renderer support")
    else()
        message(WARNING "LASERAPP_USE_LIBRSVG requested but librsvg/cairo not found. Build will proceed without it.")
    endif()
endif()

if(WIN32)
    # Helper target to copy Qt runtime DLLs/plugins next to the built exe.
    # Usage: cmake --build <builddir> --config Release --target deploy
    get_target_property(_qt_qmake_exe Qt6::qmake IMPORTED_LOCATION)
    if(_qt_qmake_exe)
        get_filename_component(_qt_bin_dir "${_qt_qmake_exe}" DIRECTORY)
        set(_windeployqt "${_qt_bin_dir}/windeployqt.exe")
    endif()

    if(EXISTS "${_windeployqt}")
        add_custom_target(deploy ALL
            COMMAND "${_windeployqt}" --compiler-runtime
                    "$<TARGET_FILE:LaserApp>"
            DEPENDS LaserApp
            VERBATIM
        )
    endif()
endif()

# Copy embedded AI models (if present) next to the executable so runtime lookup works.
if(LASERAPP_USE_ONNXRUNTIME AND EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/resources/ai_models")
    if(_ANDROID_BUILD)
        # Android APK: only bundle lightweight models (~12 MB total).
        # Large models (u2net 168 MB, realesrgan 64 MB, midas 64 MB) should be
        # downloaded on demand to AppDataLocation/ai_models/ at runtime.
        add_custom_command(TARGET LaserApp POST_BUILD
            COMMAND "${CMAKE_COMMAND}" -E make_directory
                    "$<TARGET_FILE_DIR:LaserApp>/ai_models"
            COMMAND "${CMAKE_COMMAND}" -E copy_if_different
                    "${CMAKE_CURRENT_SOURCE_DIR}/resources/ai_models/u2netp.onnx"
                    "$<TARGET_FILE_DIR:LaserApp>/ai_models/u2netp.onnx"
            COMMAND "${CMAKE_COMMAND}" -E copy_if_different
                    "${CMAKE_CURRENT_SOURCE_DIR}/resources/ai_models/yolov5n.onnx"
                    "$<TARGET_FILE_DIR:LaserApp>/ai_models/yolov5n.onnx"
            COMMAND "${CMAKE_COMMAND}" -E copy_if_different
                    "${CMAKE_CURRENT_SOURCE_DIR}/resources/ai_models/yolov8n.onnx"
                    "$<TARGET_FILE_DIR:LaserApp>/ai_models/yolov8n.onnx"
            VERBATIM
        )
    else()
        # Desktop: bundle all models next to the executable.
        add_custom_command(TARGET LaserApp POST_BUILD
            COMMAND "${CMAKE_COMMAND}" -E make_directory
                    "$<TARGET_FILE_DIR:LaserApp>/ai_models"
            COMMAND "${CMAKE_COMMAND}" -E copy_if_different
                    "${CMAKE_CURRENT_SOURCE_DIR}/resources/ai_models/u2net.onnx"
                    "$<TARGET_FILE_DIR:LaserApp>/ai_models/u2net.onnx"
            COMMAND "${CMAKE_COMMAND}" -E copy_if_different
                "${CMAKE_CURRENT_SOURCE_DIR}/resources/ai_models/u2netp.onnx"
                "$<TARGET_FILE_DIR:LaserApp>/ai_models/u2netp.onnx"
            COMMAND "${CMAKE_COMMAND}" -E copy_if_different
                    "${CMAKE_CURRENT_SOURCE_DIR}/resources/ai_models/realesrgan-x2.onnx"
                    "$<TARGET_FILE_DIR:LaserApp>/ai_models/realesrgan-x2.onnx"
            COMMAND "${CMAKE_COMMAND}" -E copy_if_different
                    "${CMAKE_CURRENT_SOURCE_DIR}/resources/ai_models/yolov5n.onnx"
                    "$<TARGET_FILE_DIR:LaserApp>/ai_models/yolov5n.onnx"
            COMMAND "${CMAKE_COMMAND}" -E copy_if_different
                    "${CMAKE_CURRENT_SOURCE_DIR}/resources/ai_models/yolov8n.onnx"
                    "$<TARGET_FILE_DIR:LaserApp>/ai_models/yolov8n.onnx"
            COMMAND "${CMAKE_COMMAND}" -E copy_if_different
                    "${CMAKE_CURRENT_SOURCE_DIR}/resources/ai_models/yolov8n_dropbox.onnx"
                    "$<TARGET_FILE_DIR:LaserApp>/ai_models/yolov8n_dropbox.onnx"
            COMMAND "${CMAKE_COMMAND}" -E copy_if_different
                    "${CMAKE_CURRENT_SOURCE_DIR}/resources/ai_models/yolov8n_openvino.onnx"
                    "$<TARGET_FILE_DIR:LaserApp>/ai_models/yolov8n_openvino.onnx"
            COMMAND "${CMAKE_COMMAND}" -E copy_if_different
                    "${CMAKE_CURRENT_SOURCE_DIR}/resources/ai_models/midas_small.onnx"
                    "$<TARGET_FILE_DIR:LaserApp>/ai_models/midas_small.onnx"
            VERBATIM
        )
    endif()
endif()

# Copy firmware sketch for arduino-cli upload at runtime.
add_custom_command(TARGET LaserApp POST_BUILD
    COMMAND "${CMAKE_COMMAND}" -E make_directory
            "$<TARGET_FILE_DIR:LaserApp>/firmware/axisglam_auxiliary"
    COMMAND "${CMAKE_COMMAND}" -E copy_if_different
            "${CMAKE_CURRENT_SOURCE_DIR}/firmware/axisglam_auxiliary/axisglam_auxiliary.ino"
            "$<TARGET_FILE_DIR:LaserApp>/firmware/axisglam_auxiliary/axisglam_auxiliary.ino"
    VERBATIM
)

# Copy bundled QFD/CFD workflow assets next to the executable for in-app simulation mode.
if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/docs/qfd_mesh_system")
    add_custom_command(TARGET LaserApp POST_BUILD
        COMMAND "${CMAKE_COMMAND}" -E make_directory
                "$<TARGET_FILE_DIR:LaserApp>/docs/qfd_mesh_system"
        COMMAND "${CMAKE_COMMAND}" -E copy_directory
                "${CMAKE_CURRENT_SOURCE_DIR}/docs/qfd_mesh_system"
                "$<TARGET_FILE_DIR:LaserApp>/docs/qfd_mesh_system"
        VERBATIM
    )
endif()

if(WIN32)
    install(TARGETS LaserApp
        RUNTIME DESTINATION .
    )

    if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/docs/qfd_mesh_system")
        install(DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/docs/qfd_mesh_system"
            DESTINATION docs
        )
    endif()

    if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/resources/ai_models")
        install(DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/resources/ai_models"
            DESTINATION .
        )
    endif()

    if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/resources/windows/app_icon.png")
        install(FILES "${CMAKE_CURRENT_SOURCE_DIR}/resources/windows/app_icon.png"
            DESTINATION .
        )
    endif()

    if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/AxisGlam.ico")
        install(FILES "${CMAKE_CURRENT_SOURCE_DIR}/AxisGlam.ico"
            DESTINATION .
        )
    endif()

    install(FILES "$<TARGET_FILE_DIR:LaserApp>/onnxruntime.dll"
        DESTINATION .
        OPTIONAL
    )

    if(COMMAND qt_generate_deploy_app_script)
        qt_generate_deploy_app_script(
            TARGET LaserApp
            OUTPUT_SCRIPT _laserapp_deploy_script
            NO_UNSUPPORTED_PLATFORM_ERROR
        )
        install(SCRIPT "${_laserapp_deploy_script}")
    endif()

    include(InstallRequiredSystemLibraries)

    set(CPACK_PACKAGE_NAME "AxisGlam")
    set(CPACK_PACKAGE_VENDOR "AxisGlam")
    set(CPACK_PACKAGE_DESCRIPTION_SUMMARY "AxisGlam Laser App")
    set(CPACK_PACKAGE_VERSION "1.0.0")
    set(CPACK_PACKAGE_INSTALL_DIRECTORY "AxisGlam")
    set(CPACK_PACKAGE_EXECUTABLES "AxisGlam" "AxisGlam")

    set(CPACK_GENERATOR "NSIS")
    set(CPACK_NSIS_DISPLAY_NAME "AxisGlam")
    set(CPACK_NSIS_PACKAGE_NAME "AxisGlam")
    set(CPACK_NSIS_INSTALLED_ICON_NAME "AxisGlam.exe")
    set(CPACK_NSIS_MUI_FINISHPAGE_RUN "AxisGlam.exe")
    set(CPACK_NSIS_ENABLE_UNINSTALL_BEFORE_INSTALL ON)

    if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/AxisGlam.ico")
        set(CPACK_NSIS_MUI_ICON "${CMAKE_CURRENT_SOURCE_DIR}/AxisGlam.ico")
        set(CPACK_NSIS_MUI_UNIICON "${CMAKE_CURRENT_SOURCE_DIR}/AxisGlam.ico")
    endif()

    include(CPack)
endif()
