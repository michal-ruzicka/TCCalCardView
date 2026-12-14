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
