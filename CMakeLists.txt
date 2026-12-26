cmake_minimum_required(VERSION 3.21)
project(spiffyTuner VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if (NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
   set(CMAKE_BUILD_TYPE Release CACHE STRING "" FORCE)
endif()

include(cmake/deps.cmake)

enable_testing()

add_library(tuner_engine STATIC src/tuner_engine.cpp)
target_include_directories(tuner_engine PUBLIC src)
target_link_libraries(tuner_engine PUBLIC libq)

add_subdirectory(app)

add_subdirectory(test)
