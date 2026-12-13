/* ball.h — 공 찾기 (색 기반)   담당: 이서준 */
#ifndef BALL_H
#define BALL_H

#include "cuerater.h"

const char *ball_name(int id);

/* 픽셀 색 분류: BALL_WHITE, BALL_YELLOW, BALL_RED1(빨강), 해당 없음 = -1 */
int ball_color_class(const unsigned char *rgb);

/* 원근 보정된 영상에서 공 4개를 찾는다.
 * pos 에 당구대 좌표, found[i] = 1 이면 찾음. 찾은 개수를 돌려준다. */
int ball_detect(const TopView *top, const Table *t, Point pos[BALL_COUNT], int found[BALL_COUNT]);

#endif
