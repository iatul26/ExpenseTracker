cmake_minimum_required(VERSION 3.16)
project(ExpenseTracker VERSION 1.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release)
endif()

option(ET_BUILD_TESTS "Build the test suite" ON)

# ---- Dependencies -----------------------------------------------------------
find_package(SQLite3 REQUIRED)

# libsodium (Argon2id password hashing): vcpkg config -> pkg-config -> manual search
set(ET_SODIUM_TARGET "")
find_package(unofficial-sodium CONFIG QUIET)
if(TARGET unofficial-sodium::sodium)
  set(ET_SODIUM_TARGET unofficial-sodium::sodium)
else()
  find_package(PkgConfig QUIET)
  if(PkgConfig_FOUND)
    pkg_check_modules(SODIUM QUIET IMPORTED_TARGET libsodium)
  endif()
  if(TARGET PkgConfig::SODIUM)
    set(ET_SODIUM_TARGET PkgConfig::SODIUM)
  else()
    find_path(SODIUM_INCLUDE_DIR sodium.h)
    find_library(SODIUM_LIBRARY NAMES sodium libsodium)
    if(NOT SODIUM_INCLUDE_DIR OR NOT SODIUM_LIBRARY)
      message(FATAL_ERROR
        "libsodium not found. Install it:\n"
        "  Ubuntu/Debian: sudo apt install libsodium-dev\n"
        "  macOS:         brew install libsodium\n"
        "  Windows:       vcpkg install libsodium  (then use the vcpkg toolchain file)")
    endif()
    add_library(et_sodium INTERFACE)
    target_include_directories(et_sodium INTERFACE ${SODIUM_INCLUDE_DIR})
    target_link_libraries(et_sodium INTERFACE ${SODIUM_LIBRARY})
    set(ET_SODIUM_TARGET et_sodium)
  endif()
endif()

# ---- Embed database/schema.sql into the binary -------------------------------
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${CMAKE_SOURCE_DIR}/database/schema.sql)
file(READ ${CMAKE_SOURCE_DIR}/database/schema.sql ET_SCHEMA_SQL)
configure_file(${CMAKE_SOURCE_DIR}/cmake/SchemaSql.h.in ${CMAKE_BINARY_DIR}/generated/SchemaSql.h @ONLY)

# ---- Core library (everything except main) ------------------------------------
file(GLOB_RECURSE ET_SOURCES CONFIGURE_DEPENDS ${CMAKE_SOURCE_DIR}/src/*.cpp)
list(FILTER ET_SOURCES EXCLUDE REGEX ".*/src/main\\.cpp$")

add_library(et_core STATIC ${ET_SOURCES})
target_include_directories(et_core PUBLIC ${CMAKE_SOURCE_DIR}/include ${CMAKE_BINARY_DIR}/generated)
target_link_libraries(et_core PUBLIC SQLite::SQLite3 ${ET_SODIUM_TARGET})
if(MSVC)
  target_compile_options(et_core PUBLIC /W4 /utf-8)
else()
  target_compile_options(et_core PUBLIC -Wall -Wextra -Wpedantic)
endif()

add_executable(expense_tracker src/main.cpp)
target_link_libraries(expense_tracker PRIVATE et_core)

# ---- Tests ----------------------------------------------------------------------
if(ET_BUILD_TESTS)
  enable_testing()
  file(GLOB ET_TEST_SOURCES CONFIGURE_DEPENDS ${CMAKE_SOURCE_DIR}/tests/*.cpp)
  add_executable(expense_tracker_tests ${ET_TEST_SOURCES})
  target_include_directories(expense_tracker_tests PRIVATE ${CMAKE_SOURCE_DIR}/tests)
  target_link_libraries(expense_tracker_tests PRIVATE et_core)
  add_test(NAME all_tests COMMAND expense_tracker_tests)
endif()
