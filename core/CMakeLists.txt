add_library(
  AgISOVTCore STATIC
  src/CANAdapterMatch.cpp
  src/SoftKeyMaskDimensions.cpp
  src/VTSettings.cpp
  src/VersionStorage.cpp
  src/VTCore.cpp
  src/TractorLanguageRequest.cpp
  src/StringEncodingConversions.cpp
  src/DiagnosticTroubleCode.cpp
  src/BusTraffic.cpp
  src/BusTrafficNames.cpp)
set_target_properties(AgISOVTCore PROPERTIES CXX_STANDARD 17)
target_include_directories(AgISOVTCore PUBLIC ${CMAKE_CURRENT_LIST_DIR}/include)
target_link_libraries(AgISOVTCore PUBLIC isobus::Isobus isobus::Utility
                                         isobus::HardwareIntegration)
