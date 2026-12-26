cmake_minimum_required(VERSION 3.21)

# Before project(), which with MSVC would settle on Debug
if (NOT CMAKE_BUILD_TYPE AND NOT CMAKE_GENERATOR MATCHES "Visual Studio|Xcode|Multi-Config")
   set(CMAKE_BUILD_TYPE Release CACHE STRING "" FORCE)
endif()
project(spiffyTuner VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

if (MSVC)
   # Elements links the C runtime statically, so everything here must too.
   # The program then needs nothing installed beside it.
   set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
   add_compile_options(/MP /utf-8)
   add_compile_definitions(_CRT_SECURE_NO_WARNINGS)
endif()

include(cmake/deps.cmake)

enable_testing()

add_library(tuner_engine STATIC src/tuner_engine.cpp)
target_include_directories(tuner_engine PUBLIC src)
target_link_libraries(tuner_engine PUBLIC libq)

add_subdirectory(app)

add_subdirectory(test)
