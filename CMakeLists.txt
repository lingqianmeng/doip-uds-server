cmake_minimum_required(VERSION 3.21)
project(doip_uds_server VERSION 0.1.0 LANGUAGES CXX)

find_package(Threads REQUIRED)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

option(DOIP_BUILD_TESTS "Build unit and integration tests" ON)
option(DOIP_WARNINGS_AS_ERRORS "Treat warnings as errors" ON)

include(FetchContent)

if(CMAKE_VERSION VERSION_GREATER_EQUAL "3.24")
  set(DOIP_FETCHCONTENT_TIMESTAMP DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
else()
  set(DOIP_FETCHCONTENT_TIMESTAMP "")
endif()

# Warnings for all of our own targets
add_library(project_warnings INTERFACE)
if(MSVC)
  target_compile_options(project_warnings INTERFACE /W4 $<$<BOOL:${DOIP_WARNINGS_AS_ERRORS}>:/WX>)
else()
  target_compile_options(project_warnings INTERFACE
    -Wall -Wextra -Wpedantic -Wshadow -Wconversion -Wsign-conversion
    $<$<BOOL:${DOIP_WARNINGS_AS_ERRORS}>:-Werror>)
endif()

if(DOIP_BUILD_TESTS)
  find_package(GTest CONFIG QUIET)
  if(NOT GTest_FOUND)
    set(gtest_force_shared_crt ON CACHE BOOL "" FORCE)
    FetchContent_Declare(
      googletest
      URL https://github.com/google/googletest/archive/refs/tags/v1.14.0.zip
      URL_HASH SHA256=1f357c27ca988c3f7c6b4bf68a9395005ac6761f034046e9dde0896e3aba00e4
      ${DOIP_FETCHCONTENT_TIMESTAMP}
    )
    FetchContent_MakeAvailable(googletest)
  endif()
endif()

find_package(nlohmann_json 3.11 CONFIG QUIET)
if(NOT nlohmann_json_FOUND)
  FetchContent_Declare(
    nlohmann_json
    URL https://github.com/nlohmann/json/releases/download/v3.11.3/json.tar.xz
    URL_HASH SHA256=d6c65aca6b1ed68e7a182f4757257b107ae403032760ed6ef121c9d55e81757d
    ${DOIP_FETCHCONTENT_TIMESTAMP}
  )
  FetchContent_MakeAvailable(nlohmann_json)
endif()

# Core library: DoIP + UDS logic (filled from milestone 2 on)
add_library(doip_uds_core
  src/diagnostic_message.cpp
  src/doip_header.cpp
  src/ecu_identity.cpp
  src/routing_activation.cpp
  src/tcp_transport.cpp
  src/udp_transport.cpp
  src/uds_dispatcher.cpp
  src/vehicle_identification.cpp
  src/vehicle_identification_handler.cpp
  src/vehicle_identification_server.cpp
  src/version.cpp
)
target_include_directories(doip_uds_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_compile_definitions(doip_uds_core PRIVATE DOIP_UDS_VERSION="${PROJECT_VERSION}")
target_link_libraries(doip_uds_core PRIVATE project_warnings nlohmann_json::nlohmann_json)
if(WIN32)
  target_link_libraries(doip_uds_core PRIVATE ws2_32)
endif()

# Server executable
add_executable(doip_server apps/doip_server/main.cpp)
target_link_libraries(doip_server PRIVATE doip_uds_core project_warnings Threads::Threads)

if(DOIP_BUILD_TESTS)
  enable_testing()
  add_subdirectory(tests)
endif()
