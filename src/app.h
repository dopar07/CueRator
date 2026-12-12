/* app.h — 전체 흐름 (사진 → 원근 보정 → 공 찾기 → 샷 추천)   담당: 이찬민 */
#ifndef APP_H
#define APP_H

#include "cuerater.h"

void app_init(App *app);
void app_free(App *app);

int  app_load_photo(App *app, const char *path);   /* 사진 열고 모서리 자동 찾기 */
int  app_auto_corners(App *app);
void app_set_corners(App *app, const Point clicked[4]);  /* 직접 찍은 모서리 */
void app_rotate_corners(App *app);   /* 긴 쿠션/짧은 쿠션 방향 바꾸기 */
int  app_analyze(App *app);          /* 원근 보정 + 공 찾기 + 샷 추천. 0 = 성공 */

/* 추천 결과를 글로 (UTF-8) */
void app_result_text(const App *app, char *buf, int size);

#endif
