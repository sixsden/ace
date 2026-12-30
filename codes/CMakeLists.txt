# Ace share codes. The library is ace::codes; it needs nothing but the C++ standard library.
#
# To add a module (cars, body): put its .cpp in ACE_CODES_SOURCES, and its name in ACE_CODES_TESTS when it has
# test/<name>_tool.cpp and test/<name>_diff.py (run as: python -I -B test/<name>_diff.py <tool.exe>).
cmake_minimum_required(VERSION 3.24)
project(AceCodes LANGUAGES CXX)

set(ACE_CODES_SOURCES
    outfits.cpp
    cars.cpp
    body.cpp
)
set(ACE_CODES_TESTS
    outfit
    car
    body
)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
if(NOT DEFINED CMAKE_MSVC_RUNTIME_LIBRARY)
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
endif()
option(ACE_CODES_BUILD_TESTS "Build the command-line test tools" ${PROJECT_IS_TOP_LEVEL})
option(ACE_CODES_ASAN "Build with the address sanitizer" OFF)

add_library(ace_codes STATIC ${ACE_CODES_SOURCES})
add_library(ace::codes ALIAS ace_codes)
target_include_directories(ace_codes PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
target_compile_options(ace_codes PRIVATE /W4 /WX /permissive- /utf-8 /EHsc)
target_compile_definitions(ace_codes PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
if(ACE_CODES_ASAN)
    target_compile_options(ace_codes PUBLIC /fsanitize=address /Zi)
    target_link_options(ace_codes PUBLIC /INCREMENTAL:NO)
endif()

if(ACE_CODES_BUILD_TESTS)
    enable_testing()
    find_package(Python3 COMPONENTS Interpreter)
    foreach(name IN LISTS ACE_CODES_TESTS)
        add_executable(ace-codes-${name} test/${name}_tool.cpp)
        target_link_libraries(ace-codes-${name} PRIVATE ace::codes)
        target_compile_options(ace-codes-${name} PRIVATE /W4 /WX /permissive- /utf-8 /EHsc)
        if(Python3_FOUND)
            add_test(NAME ${name} COMMAND ${Python3_EXECUTABLE} -I -B "${CMAKE_CURRENT_SOURCE_DIR}/test/${name}_diff.py"
                                          $<TARGET_FILE:ace-codes-${name}>)
        endif()
    endforeach()
endif()
