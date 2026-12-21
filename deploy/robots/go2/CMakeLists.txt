cmake_minimum_required(VERSION 3.12)
project(go2_controller)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(Boost REQUIRED COMPONENTS program_options)
find_package(yaml-cpp REQUIRED)
set(ORT_ROOT "" CACHE PATH "Extracted ONNX Runtime package for this host")
if(NOT EXISTS "${ORT_ROOT}/include/onnxruntime_cxx_api.h" OR NOT EXISTS "${ORT_ROOT}/lib/libonnxruntime.so")
  message(FATAL_ERROR "Set ORT_ROOT to a complete native ONNX Runtime package")
endif()

set(SDK_ROOT "$ENV{SDK_ROOT}")
if(NOT SDK_ROOT)
  set(SDK_ROOT "/usr/local")
endif()
if(EXISTS "${SDK_ROOT}/thirdparty")
  set(SDK_LIB "${SDK_ROOT}/lib/${CMAKE_SYSTEM_PROCESSOR}")
  set(DDS_INCLUDE "${SDK_ROOT}/thirdparty/include")
  set(DDS_LIB "${SDK_ROOT}/thirdparty/lib/${CMAKE_SYSTEM_PROCESSOR}")
else()
  set(SDK_LIB "${SDK_ROOT}/lib")
  set(DDS_INCLUDE "${SDK_ROOT}/include")
  set(DDS_LIB "${SDK_LIB}")
endif()

include_directories(
  "${SDK_ROOT}/include"
  "${DDS_INCLUDE}"
  "${DDS_INCLUDE}/ddscxx"
  /usr/include/eigen3
  /usr/local/include/iceoryx/v2.0.2 # dds
  include
  ${ORT_ROOT}/include
  ${PROJECT_SOURCE_DIR}/../../thirdparty/
  ${PROJECT_SOURCE_DIR}/../../include/
)

link_libraries(
  "${SDK_LIB}/libunitree_sdk2.a"
  "${DDS_LIB}/libddscxx.so" "${DDS_LIB}/libddsc.so" rt pthread
  libboost_program_options.a libyaml-cpp.a fmt
  ${ORT_ROOT}/lib/libonnxruntime.so
)

file(GLOB_RECURSE ADD_SRC_LIST
  src/*.cpp
)

add_library(${PROJECT_NAME}_lib ${ADD_SRC_LIST})
link_libraries(${PROJECT_NAME}_lib)

add_executable(go2_ctrl main.cpp)

# Keep the SDK DDS pair together even in a sourced ROS environment.
set_target_properties(go2_ctrl PROPERTIES
  BUILD_RPATH "${DDS_LIB};${ORT_ROOT}/lib"
  LINK_FLAGS "-Wl,--disable-new-dtags"
)
