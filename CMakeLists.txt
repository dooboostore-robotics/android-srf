cmake_minimum_required(VERSION 3.25)
project(android_srf VERSION 0.0.1 LANGUAGES CXX)

# srf_engine::srf_engine comes from the parent project, a srf-engine checkout (default: next to this repo),
# or — when neither is there — GitHub, fetched once on the first configure (SRF_ENGINE_GIT_TAG).
if(NOT TARGET srf_engine::srf_engine)
  set(SRF_ENGINE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../srf-engine" CACHE PATH "srf-engine checkout (fetched from GitHub when missing)")
  set(SRF_ENGINE_GIT_TAG "main" CACHE STRING "srf-engine branch or tag to fetch when there is no checkout")
  set(CMAKE_CXX_STANDARD 20)
  set(CMAKE_CXX_STANDARD_REQUIRED ON)
  set(CMAKE_CXX_EXTENSIONS OFF)
  set(SRF_BUILD_TESTS OFF)
  set(SRF_BUILD_BENCH OFF)
  if(EXISTS "${SRF_ENGINE_DIR}/CMakeLists.txt")
    add_subdirectory(${SRF_ENGINE_DIR} srf_engine_build)
  else()
    include(FetchContent)
    FetchContent_Declare(srf_engine GIT_REPOSITORY https://github.com/dooboostore-robotics/srf-engine.git GIT_TAG ${SRF_ENGINE_GIT_TAG} GIT_SHALLOW TRUE)
    FetchContent_MakeAvailable(srf_engine)
  endif()
endif()

option(ANDROID_SRF_BUILD_TESTS "Build android_srf tests" ${PROJECT_IS_TOP_LEVEL})

# Any app: WebSocket client, clock. One folder per supported app under nodes/ (its protocol and its node).
add_library(android_srf STATIC
  src/web_socket_client.cpp
  src/clock_offset.cpp
  src/nodes/sensor_server/sensor_server_protocol.cpp
  src/nodes/sensor_server/imu_assembler.cpp
  src/nodes/sensor_server/sensor_server_node.cpp)
add_library(android_srf::android_srf ALIAS android_srf)
target_include_directories(android_srf PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_link_libraries(android_srf PUBLIC srf_engine::srf_engine)

if(ANDROID_SRF_BUILD_TESTS)
  get_target_property(SRF_ENGINE_SOURCE_DIR srf_engine SOURCE_DIR)  # the engine's test framework (srf-engine/tests)
  enable_testing()
  add_executable(android_srf_tests
    tests/test_web_socket_client.cpp
    tests/test_clock_offset.cpp
    tests/sensor_server/test_sensor_server_protocol.cpp
    tests/sensor_server/test_imu_assembler.cpp
    tests/sensor_server/test_sensor_server_node.cpp
    tests/sensor_server/test_sensor_server_lifecycle.cpp
    ${SRF_ENGINE_SOURCE_DIR}/tests/test_main.cpp)
  target_include_directories(android_srf_tests PRIVATE ${SRF_ENGINE_SOURCE_DIR}/tests ${CMAKE_CURRENT_SOURCE_DIR}/simulator/include)  # the fake phone
  target_link_libraries(android_srf_tests PRIVATE android_srf::android_srf)
  target_compile_options(android_srf_tests PRIVATE -Wall -Wextra -Wpedantic)
  add_test(NAME android_srf_tests COMMAND android_srf_tests)
endif()

# Viewer plugins (optional): built only when the srf-viz targets exist (srf-viz added before this driver).
# App viewers built elsewhere add viz/ themselves — see README "Viewer plugins".
add_subdirectory(viz)
