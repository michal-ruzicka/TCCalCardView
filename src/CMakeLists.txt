cmake_minimum_required(VERSION 3.20)
project(TCCalCardView LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Source files are UTF-8 (no BOM). Without /utf-8 MSVC interprets non-ASCII
# bytes in the source using the system ANSI code page.
if(MSVC)
    add_compile_options(/utf-8 /W4 /permissive-)
    add_compile_definitions(UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX _CRT_SECURE_NO_WARNINGS)

    # Reproducible builds: strip per-build noise from object files and zero the
    # PE TimeDateStamp so the same source always produces the same binary.
    add_compile_options(/Brepro /experimental:deterministic)
    add_link_options(/BREPRO)
    file(TO_NATIVE_PATH "${CMAKE_SOURCE_DIR}/" _src_native)
    add_compile_options("/pathmap:${_src_native}=./")

    # Static C/C++ runtime: no vcruntime*.dll dependency, drop-in install.
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded")
else()
    add_compile_options(-Wall -Wextra -Wshadow -Wconversion -Wno-sign-conversion)
endif()

# ---------------------------------------------------------------------------
# Core: portable parsers and renderers, no platform API. Built everywhere,
# so that it can be unit-tested and fuzzed on any OS.
# ---------------------------------------------------------------------------
add_library(calcardcore STATIC
    core/text.cpp
    core/contentline.cpp
    core/datetime.cpp
    core/vcard.cpp
    core/icalendar.cpp
    core/document.cpp
    core/mime.cpp
    core/view.cpp
    core/render_html.cpp
    core/render_text.cpp
)
target_include_directories(calcardcore PUBLIC core)

option(TCCV_SANITIZE "Build with AddressSanitizer and UBSan (clang/gcc)" OFF)
if(TCCV_SANITIZE AND NOT MSVC)
    add_compile_options(-fsanitize=address,undefined -fno-omit-frame-pointer -fno-sanitize-recover=all)
    add_link_options(-fsanitize=address,undefined)
endif()

# ---------------------------------------------------------------------------
# Tests and the calcardrender development tool.
# ---------------------------------------------------------------------------
enable_testing()
file(GLOB TCCV_TEST_SOURCES CONFIGURE_DEPENDS tests/test_*.cpp)
add_executable(calcardtests ${TCCV_TEST_SOURCES})
target_link_libraries(calcardtests PRIVATE calcardcore)
# The examples are test input too: every one must parse without warnings.
get_filename_component(TCCV_EXAMPLES_DIR "${CMAKE_SOURCE_DIR}/../examples" ABSOLUTE)
target_compile_definitions(calcardtests PRIVATE TCCV_EXAMPLES_DIR="${TCCV_EXAMPLES_DIR}")
add_test(NAME calcardtests COMMAND calcardtests)

add_executable(calcardrender tools/calcardrender.cpp)
target_link_libraries(calcardrender PRIVATE calcardcore)

# libFuzzer target (clang only): cmake -DTCCV_FUZZ=ON -DCMAKE_CXX_COMPILER=clang++
option(TCCV_FUZZ "Build the libFuzzer target fuzz_document (clang)" OFF)
if(TCCV_FUZZ)
    add_executable(fuzz_document tests/fuzz_document.cpp)
    target_link_libraries(fuzz_document PRIVATE calcardcore)
    target_compile_options(fuzz_document PRIVATE -fsanitize=fuzzer,address,undefined)
    target_compile_options(calcardcore PRIVATE -fsanitize=fuzzer-no-link,address,undefined)
    target_link_options(fuzz_document PRIVATE -fsanitize=fuzzer,address,undefined)
endif()

# ---------------------------------------------------------------------------
# Windows: the Lister plugin, TCCalCardView.wlx (32-bit) / .wlx64 (64-bit).
# ---------------------------------------------------------------------------
if(WIN32)
    # Version: version= in pluginst.inf is the single source of truth; it
    # becomes version.h (for the VERSIONINFO resource) at configure time.
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS pluginst.inf)
    file(STRINGS pluginst.inf _version_line REGEX "^version=")
    if(NOT _version_line MATCHES "^version=(([0-9]+)\\.([0-9]+)\\.([0-9]+)(-[0-9A-Za-z.]+)?)[\r]*$")
        message(FATAL_ERROR "pluginst.inf: no version=MAJOR.MINOR.PATCH[-suffix] line")
    endif()
    set(TCCV_VERSION "${CMAKE_MATCH_1}")
    set(TCCV_VER_MAJOR ${CMAKE_MATCH_2})
    set(TCCV_VER_MINOR ${CMAKE_MATCH_3})
    set(TCCV_VER_PATCH ${CMAKE_MATCH_4})

    # WebView2 SDK (headers and the static loader library) from its NuGet
    # package, pinned by SHA-256. Nothing of it is installed on users'
    # machines: the loader is linked into the plugin and starts the WebView2
    # Runtime that Windows provides. NuGet publishes a SHA-512 of the package
    # as well (catalog entry, "packageHash"); it was checked when the pin was
    # set. For an offline build, put the .nupkg into the build folder first.
    set(TCCV_WEBVIEW2_VERSION "1.0.4370.26")
    set(TCCV_WEBVIEW2_SHA256 "1c0dacac84b70109b3fd42f90c53a0ba942abc3a87590d7a4e0ccd86e4a06cf4")
    set(_wv2_pkg "${CMAKE_BINARY_DIR}/microsoft.web.webview2.${TCCV_WEBVIEW2_VERSION}.nupkg")
    set(_wv2_dir "${CMAKE_BINARY_DIR}/webview2-${TCCV_WEBVIEW2_VERSION}")
    if(NOT EXISTS "${_wv2_pkg}")
        file(DOWNLOAD
            "https://api.nuget.org/v3-flatcontainer/microsoft.web.webview2/${TCCV_WEBVIEW2_VERSION}/microsoft.web.webview2.${TCCV_WEBVIEW2_VERSION}.nupkg"
            "${_wv2_pkg}" EXPECTED_HASH SHA256=${TCCV_WEBVIEW2_SHA256} TLS_VERIFY ON STATUS _wv2_status)
        list(GET _wv2_status 0 _wv2_code)
        if(NOT _wv2_code EQUAL 0)
            file(REMOVE "${_wv2_pkg}")
            message(FATAL_ERROR "WebView2 SDK download failed: ${_wv2_status}")
        endif()
    endif()
    file(SHA256 "${_wv2_pkg}" _wv2_actual)
    if(NOT _wv2_actual STREQUAL TCCV_WEBVIEW2_SHA256)
        message(FATAL_ERROR "${_wv2_pkg} has SHA-256 ${_wv2_actual}, expected ${TCCV_WEBVIEW2_SHA256}")
    endif()
    if(NOT EXISTS "${_wv2_dir}/build/native/include/WebView2.h")
        file(ARCHIVE_EXTRACT INPUT "${_wv2_pkg}" DESTINATION "${_wv2_dir}" PATTERNS "build/native/*")
    endif()
    if(CMAKE_SIZEOF_VOID_P EQUAL 8)
        set(TCCV_SUFFIX ".wlx64")
        set(_wv2_arch x64)
    else()
        set(TCCV_SUFFIX ".wlx")
        set(_wv2_arch x86)
    endif()

    add_library(TCCalCardView SHARED
        plugin/TCCalCardView.cpp
        plugin/webview.cpp
        plugin/winutil.cpp
        plugin/TCCalCardView.def
        plugin/TCCalCardView.rc   # VERSIONINFO
    )
    set_target_properties(TCCalCardView PROPERTIES SUFFIX "${TCCV_SUFFIX}" PREFIX "")
    set(TCCV_FILE_NAME "TCCalCardView${TCCV_SUFFIX}")
    configure_file(plugin/version.h.in version.h @ONLY)
    target_include_directories(TCCalCardView PRIVATE
        ${CMAKE_CURRENT_BINARY_DIR}
        "${_wv2_dir}/build/native/include")
    # Windows 10 is the oldest system the WebView2 Runtime supports.
    target_compile_definitions(TCCalCardView PRIVATE _WIN32_WINNT=0x0A00 UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX)
    # The static loader is an MSVC library. Other toolchains (llvm-mingw, for
    # a compile check on Linux) link the import library instead, and the
    # result then needs WebView2Loader.dll next to it: development use only.
    if(MSVC)
        set(_wv2_loader "${_wv2_dir}/build/native/${_wv2_arch}/WebView2LoaderStatic.lib")
    else()
        set(_wv2_loader "${_wv2_dir}/build/native/${_wv2_arch}/WebView2Loader.dll.lib")
    endif()
    target_link_libraries(TCCalCardView PRIVATE
        calcardcore
        "${_wv2_loader}"
        user32 gdi32 ole32 oleaut32 shell32 shlwapi windowscodecs advapi32 version uuid)
endif()
