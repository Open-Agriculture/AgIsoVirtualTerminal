include(FetchContent)

FetchContent_Declare(
  googletest
  GIT_REPOSITORY https://github.com/google/googletest.git
  GIT_TAG v1.17.0)

set(INSTALL_GTEST OFF)
FetchContent_MakeAvailable(googletest)

add_executable(
  agisovt_tests
  can_adapter_match_tests.cpp
  version_storage_tests.cpp
  tractor_language_request_tests.cpp
  vt_core_tests.cpp
  vt_settings_tests.cpp
  string_encoding_tests.cpp
  ../src/StringEncodingConversions.cpp)
set_target_properties(agisovt_tests PROPERTIES CXX_STANDARD 17)
target_include_directories(agisovt_tests
                           PRIVATE ${CMAKE_CURRENT_LIST_DIR}/../include)
target_link_libraries(
  agisovt_tests PRIVATE GTest::gtest_main AgISOVTCore isobus::Isobus
                        isobus::HardwareIntegration)

include(GoogleTest)
gtest_discover_tests(agisovt_tests)
