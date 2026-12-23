# Standalone build of the SA-MP protocol test client (Linux CI).
#   sh port/linux/platform/samp/fetch-raknet.sh deps/raknet
#   cmake -S port/linux/platform/samp -B build/samp -DRAKNET_SOURCE_DIR=$PWD/deps/raknet
#   cmake --build build/samp
cmake_minimum_required(VERSION 3.16)
project(gtasa-samp-protocol C CXX)

set(RAKNET_SOURCE_DIR "" CACHE PATH "openmultiplayer/RakNet source tree")
if(NOT EXISTS "${RAKNET_SOURCE_DIR}/CMakeLists.txt")
  message(FATAL_ERROR "RAKNET_SOURCE_DIR must name an openmultiplayer/RakNet checkout (fetch-raknet.sh)")
endif()

set(OPENMP_CLIENT_BUILD ON CACHE BOOL "Build RakNet without the server side" FORCE)
add_subdirectory("${RAKNET_SOURCE_DIR}" "${CMAKE_CURRENT_BINARY_DIR}/raknet" EXCLUDE_FROM_ALL)

add_executable(samp_test_client samp_test_client.cpp samp_client.cpp samp_features.cpp)
target_link_libraries(samp_test_client PRIVATE raknet)
target_include_directories(samp_test_client PRIVATE
  "${RAKNET_SOURCE_DIR}/Include"
  "${RAKNET_SOURCE_DIR}/Include/raknet")
if(UNIX)
  target_link_libraries(samp_test_client PRIVATE pthread)
endif()
