cmake_minimum_required(VERSION 3.16)

if(NOT DEFINED CMAKE_TOOLCHAIN_FILE)
  if(DEFINED ENV{VITASDK})
    set(CMAKE_TOOLCHAIN_FILE "$ENV{VITASDK}/share/vita.toolchain.cmake" CACHE PATH "toolchain file")
  else()
    message(FATAL_ERROR "Please define VITASDK to point to your VitaSDK installation.")
  endif()
endif()

project(openbonk_vita C CXX)
include("$ENV{VITASDK}/share/vita.cmake" REQUIRED)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

set(VITA_APP_NAME "OpenBonk Vita")
set(VITA_TITLEID  "OBNK00001")
set(VITA_VERSION  "01.00")

set(CMAKE_C_FLAGS "${CMAKE_C_FLAGS} -O2 -Wall -Wno-unused-parameter -fno-exceptions -ffast-math -mfloat-abi=hard")
set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -O2 -Wall -Wno-unused-parameter -fno-exceptions -fno-rtti -ffast-math -mfloat-abi=hard")

include_directories(
  ${CMAKE_CURRENT_SOURCE_DIR}/src
  $ENV{VITASDK}/arm-vita-eabi/include
)

add_executable(${PROJECT_NAME}
  src/main.cpp
  src/GameSim.cpp
  src/VitaPlatform.cpp
  src/AssetLoader.cpp
  src/AudioSystem.cpp
  src/RendererGL.cpp
)

target_link_libraries(${PROJECT_NAME}
  vitaGL
  vitashark
  mathneon
  SceShaccCgExt
  taihen_stub
  SceShaccCg_stub
  SceGxm_stub
  SceDisplay_stub
  SceCtrl_stub
  SceAudio_stub
  ScePower_stub
  SceAppMgr_stub
  SceAppUtil_stub
  SceCommonDialog_stub
  SceSysmodule_stub
  SceIofilemgr_stub
  SceKernelDmacMgr_stub
  SceKernelThreadMgr_stub
  SceProcessmgr_stub
  SceRazorCapture_stub
  SceLibKernel_stub
  m
  c
)

vita_create_self(${PROJECT_NAME}.self ${PROJECT_NAME} UNSAFE)
vita_create_vpk(${PROJECT_NAME}.vpk ${VITA_TITLEID} ${PROJECT_NAME}.self
  VERSION ${VITA_VERSION}
  NAME "${VITA_APP_NAME}"
  FILE sce_sys/icon0.png sce_sys/icon0.png
  FILE sce_sys/livearea/contents/template.xml sce_sys/livearea/contents/template.xml
  FILE sce_sys/livearea/contents/bg.png sce_sys/livearea/contents/bg.png
  FILE sce_sys/livearea/contents/startup.png sce_sys/livearea/contents/startup.png
)
