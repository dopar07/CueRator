#pragma once
/* table.h — 당구대 규격, 당구대(천) 찾기, 모서리 정리   담당: 이승식 */
#ifndef TABLE_H
#define TABLE_H

#include "cuerater.h"

void table_default(Table* t);    /* 4구 중대 기본값 */

/* 사진 가운데 부분에서 당구대 천 색을 구한다. 0 = 성공 */
int table_find_cloth_color(const Image* photo, unsigned char cloth[3]);
/* rgb 가 천 색이면 1 */
int table_is_cloth(const unsigned char* rgb, const unsigned char cloth[3]);

/* 천 영역의 바깥 경계 모서리 4개를 자동으로 찾는다. 0 = 성공
 * 순서: 사진에서 시계 방향, 0→1 이 긴 쿠션 (추정) */
int table_find_corners(const Image* photo, const unsigned char cloth[3], Point corners[4]);

/* 사용자가 찍은 4점을 시계 방향으로 맞춘다 (0→1 긴 쿠션은 그대로 유지) */
void table_fix_corner_order(Point corners[4]);

/* 모서리 4개가 당구대 좌표의 어디에 해당하는지
 * outer = 1 이면 천 바깥 경계(쿠션 폭만큼 바깥), 0 이면 쿠션 코 모서리 */
void table_corner_targets(const Table* t, int outer, Point dst[4]);

/* 공 위치 검사: 0 정상, -1 당구대 밖, -2 공끼리 겹침 */
int table_check_balls(const Table* t, const Point pos[BALL_COUNT]);
/* 측정 오차로 쿠션에 살짝 파묻힌 공을 안쪽으로 밀어 넣는다 */
void table_clamp_balls(const Table* t, Point pos[BALL_COUNT]);

#endif
