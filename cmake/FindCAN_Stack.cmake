set(CAN_STACK_GIT_TAG 2c97f9a868c43bcfca7b045a8849392ccfd85268)
if(NOT TARGET isobus::Isobus)
  include(FetchContent)
  FetchContent_Declare(
    CAN_Stack
    GIT_REPOSITORY https://github.com/Open-Agriculture/AgIsoStack-plus-plus.git
    GIT_TAG ${CAN_STACK_GIT_TAG})
  FetchContent_MakeAvailable(CAN_Stack)
endif()
