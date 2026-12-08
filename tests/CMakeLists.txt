# Host unit tests: plain C++ parts of the component (no ESPHome needed).
#   cmake -S tests -B build/tests && cmake --build build/tests && ctest --test-dir build/tests --output-on-failure
cmake_minimum_required(VERSION 3.16)
project(windfall_tests CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Debug)
endif()
add_compile_options(-Wall -Wextra -Werror=return-type)

set(COMPONENT ${CMAKE_CURRENT_SOURCE_DIR}/../components/windfall)
add_library(windfall_core STATIC
  ${COMPONENT}/FineOffsetDecoder.cpp
  ${COMPONENT}/proto_fine_offset.cpp
  ${COMPONENT}/wf_core.cpp
  ${COMPONENT}/wf_sensor_table.cpp
  ${COMPONENT}/wf_binding.cpp
  ${COMPONENT}/wf_rain.cpp
  ${COMPONENT}/wf_collision.cpp
)
target_include_directories(windfall_core PUBLIC ${COMPONENT} ${CMAKE_CURRENT_SOURCE_DIR})

enable_testing()
foreach(test test_decoder test_mapping test_binding test_collision test_rain)
  add_executable(${test} ${test}.cpp)
  target_link_libraries(${test} windfall_core)
  add_test(NAME ${test} COMMAND ${test})
endforeach()
