set(CAN_STACK_GIT_TAG d1ef9dbd85a971fe5955dfd71064bff98428a7fc)
if(NOT TARGET isobus::Isobus)
  include(FetchContent)
  FetchContent_Declare(
    CAN_Stack
    GIT_REPOSITORY https://github.com/Open-Agriculture/AgIsoStack-plus-plus.git
    GIT_TAG ${CAN_STACK_GIT_TAG})
  FetchContent_MakeAvailable(CAN_Stack)
endif()
