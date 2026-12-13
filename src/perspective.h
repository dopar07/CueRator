#pragma once
/* perspective.h — 원근 보정 (호모그래피)   담당: 이승식 */
#ifndef PERSPECTIVE_H
#define PERSPECTIVE_H

#include "cuerater.h"

/* src[i] 를 dst[i] 로 옮기는 원근 변환을 구한다 (4쌍). 0 = 성공 */
int homography_compute(const Point src[4], const Point dst[4], Homography* H);
/* 역변환. 0 = 성공 */
int homography_inverse(const Homography* H, Homography* inv);
/* 점 하나 변환 */
Point homography_apply(const Homography* H, Point p);

/* 사진을 위에서 내려다본 영상으로 펴기. 0 = 성공 */
int perspective_make_top_view(const Image* photo, const Homography* table_to_photo,
    const Table* t, double px_per_m, TopView* top);

/* 위에서 본 영상 픽셀 <-> 당구대 좌표 */
Point top_to_table(const TopView* top, double px, double py);
Point table_to_top(const TopView* top, Point p);

#endif
