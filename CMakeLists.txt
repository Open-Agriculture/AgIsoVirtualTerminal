cmake_minimum_required(VERSION 3.16)

project(
  "AgISOVirtualTerminal"
  LANGUAGES CXX C
  VERSION 1.9.0)

list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_LIST_DIR}/cmake")

if(MSVC)
  # Link the C++ runtime into the executable instead of relying on MSVCP140.dll
  # and VCRUNTIME140*.dll being present. Those ship with Visual Studio and with
  # the Visual C++ redistributable, so without this the build folder cannot
  # simply be copied to a machine which has never had either installed: the
  # program fails to start with no useful message. This has to be set before any
  # target is created for it to take effect on all of them.
  set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

  # Visual Studio builds compile one file at a time in each project without
  # this. Set before the dependencies are added, so they get it too.
  add_compile_options(/MP)
endif()

option(AGISOVT_BUILD_TESTS "Build the VT's unit tests" OFF)

set(JUCE_WEB_BROWSER OFF)
set(BUILD_TESTING OFF)

if(WIN32)
  set(CAN_DRIVER "WindowsPCANBasic")
  list(APPEND CAN_DRIVER "TouCAN")

  if(NOT (CMAKE_CXX_COMPILER_ID MATCHES "GNU" AND MINGW))
    list(APPEND CAN_DRIVER "WindowsInnoMakerUSB2CAN")
  else()
    message(
      STATUS
        "InnoMaker hardware will not be supported in this build because you are using mingw"
    )
  endif()
  list(APPEND CAN_DRIVER "SYS_TEC")
  list(APPEND CAN_DRIVER "WindowsCandleLight")
  list(APPEND CAN_DRIVER "WindowsKvaserCANlib")
  list(APPEND CAN_DRIVER "CANsub")
elseif(APPLE)
  set(CAN_DRIVER "MacCANPCAN")
elseif(NOT ANDROID)
  set(CAN_DRIVER "SocketCAN")
endif()
# Over WiFi, so on every platform; the only one on a phone or tablet, which has
# no CAN port
list(APPEND CAN_DRIVER "ProemionCANlink")
list(APPEND CAN_DRIVER "AX141150")
if(ANDROID)
  list(APPEND CAN_DRIVER "AndroidCandleLight")
endif()

if(AGISOVT_BUILD_TESTS)
  list(APPEND CAN_DRIVER "VirtualCAN")
endif()

find_package(JUCE MODULE)
find_package(CAN_Stack MODULE)
find_package(git_version MODULE)
find_package(Threads REQUIRED)

juce_add_gui_app(
  AgISOVirtualTerminal
  ICON_BIG
  doc/smallLogo.png
  # image file to use as an icon ICON_SMALL ...
  COMPANY_NAME
  "Open-Agriculture"
  COMPANY_COPYRIGHT
  "Open-Agriculture"
  COMPANY_WEBSITE
  "https://github.com/Open-Agriculture"
  PRODUCT_NAME
  "AgISOVirtualTerminal"
  NEEDS_CURL
  TRUE
  NEEDS_WEB_BROWSER
  FALSE
  DESCRIPTION
  "An ISO11783-6 Server")

set_target_properties(AgISOVirtualTerminal PROPERTIES CXX_STANDARD 17)

# MSVC's permissive mode misreads JUCE 9's "std::unique_lock lock (mutex);" as a
# function declaration
if(MSVC)
  target_compile_options(AgISOVirtualTerminal PRIVATE /permissive-)
endif()

target_compile_definitions(AgISOVirtualTerminal PRIVATE JUCE_USE_CURL=1
                                                        JUCE_WEB_BROWSER=0)
string(SUBSTRING "${CAN_STACK_GIT_TAG}" 0 7 AGISOSTACK_VERSION)
target_compile_definitions(AgISOVirtualTerminal
                           PRIVATE AGISOSTACK_VERSION="${AGISOSTACK_VERSION}")

juce_generate_juce_header(AgISOVirtualTerminal)

# The UI translations, kept on Weblate
file(GLOB AGISOVT_TRANSLATION_FILES CONFIGURE_DEPENDS
     "${CMAKE_CURRENT_LIST_DIR}/translations/*.json")
