/* gui.h — 결과 화면 (Win32 API)   담당: 김민재 */
#ifndef GUI_H
#define GUI_H

#include "cuerater.h"

/* 창을 띄우고 닫힐 때까지 실행. photo_path 가 NULL 이 아니면 처음에 연다. */
int gui_run(App *app, const char *photo_path);

#endif
