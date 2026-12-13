@echo off
rem CueRater 빌드 (MinGW gcc 필요: https://winlibs.com 또는 MSYS2)
chcp 65001 > nul

set SRC=src\bmp.c src\table.c src\perspective.c src\ball.c src\shot.c src\app.c
set OPT=-std=c99 -O2 -Wall -Wextra

gcc %OPT% -o cuerater.exe %SRC% src\main.c src\gui.c -lgdi32 -lcomdlg32 -lgdiplus -lm
if errorlevel 1 goto fail

gcc %OPT% -o test_all.exe %SRC% tests\test_all.c -lgdiplus -lm
if errorlevel 1 goto fail

echo.
echo 빌드 성공: cuerater.exe, test_all.exe
echo   test_all.exe       테스트 실행 + 연습용 사진(sample_*.bmp) 만들기
echo   cuerater.exe       프로그램 실행
goto end

:fail
echo 빌드 실패
exit /b 1

:end