juce_add_binary_data(
  AgISOVTTranslations
  HEADER_NAME
  TranslationFiles.h
  NAMESPACE
  TranslationFiles
  SOURCES
  ${AGISOVT_TRANSLATION_FILES})

add_subdirectory(core)

# vt-render compiles only these, so none of them may reach the app's windows,
# logger or settings: VtRender fails to link if one does.
set(AGISOVT_RENDER_SOURCES
    "src/DataMaskComponent.cpp"
    "src/WorkingSetSelectorComponent.cpp"
    "src/WorkingSetLoadingIndicatorComponent.cpp"
    "src/PictureGraphicComponent.cpp"
    "src/WorkingSetComponent.cpp"
    "src/AlarmMaskComponent.cpp"
    "src/DataMaskRenderAreaComponent.cpp"
    "src/ScreenComponent.cpp"
    "src/AuxiliaryAssignmentComponent.cpp"
    "src/JuceManagedWorkingSetCache.cpp"
    "src/OutputRectangleComponent.cpp"
    "src/OutputStringComponent.cpp"
    "src/ButtonComponent.cpp"
    "src/ContainerComponent.cpp"
    "src/ObjectPointerComponent.cpp"
    "src/OutputNumberComponent.cpp"
    "src/SoftkeyMaskRenderArea.cpp"
    "src/SoftKeyPageBar.cpp"
    "src/KeyComponent.cpp"
    "src/DesignatorFit.cpp"
    "src/SoftKeyMaskComponent.cpp"
    "src/OutputMeterComponent.cpp"
    "src/InputBooleanComponent.cpp"
    "src/InputNumberComponent.cpp"
    "src/OutputEllipseComponent.cpp"
    "src/OutputLineComponent.cpp"
    "src/OutputLinearBarGraphComponent.cpp"
    "src/OutputArchedBarGraphComponent.cpp"
    "src/OutputPolygonComponent.cpp"
    "src/InputStringComponent.cpp"
    "src/NumberComponent.cpp"
    "src/NumericKeypadComponent.cpp"
    "src/TouchInputListMenu.cpp"
    "src/AppImages.cpp"
    "src/InputListComponent.cpp"
    "src/OutputListComponent.cpp"
    "src/FocusFrame.cpp"
    "src/TextDrawingComponent.cpp"
    "src/StringDrawingComponent.cpp"
    "src/InputStringFilter.cpp")

set(AGISOVT_APP_SOURCES
    "src/ApplicationBuildInfo.cpp"
    "src/ServerMainComponent.cpp"
    "src/LoggerComponent.cpp"
    "src/DiagnosticsComponent.cpp"
    "src/DiagnosticsWindow.cpp"
    "src/AlarmMaskAudio.cpp"
    "src/AudioSignalSource.cpp"
    "src/ASCIILogFile.cpp"
    "src/ConfigureHardwareWindow.cpp"
    "src/ConfigureHardwareComponent.cpp"
    "src/AckSettingsWindow.cpp"
    "src/Settings.cpp"
    "src/UpdateChecker.cpp"
    "src/IndentedToggleButton.cpp"
    "src/VT_NumberComponent.cpp"
    "src/UILanguage.cpp"
    "src/CollapsedButton.cpp"
    "src/TouchLookAndFeel.cpp"
    "src/TouchMenuBar.cpp")
target_sources(
  AgISOVirtualTerminal PRIVATE src/Main.cpp ${AGISOVT_RENDER_SOURCES}
                               ${AGISOVT_APP_SOURCES})
if(ANDROID)
  # JUCE's Java side (com.rmsl.juce.Java) loads the app as libjuce_jni.so
  set_target_properties(AgISOVirtualTerminal PROPERTIES OUTPUT_NAME juce_jni)
  target_sources(
    AgISOVirtualTerminal
    PRIVATE src/PhoneLayoutComponent.cpp src/AX141150Driver.cpp
            src/AndroidCandleLightDriver.cpp)
  target_compile_definitions(AgISOVirtualTerminal
                             PRIVATE JUCE_CORE_INCLUDE_JNI_HELPERS=1)
endif()

target_include_directories(AgISOVirtualTerminal
                           PRIVATE ${CMAKE_CURRENT_LIST_DIR}/include)

