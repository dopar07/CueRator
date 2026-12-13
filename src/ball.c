/*
 * ball.c — 공 찾기 (색 기반)
 * 담당: 이서준
 *
 * 순서
 *   1) 원근 보정된 영상(위에서 본 모습)의 픽셀마다 흰/노랑/빨강/기타로 분류
 *   2) 공 하나 크기의 네모를 영상 위에서 옮겨 가며, 네모 안이 그 색으로
 *      얼마나 꽉 차 있는지(채움 비율)를 잰다.
 *      - 공: 네모가 거의 꽉 찬다 (90% 이상)
 *      - 큐대, 가는 선, 반사광: 일부만 차서 비율이 낮다 → 공으로 고르지 않는다
 *      (큐대가 공에 닿아 있어도 공 자리의 네모는 꽉 차므로 공을 놓치지 않는다)
 *   3) 흰색·노란색은 비율이 가장 높은 자리 1곳, 빨간색은 서로 떨어진 2곳을 고른다.
 *   4) 공 중심: 그 자리에서 이어진 같은 색 덩어리가 공 하나 크기면 덩어리 전체의 무게중심.
 *      큐대나 선이 붙어 덩어리가 너무 크면 공 둘레 원 안의 무게중심만 쓴다.
 *
 * 네모 안 개수는 "누적 합 표"(integral image)로 덧셈 4번에 구한다.
 * 원근 보정을 먼저 하기 때문에 사진을 어느 쪽에서 찍든 공 크기가 일정하다(반지름 약 13픽셀).
 * 조명이 많이 다르면 아래 색 기준값을 조정한다.
 */
#include "ball.h"
#include "bmp.h"
#include "perspective.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

/* 색 기준값 (조명에 따라 조정) */
#define WHITE_MIN       110   /* 흰공: R,G,B 모두 이 값 이상 */
#define WHITE_SPREAD     45   /* 흰공: 가장 큰 값 - 가장 작은 값 이 이하 */
#define YELLOW_R_MIN    100
#define RED_R_MIN        80

#define MIN_FILL        0.45  /* 네모 안이 이 비율 이상 그 색이어야 공으로 본다 */
#define AREA_MAX_RATIO  4.0   /* 덩어리가 공 넓이의 4배를 넘으면 무언가 붙어 있는 것 */
#define PI 3.14159265358979323846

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

/* 색 하나의 누적 합 표: sum[y][x] = (0,0)~(x-1,y-1) 사각형 안의 그 색 픽셀 수. 크기 (w+1) x (h+1) */
static void build_sum(const signed char *cls, int w, int h, int color, int *sum)
{
    int x, y, W = w + 1;
    for (x = 0; x <= w; x++)
        sum[x] = 0;
    for (y = 1; y <= h; y++) {
        int row = 0;
        sum[y * W] = 0;
        for (x = 1; x <= w; x++) {
            row += cls[(y - 1) * w + (x - 1)] == color;
            sum[y * W + x] = sum[(y - 1) * W + x] + row;
        }
    }
}

/* 가운데 (x, y), 한 변 2*half+1 인 네모 안의 그 색 픽셀 수 */
static long box_count(const int *sum, int w, int x, int y, int half)
{
    int W = w + 1, x0 = x - half, y0 = y - half, x1 = x + half + 1, y1 = y + half + 1;
    return (long)sum[y1 * W + x1] - sum[y0 * W + x1] - sum[y1 * W + x0] + sum[y0 * W + x0];
}

/* 채움 비율이 가장 높은 자리 (플레이 면 안). avoid_x >= 0 이면 그 둘레 avoid_r 안은 건너뛴다.
 * 찾으면 1 */
static int best_spot(const int *sum, int w, int h, int half, const TopView *top, const Table *t,
                     double avoid_x, double avoid_y, double avoid_r, int *bx, int *by)
{
    double best = MIN_FILL, box = (2.0 * half + 1) * (2.0 * half + 1);
    int x, y, ok = 0;
    for (y = half; y < h - half; y++)
        for (x = half; x < w - half; x++) {
            double fill = box_count(sum, w, x, y, half) / box;
            Point tp;
            if (fill <= best)
                continue;
            if (avoid_x >= 0 && hypot(x - avoid_x, y - avoid_y) < avoid_r)
                continue;
            tp = top_to_table(top, x, y);   /* 중심이 쿠션 위면 공이 아니다 */
            if (tp.x < 0 || tp.x > t->length || tp.y < 0 || tp.y > t->width)
                continue;
            best = fill;
            *bx = x;
            *by = y;
            ok = 1;
        }
    return ok;
}

