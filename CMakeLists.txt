cmake_minimum_required(VERSION 3.16)

project(lora_image_transfer LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

add_library(lora_image_protocol
  lib/LoRaImageProtocol/src/LoRaImageProtocol.cpp
)
target_include_directories(lora_image_protocol PUBLIC
  ${CMAKE_CURRENT_SOURCE_DIR}/lib/LoRaImageProtocol/src
)
target_compile_options(lora_image_protocol PRIVATE
  $<$<CXX_COMPILER_ID:GNU,Clang,AppleClang>:-Wall;-Wextra;-Wpedantic>
)

include(CTest)
if(BUILD_TESTING)
  add_executable(lora_image_protocol_tests tests/test_protocol.cpp)
  target_link_libraries(lora_image_protocol_tests PRIVATE lora_image_protocol)
  target_include_directories(lora_image_protocol_tests PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/firmware/common
  )
  target_compile_options(lora_image_protocol_tests PRIVATE
    $<$<CXX_COMPILER_ID:GNU,Clang,AppleClang>:-Wall;-Wextra;-Wpedantic>
  )
  add_test(NAME lora_image_protocol_tests COMMAND lora_image_protocol_tests)
endif()