target_link_libraries(
  AgISOVirtualTerminal
  PRIVATE juce::juce_gui_extra
          juce::juce_audio_basics
          juce::juce_audio_utils
          AgISOVTTranslations
          AgISOVTCore
          isobus::Isobus
          isobus::HardwareIntegration
          isobus::Utility
  PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_lto_flags
         cmake_git_version_tracking)

option(AGISOVT_BUILD_POOL_RENDERER
       "Build vt-render, which renders object pools to PNG files and a manifest"
       OFF)
if(AGISOVT_BUILD_POOL_RENDERER)
  juce_add_console_app(VtRender PRODUCT_NAME "vt-render")
  set_target_properties(VtRender PROPERTIES CXX_STANDARD 17)
  set_target_properties(VtRender PROPERTIES OUTPUT_NAME vt-render)
  target_compile_definitions(
    VtRender PRIVATE JUCE_USE_CURL=0 JUCE_WEB_BROWSER=0 JUCE_USE_XRANDR=0
                     JUCE_USE_XINERAMA=0)
  juce_generate_juce_header(VtRender)
  target_sources(VtRender PRIVATE tools/vt-render/vt_render.cpp
                                  ${AGISOVT_RENDER_SOURCES})
  target_include_directories(VtRender PRIVATE ${CMAKE_CURRENT_LIST_DIR}/include)
  target_link_libraries(
    VtRender
    PRIVATE juce::juce_gui_extra
            juce::juce_cryptography
            AgISOVTCore
            isobus::Isobus
            isobus::HardwareIntegration
            isobus::Utility
            cmake_git_version_tracking
    PUBLIC juce::juce_recommended_config_flags)
endif()

if(AGISOVT_BUILD_TESTS)
  enable_testing()
  add_subdirectory(test)
endif()

if(WIN32)
  add_custom_command(
    TARGET AgISOVirtualTerminal
    POST_BUILD
    COMMENT "Copying PCANBasic.dll to the build directory"
    COMMAND
      "${CMAKE_COMMAND}" -E copy_if_different
      ${CMAKE_CURRENT_LIST_DIR}/lib/PCANBasic.dll
      "$<TARGET_FILE_DIR:AgISOVirtualTerminal>"
    VERBATIM)

  add_custom_command(
    TARGET AgISOVirtualTerminal
    POST_BUILD
    COMMENT "Copying Usbcan64.dll to the build directory"
    COMMAND
      "${CMAKE_COMMAND}" -E copy_if_different
      ${CMAKE_CURRENT_LIST_DIR}/lib/Usbcan64.dll
      "$<TARGET_FILE_DIR:AgISOVirtualTerminal>"
    VERBATIM)

  add_custom_command(
    TARGET AgISOVirtualTerminal
    POST_BUILD
    COMMENT "Copying canal.dll to the build directory"
    COMMAND
      "${CMAKE_COMMAND}" -E copy_if_different
      ${CMAKE_CURRENT_LIST_DIR}/lib/canal.dll
      "$<TARGET_FILE_DIR:AgISOVirtualTerminal>"
    VERBATIM)

  add_custom_command(
    TARGET AgISOVirtualTerminal
    POST_BUILD
    COMMENT "Copying InnoMakerUsb2CanLib.dll to the build directory"
    COMMAND
      "${CMAKE_COMMAND}" -E copy_if_different
      ${CMAKE_CURRENT_LIST_DIR}/lib/InnoMakerUsb2CanLib.dll
      "$<TARGET_FILE_DIR:AgISOVirtualTerminal>"
    VERBATIM)
endif()

if(APPLE)
  install(
    TARGETS AgISOVirtualTerminal
    RUNTIME DESTINATION bin
    BUNDLE DESTINATION . COMPONENT applications)
else()
  if(UNIX)
    install(
      FILES "${CMAKE_SOURCE_DIR}/res/AgISOVirtualTerminal.desktop"
      DESTINATION share/applications
      COMPONENT applications)

    install(
      FILES "${CMAKE_SOURCE_DIR}/res/AgIsoVT.svg"
      DESTINATION share/icons/hicolor/scalable/apps
      RENAME AgIsoVT.svg
      COMPONENT applications)
  endif()
  install(TARGETS AgISOVirtualTerminal RUNTIME DESTINATION bin
                                               COMPONENT applications)
