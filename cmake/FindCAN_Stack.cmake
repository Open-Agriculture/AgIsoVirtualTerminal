set(CAN_STACK_GIT_TAG 7518c62923f8c50c0eab045ce35b8e454d04ac15)
if(NOT TARGET isobus::Isobus)
  include(FetchContent)
  FetchContent_Declare(
    CAN_Stack
    GIT_REPOSITORY https://github.com/Open-Agriculture/AgIsoStack-plus-plus.git
    GIT_TAG ${CAN_STACK_GIT_TAG})
  FetchContent_MakeAvailable(CAN_Stack)
endif()
