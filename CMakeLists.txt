cmake_minimum_required(VERSION 3.16)
project(CueRater C)

set(CMAKE_C_STANDARD 99)
set(CMAKE_C_STANDARD_REQUIRED ON)

# 분석 엔진 (GUI 없이 어디서나 빌드됨: PC 테스트, 나중에 Android NDK)
add_library(cuerater_core STATIC
    src/bmp.c          # 김민재
    src/table.c        # 이승식
    src/perspective.c  # 이승식
    src/ball.c         # 이서준
    src/shot.c         # 이찬민
    src/app.c          # 이찬민
)
target_include_directories(cuerater_core PUBLIC src)
if(WIN32)
    target_link_libraries(cuerater_core PUBLIC gdiplus)   # JPG/PNG 읽기 (윈도우 기본 기능)
endif()
if(MSVC)
    target_compile_options(cuerater_core PUBLIC /utf-8)
else()
    target_link_libraries(cuerater_core PUBLIC m)
    target_compile_options(cuerater_core PRIVATE -Wall -Wextra -O2)
endif()

if(NOT ANDROID)
    add_executable(cuerater src/main.c src/gui.c)   # main: 이찬민, gui: 김민재
    target_link_libraries(cuerater PRIVATE cuerater_core)
    if(WIN32)
        target_link_libraries(cuerater PRIVATE gdi32 comdlg32)
    endif()

    add_executable(test_all tests/test_all.c)       # 이승식
    target_link_libraries(test_all PRIVATE cuerater_core)
endif()
