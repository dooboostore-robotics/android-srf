# Simulator plugin (optional): a simulated Android phone (its IMU, sent the way the SensorServer app sends it) that plugs into
# srf-simulator; the real SensorServerNode connects to it. Built only where the srf-simulator target exists and is new
# enough to have sensors/phone_imu.hpp, so add this folder after srf-simulator:
#   add_subdirectory(<android-srf>/simulator ${CMAKE_CURRENT_BINARY_DIR}/android_srf_simulator)
# Adding it twice is safe.
if(TARGET srf_simulator::srf_simulator)
  get_target_property(_android_srf_simulator_dir srf_simulator::srf_simulator SOURCE_DIR)
endif()
if(TARGET android_srf::android_srf AND NOT TARGET android_srf_simulator AND EXISTS "${_android_srf_simulator_dir}/include/srf_simulator/sensors/phone_imu.hpp")
  add_library(android_srf_simulator STATIC src/simulated_sensor_server.cpp)
  add_library(android_srf::simulator ALIAS android_srf_simulator)
  target_include_directories(android_srf_simulator PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
  target_link_libraries(android_srf_simulator PUBLIC android_srf::android_srf srf_simulator::srf_simulator)
  target_compile_features(android_srf_simulator PUBLIC cxx_std_20)
  target_compile_options(android_srf_simulator PRIVATE -Wall -Wextra -Wpedantic)
endif()

if(ANDROID_SRF_BUILD_TESTS AND TARGET android_srf_simulator AND NOT TARGET android_srf_simulator_tests)
  get_target_property(SRF_ENGINE_SOURCE_DIR srf_engine SOURCE_DIR)
  add_executable(android_srf_simulator_tests tests/test_simulated_sensor_server.cpp ${SRF_ENGINE_SOURCE_DIR}/tests/test_main.cpp)
  target_include_directories(android_srf_simulator_tests PRIVATE ${SRF_ENGINE_SOURCE_DIR}/tests)
  target_link_libraries(android_srf_simulator_tests PRIVATE android_srf::simulator)
  target_compile_options(android_srf_simulator_tests PRIVATE -Wall -Wextra -Wpedantic)
  add_test(NAME android_srf_simulator_tests COMMAND android_srf_simulator_tests)
endif()
