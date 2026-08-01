cmake_minimum_required(VERSION 3.20)
project(MiniGit CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(ZLIB REQUIRED)

include(FetchContent)
# doctest v2.4.11's own CMakeLists.txt declares cmake_minimum_required(VERSION 3.0),
# which CMake >= 4.0 refuses to configure at all (support for <3.5 was removed).
# Floor the minimum policy version FetchContent applies to fetched projects so a
# clean `cmake -S . -B build` succeeds on modern CMake without vendoring a patched copy.
# Ignored (harmless) on CMake versions that predate this variable.
if(NOT DEFINED CMAKE_POLICY_VERSION_MINIMUM)
  set(CMAKE_POLICY_VERSION_MINIMUM 3.5)
endif()
FetchContent_Declare(
  doctest
  GIT_REPOSITORY https://github.com/doctest/doctest.git
  GIT_TAG v2.4.11
)
FetchContent_MakeAvailable(doctest)

file(GLOB CORE_SOURCES CONFIGURE_DEPENDS
  ${CMAKE_SOURCE_DIR}/Utils/*.cpp
  ${CMAKE_SOURCE_DIR}/Core/*.cpp
)

if(NOT CORE_SOURCES)
  file(WRITE "${CMAKE_BINARY_DIR}/_empty_core.cpp" "")
  list(APPEND CORE_SOURCES "${CMAKE_BINARY_DIR}/_empty_core.cpp")
endif()

add_library(minigit_core STATIC ${CORE_SOURCES})
target_include_directories(minigit_core PUBLIC ${CMAKE_SOURCE_DIR})
target_link_libraries(minigit_core PUBLIC ZLIB::ZLIB)

file(GLOB TEST_SOURCES CONFIGURE_DEPENDS ${CMAKE_SOURCE_DIR}/tests/*.cpp)
add_executable(minigit_tests ${TEST_SOURCES})
target_link_libraries(minigit_tests PRIVATE minigit_core doctest::doctest)

enable_testing()
add_test(NAME minigit_tests COMMAND minigit_tests)

add_executable(minigit App/cli_main.cpp)
target_link_libraries(minigit PRIVATE minigit_core)

find_package(Qt6 QUIET COMPONENTS Widgets)
if(Qt6_FOUND)
  set(CMAKE_AUTOMOC ON)
  file(GLOB UI_SOURCES CONFIGURE_DEPENDS ${CMAKE_SOURCE_DIR}/App/ui/*.cpp)
  if(NOT UI_SOURCES)
    file(WRITE "${CMAKE_BINARY_DIR}/_empty_ui.cpp" "int main(int argc, char* argv[]) { return 0; }")
    list(APPEND UI_SOURCES "${CMAKE_BINARY_DIR}/_empty_ui.cpp")
  endif()
  add_executable(minigit_desktop ${UI_SOURCES})
  target_link_libraries(minigit_desktop PRIVATE minigit_core Qt6::Widgets)
else()
  message(WARNING "Qt6 not found - minigit_desktop target skipped")
endif()