/* (sx, sy) 에서 이어진 color 덩어리의 넓이와 무게중심. 넓이가 max_area 를 넘으면 0 을 돌려준다 */
static int blob_center(const signed char *cls, int w, int h, int color, int sx, int sy, double max_area,
                       double *cx, double *cy)
{
    unsigned char *done = (unsigned char *)calloc((size_t)w * h, 1);
    int *stack = (int *)malloc(sizeof(int) * (size_t)w * h);
    long area = 0;
    double sum_x = 0, sum_y = 0;
    int top = 0, ok = 0;

    if (done != NULL && stack != NULL && cls[sy * w + sx] == color) {
        stack[top++] = sy * w + sx;
        done[sy * w + sx] = 1;
        while (top > 0 && area <= max_area) {
            int c = stack[--top], x = c % w, y = c / w, nb[4], j;
            area++;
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
        if (area <= max_area) {
            *cx = sum_x / area;
            *cy = sum_y / area;
            ok = 1;
        }
    }
    free(done);
    free(stack);
    return ok;
}

/* (cx, cy) 둘레 반지름 r 안의 그 색 픽셀 무게중심으로 공 중심을 다듬는다 */
static void refine_center(const signed char *cls, int w, int h, int color, double r, double *cx, double *cy)
{
    int pass, x, y;
    for (pass = 0; pass < 2; pass++) {
        double sx = 0, sy = 0;
        long n = 0;
        int x0 = (int)(*cx - r), x1 = (int)(*cx + r) + 1, y0 = (int)(*cy - r), y1 = (int)(*cy + r) + 1;
        if (x0 < 0) x0 = 0;
        if (y0 < 0) y0 = 0;
        if (x1 > w) x1 = w;
        if (y1 > h) y1 = h;
        for (y = y0; y < y1; y++)
            for (x = x0; x < x1; x++)
                if (cls[y * w + x] == color && hypot(x - *cx, y - *cy) <= r) {
                    sx += x;
                    sy += y;
                    n++;
                }
        if (n == 0)
            return;
        *cx = sx / n;
        *cy = sy / n;
    }
}

int ball_detect(const TopView *top, const Table *t, Point pos[BALL_COUNT], int found[BALL_COUNT])
{
    const Image *img = &top->image;
    int w = img->width, h = img->height, n = w * h;
    double r_px = t->ball_radius * top->px_per_m;
    int half = (int)(r_px * 0.7);   /* 공(원) 안에 꼭 들어가는 네모 */
    signed char *cls;
    int *sum;
    int i, x, y, count = 0;
    /* 찾을 공: 흰공, 노란공, 빨간공 2개 (빨간공 두 번째는 첫 번째와 떨어진 자리) */
    static const int want_color[BALL_COUNT] = { BALL_WHITE, BALL_YELLOW, BALL_RED1, BALL_RED1 };

    for (i = 0; i < BALL_COUNT; i++) {
        found[i] = 0;
        pos[i].x = pos[i].y = 0;
    }
    if (half < 1)
        return 0;

    cls = (signed char *)malloc((size_t)n);
    sum = (int *)malloc(sizeof(int) * (size_t)(w + 1) * (h + 1));
    if (cls == NULL || sum == NULL) {
        free(cls);
        free(sum);
        return 0;
    }

    /* 1) 픽셀 색 분류 */
    for (y = 0; y < h; y++)
        for (x = 0; x < w; x++)
            cls[y * w + x] = (signed char)ball_color_class(image_at(img, x, y));

    /* 2~3) 색마다 채움 비율이 가장 높은 자리 */
    for (i = 0; i < BALL_COUNT; i++) {
        int bx, by;
        double cx, cy, ax = -1, ay = -1;
        if (i == BALL_RED2) {
            if (!found[BALL_RED1])
                break;
            ax = (pos[BALL_RED1].x + top->margin) * top->px_per_m - 0.5;   /* 빨간공1 자리 (영상 픽셀) */
            ay = (top->table_width + top->margin - pos[BALL_RED1].y) * top->px_per_m - 0.5;
        }
        if (i != BALL_RED2)
            build_sum(cls, w, h, want_color[i], sum);
        if (!best_spot(sum, w, h, half, top, t, ax, ay, r_px * 1.6, &bx, &by))
            continue;
        /* 공 가운데에서 가장 가까운 그 색 픽셀에서 덩어리를 채운다 */
        if (!blob_center(cls, w, h, want_color[i], bx, by, PI * r_px * r_px * AREA_MAX_RATIO, &cx, &cy)) {
            cx = bx;
            cy = by;
            refine_center(cls, w, h, want_color[i], r_px * 1.1, &cx, &cy);
        }
        pos[i] = top_to_table(top, cx, cy);
        found[i] = 1;
        count++;
    }
    free(cls);
    free(sum);
    return count;
}
