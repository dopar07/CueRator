/*
 * ball.c — 공 찾기 (색 기반)
 * 담당: 이서준
 *
 * 순서
 *   1) 원근 보정된 영상(위에서 본 모습)의 픽셀마다 흰/노랑/빨강/기타로 분류
 *   2) 같은 색끼리 이어진 덩어리를 찾는다 (스택을 쓴 영역 채우기)
 *   3) 공 하나 넓이(πr²)와 비슷한 덩어리만 남긴다
 *      (빨간공의 반사광 같은 작은 흰 점은 여기서 걸러진다)
 *   4) 흰색·노란색은 가장 큰 덩어리 1개, 빨간색은 2개를 고르고
 *      덩어리의 무게중심을 공 중심으로 쓴다.
 *
 * 원근 보정을 먼저 하기 때문에 사진을 어느 쪽에서 찍든 공 크기가
 * 일정해지고(약 13픽셀 반지름), 넓이 기준 하나로 공을 골라낼 수 있다.
 * 조명이 많이 다르면 아래 색 기준값을 조정한다.
 */
#include "ball.h"
#include "bmp.h"
#include "perspective.h"

#include <stdlib.h>
#include <string.h>

#define PI 3.14159265358979323846

/* 색 기준값 (조명에 따라 조정) */
#define WHITE_MIN       110   /* 흰공: R,G,B 모두 이 값 이상 */
#define WHITE_SPREAD     45   /* 흰공: 가장 큰 값 - 가장 작은 값 이 이하 */
#define YELLOW_R_MIN    100
#define RED_R_MIN        80

#define AREA_MIN_RATIO  0.25  /* 공 넓이의 25% ~ 400% 인 덩어리만 공으로 본다 */
#define AREA_MAX_RATIO  4.0

#define MAX_BLOBS 256

typedef struct {
    int color;
    long area;
    double cx, cy;   /* 무게중심 (위에서 본 영상 픽셀) */
} Blob;

const char *ball_name(int id)
{
    switch (id) {
    case BALL_WHITE:  return "흰공";
    case BALL_YELLOW: return "노란공";
    case BALL_RED1:   return "빨간공1";
    case BALL_RED2:   return "빨간공2";
    default:          return "?";
    }
}

int ball_color_class(const unsigned char *p)
{
    int r = p[0], g = p[1], b = p[2];
    int mx = r, mn = r;
    if (g > mx) mx = g;
    if (b > mx) mx = b;
    if (g < mn) mn = g;
    if (b < mn) mn = b;

    if (mn >= WHITE_MIN && mx - mn <= WHITE_SPREAD)
        return BALL_WHITE;
    if (r >= YELLOW_R_MIN && g * 100 >= r * 55 && b * 100 <= g * 55)
        return BALL_YELLOW;
    if (r >= RED_R_MIN && g * 2 < r && b * 2 < r)
        return BALL_RED1;
    return -1;
}

/* (sx, sy) 에서 시작해 같은 색으로 이어진 영역을 채우며 넓이와 중심을 구한다 */
static void fill_blob(const signed char *cls, unsigned char *done, int w, int h,
                      int sx, int sy, int *stack, Blob *blob)
{
    int top = 0;
    int color = cls[sy * w + sx];
    double sum_x = 0, sum_y = 0;

    blob->color = color;
    blob->area = 0;
    stack[top++] = sy * w + sx;
    done[sy * w + sx] = 1;

    while (top > 0) {
        int c = stack[--top];
        int x = c % w, y = c / w;
        int nb[4], j;

        blob->area++;
        sum_x += x;
        sum_y += y;

        nb[0] = x > 0     ? c - 1 : -1;
        nb[1] = x < w - 1 ? c + 1 : -1;
        nb[2] = y > 0     ? c - w : -1;
        nb[3] = y < h - 1 ? c + w : -1;
        for (j = 0; j < 4; j++)
            if (nb[j] >= 0 && !done[nb[j]] && cls[nb[j]] == color) {
                done[nb[j]] = 1;
                stack[top++] = nb[j];
            }
    }
    blob->cx = sum_x / blob->area;
    blob->cy = sum_y / blob->area;
}

int ball_detect(const TopView *top, const Table *t, Point pos[BALL_COUNT], int found[BALL_COUNT])
{
    const Image *img = &top->image;
    int w = img->width, h = img->height, n = w * h;
    signed char *cls;
    unsigned char *done;
    int *stack;
    Blob blobs[MAX_BLOBS];
    int blob_count = 0, i, x, y, count = 0;
    double r_px = t->ball_radius * top->px_per_m;
    double area_one = PI * r_px * r_px;
    int best_white = -1, best_yellow = -1, red_a = -1, red_b = -1;

    for (i = 0; i < BALL_COUNT; i++) {
        found[i] = 0;
        pos[i].x = pos[i].y = 0;
    }

    cls   = (signed char *)malloc((size_t)n);
    done  = (unsigned char *)calloc((size_t)n, 1);
    stack = (int *)malloc(sizeof(int) * (size_t)n);
    if (cls == NULL || done == NULL || stack == NULL) {
        free(cls); free(done); free(stack);
        return 0;
    }

    /* 1) 픽셀 색 분류 */
    for (y = 0; y < h; y++)
        for (x = 0; x < w; x++)
            cls[y * w + x] = (signed char)ball_color_class(image_at(img, x, y));

    /* 2~3) 덩어리 찾기 + 넓이로 거르기 */
    for (y = 0; y < h; y++)
        for (x = 0; x < w; x++) {
            Blob b;
            Point tp;
            if (done[y * w + x] || cls[y * w + x] < 0)
                continue;
            fill_blob(cls, done, w, h, x, y, stack, &b);
            if (b.area < area_one * AREA_MIN_RATIO || b.area > area_one * AREA_MAX_RATIO)
                continue;
            /* 중심이 플레이 면 밖(쿠션 위)이면 공이 아니다 */
            tp = top_to_table(top, b.cx, b.cy);
            if (tp.x < 0 || tp.x > t->length || tp.y < 0 || tp.y > t->width)
                continue;
            if (blob_count < MAX_BLOBS)
                blobs[blob_count++] = b;
        }
    free(cls); free(done); free(stack);

    /* 4) 색마다 가장 큰 덩어리 고르기 */
    for (i = 0; i < blob_count; i++) {
        Blob *b = &blobs[i];
        if (b->color == BALL_WHITE) {
            if (best_white < 0 || b->area > blobs[best_white].area) best_white = i;
        } else if (b->color == BALL_YELLOW) {
            if (best_yellow < 0 || b->area > blobs[best_yellow].area) best_yellow = i;
        } else {
            if (red_a < 0 || b->area > blobs[red_a].area) {
                red_b = red_a;
                red_a = i;
            } else if (red_b < 0 || b->area > blobs[red_b].area) {
                red_b = i;
            }
        }
    }

    {
        int pick[BALL_COUNT];
        pick[BALL_WHITE] = best_white;
        pick[BALL_YELLOW] = best_yellow;
        pick[BALL_RED1] = red_a;
        pick[BALL_RED2] = red_b;
        for (i = 0; i < BALL_COUNT; i++)
            if (pick[i] >= 0) {
                pos[i] = top_to_table(top, blobs[pick[i]].cx, blobs[pick[i]].cy);
                found[i] = 1;
                count++;
            }
    }
    return count;
}