endif()

if(MSVC)
  install(
    FILES ${CMAKE_CURRENT_LIST_DIR}/lib/Usbcan64.dll
    DESTINATION bin
    COMPONENT applications)
  install(
    FILES ${CMAKE_CURRENT_LIST_DIR}/lib/PCANBasic.dll
    DESTINATION bin
    COMPONENT applications)
  install(
    FILES ${CMAKE_CURRENT_LIST_DIR}/lib/canal.dll
    DESTINATION bin
    COMPONENT applications)
  install(
    FILES ${CMAKE_CURRENT_LIST_DIR}/lib/InnoMakerUsb2CanLib.dll
    DESTINATION bin
    COMPONENT applications)
endif()

set(CPACK_PACKAGE_NAME "AgISOVirtualTerminal")
set(CPACK_PACKAGE_VENDOR "Open-Agriculture")
set(CPACK_PACKAGE_DESCRIPTION_SUMMARY "An ISO11783-6 Server")
set(CPACK_PACKAGE_VERSION "${PROJECT_VERSION}")
set(CPACK_PACKAGE_VERSION_MAJOR "${PROJECT_VERSION_MAJOR}")
set(CPACK_PACKAGE_VERSION_MINOR "${PROJECT_VERSION_MINOR}")
set(CPACK_PACKAGE_VERSION_PATCH "${PROJECT_VERSION_PATCH}")
set(CPACK_PACKAGE_INSTALL_DIRECTORY "AgISOVirtualTerminal")
set(CPACK_COMPONENTS_ALL applications)
set(CPACK_COMPONENT_APPLICATIONS_DISPLAY_NAME "AgISOVirtualTerminal")
set(CPACK_COMPONENT_APPLICATIONS_DESCRIPTION
    "A free and open source ISO11783-6 Server")
set(CPACK_PACKAGE_CONTACT "delgrossoengineering@protonmail.com")
set(CPACK_RESOURCE_FILE_LICENSE "${CMAKE_CURRENT_LIST_DIR}/LICENSE")
set(CPACK_PACKAGE_EXECUTABLES "AgISOVirtualTerminal" "AgISOVirtualTerminal")
set(CPACK_ALL_INSTALL_TYPES Full)
set(CPACK_COMPONENT_LIBRARIES_INSTALL_TYPES Full)
set(CPACK_COMPONENT_APPLICATIONS_INSTALL_TYPES Full)
set(CPACK_NSIS_INSTALLED_ICON_NAME "bin\\\\AgISOVirtualTerminal.exe")
set(CPACK_NSIS_CONTACT ${CPACK_PACKAGE_CONTACT})
set(CPACK_NSIS_MUI_ICON ${CMAKE_CURRENT_LIST_DIR}/doc/smallLogo.ico)
set(CPACK_NSIS_MUI_UNICON ${CPACK_NSIS_MUI_ICON})
set(CPACK_NSIS_DISPLAY_NAME "AgISOVirtualTerminal")
set(CPACK_NSIS_ENABLE_UNINSTALL_BEFORE_INSTALL ON)
set(CMAKE_INSTALL_SYSTEM_RUNTIME_COMPONENT applications)
include(InstallRequiredSystemLibraries)

if(APPLE)
  set(CPACK_GENERATOR DragNDrop ${CPACK_GENERATOR})
  set(CPACK_GENERATOR "DragNDrop")
  set(CPACK_DMG_FORMAT "UDBZ")
  set(CPACK_DMG_VOLUME_NAME "${PROJECT_NAME}")
  set(CPACK_SYSTEM_NAME "OSX")
  set(CPACK_PACKAGE_FILE_NAME "${PROJECT_NAME}-${PROJECT_VERSION}")
  set(CPACK_PACKAGE_ICON ${CPACK_NSIS_MUI_ICON})
endif()

if(UNIX AND NOT APPLE)
  set(CPACK_INSTALL_CMAKE_PROJECTS
      "${CMAKE_BINARY_DIR};${PROJECT_NAME};applications;/")
  set(CPACK_STRIP_FILES ON)
endif()

# Must be after the last CPACK macros
include(CPack)
