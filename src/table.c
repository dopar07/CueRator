/*
 * table.c — 당구대 규격, 당구대(천) 찾기, 모서리 정리
 * 담당: 이승식
 *
 * 자동 모서리 찾기 순서
 *   1) 사진 가운데에서 가장 많이 나오는 "진한" 색 = 천 색
 *   2) 사진을 작은 칸(최대 400칸)으로 나눠 천 색인 칸 표시
 *   3) 천 칸끼리 이어진 덩어리 중 가장 큰 것 = 당구대
 *   4) 그 덩어리 테두리 위에서 "넓이가 가장 큰 사각형"이 되는 4점 = 모서리
 * 자동으로 못 찾거나 틀리면 화면에서 직접 4점을 찍는다.
 */
#include "table.h"
#include "bmp.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#define GRID_MAX     400    /* 자동 모서리 찾기용 칸 수 (긴 변 기준) */
#define CHROMA_TOL   0.12   /* 천 색 판단: 색 비율 차이 허용치 */
#define BRIGHT_MIN   0.40   /* 천 색 판단: 밝기 비율 허용 범위 */
#define BRIGHT_MAX   2.00
#define CLOTH_SAT_MIN 40    /* 천은 파랑/초록처럼 색이 진하다 (최대-최소 차이) */

void table_default(Table* t)
{
    t->length = 2.240;   /* 4구 중대 플레이 면 */
    t->width = 1.120;
    t->ball_radius = 0.03275; /* 지름 65.5 mm */
    t->cushion_width = 0.050;
    t->mu_slide = 0.20;
    t->mu_roll = 0.012;
    t->mu_spin = 0.044;
    t->ball_restitution = 0.94;
    t->cushion_restitution = 0.75;
    t->cushion_friction = 0.20;
}

/* ---------- 천 색 ---------- */

int table_is_cloth(const unsigned char* rgb, const unsigned char cloth[3])
{
    double s1 = (double)rgb[0] + rgb[1] + rgb[2];
    double s2 = (double)cloth[0] + cloth[1] + cloth[2];
    double ratio, diff;
    int i;

    if (s1 < 40.0 || s2 < 1.0)
        return 0;
    ratio = s1 / s2;                      /* 밝기 차이 (조명 그늘은 허용) */
    if (ratio < BRIGHT_MIN || ratio > BRIGHT_MAX)
        return 0;
    diff = 0.0;                           /* 색 비율 차이 */
    for (i = 0; i < 3; i++)
        diff += fabs(rgb[i] / s1 - cloth[i] / s2);
    return diff < CHROMA_TOL;
}

int table_find_cloth_color(const Image* photo, unsigned char cloth[3])
{
    /* 색을 8x8x8 칸으로 나눈 히스토그램에서 가장 많은 칸을 고른다 */
    static long count[512];
    static double sum[512][3];
    int x, y, i, best = 0;
    int x0 = photo->width / 4, x1 = photo->width * 3 / 4;
    int y0 = photo->height / 4, y1 = photo->height * 3 / 4;
    int step = photo->width / 300 + 1;
    double rs = 0, gs = 0, bs = 0;
    long n = 0;

    memset(count, 0, sizeof count);
    memset(sum, 0, sizeof sum);
    for (y = y0; y < y1; y += step)
        for (x = x0; x < x1; x += step) {
            unsigned char* p = image_at(photo, x, y);
            int bin = (p[0] / 32) * 64 + (p[1] / 32) * 8 + (p[2] / 32);
            int mx = p[0], mn = p[0];
            if (p[1] > mx) mx = p[1];
            if (p[2] > mx) mx = p[2];
            if (p[1] < mn) mn = p[1];
            if (p[2] < mn) mn = p[2];
            if (mx - mn < CLOTH_SAT_MIN)   /* 회색·흰색·검정(바닥, 벽, 흰공)은 천이 아니다 */
                continue;
            count[bin]++;
            sum[bin][0] += p[0];
            sum[bin][1] += p[1];
            sum[bin][2] += p[2];
        }
    for (i = 1; i < 512; i++)
        if (count[i] > count[best])
            best = i;
    if (count[best] < 50)
        return -1;
    for (i = 0; i < 3; i++)
        cloth[i] = (unsigned char)(sum[best][i] / count[best]);

    /* 한 번 더: 천 색과 비슷한 픽셀만 평균 */
    for (y = y0; y < y1; y += step)
        for (x = x0; x < x1; x += step) {
            unsigned char* p = image_at(photo, x, y);
            if (table_is_cloth(p, cloth)) {
                rs += p[0];
                gs += p[1];
                bs += p[2];
                n++;
            }
        }
    if (n < 50)
        return -1;
    cloth[0] = (unsigned char)(rs / n);
    cloth[1] = (unsigned char)(gs / n);
    cloth[2] = (unsigned char)(bs / n);
    return 0;
}

/* ---------- 자동 모서리 찾기 ---------- */

/* 사각형 넓이 (사진에서 시계 방향이면 양수) */
static double quad_area(const Point q[4])
{
    double s = 0.0;
    int i;
    for (i = 0; i < 4; i++) {
        const Point* a = &q[i], * b = &q[(i + 1) % 4];
        s += a->x * b->y - b->x * a->y;
    }
    return s * 0.5;
}

static double dist(Point a, Point b)
{
    return hypot(a.x - b.x, a.y - b.y);
}

int table_find_corners(const Image* photo, const unsigned char cloth[3], Point corners[4])
{
    int step, gw, gh, n, i, k, iter;
    int best_label = 0, best_size = 0, label_count = 0;
    int* label, * queue, * edge;
    int edge_count = 0;
    Point q[4];
    double s_min = 1e9, s_max = -1e9, d_min = 1e9, d_max = -1e9;

    step = (photo->width > photo->height ? photo->width : photo->height) / GRID_MAX;
    if (step < 1)
        step = 1;
    gw = photo->width / step;
    gh = photo->height / step;
    n = gw * gh;

    label = (int*)calloc((size_t)n, sizeof(int));
    queue = (int*)malloc(sizeof(int) * (size_t)n);
    edge = (int*)malloc(sizeof(int) * (size_t)n);
    if (label == NULL || queue == NULL || edge == NULL) {
        free(label); free(queue); free(edge);
        return -1;
    }

    /* 천 칸 = -1, 아니면 0 */
    for (i = 0; i < n; i++) {
        int gx = i % gw, gy = i / gw;
        unsigned char* p = image_at(photo, gx * step + step / 2, gy * step + step / 2);
        label[i] = table_is_cloth(p, cloth) ? -1 : 0;
    }

    /* 이어진 천 덩어리마다 번호를 붙이고 가장 큰 것 고르기 (너비 우선 탐색) */
    for (i = 0; i < n; i++) {
        int head = 0, tail = 0;
        if (label[i] != -1)
            continue;
        label_count++;
        label[i] = label_count;
        queue[tail++] = i;
        while (head < tail) {
            int c = queue[head++];
            int cx = c % gw, cy = c / gw;
            int nb[4], j;
            nb[0] = cx > 0 ? c - 1 : -1;
            nb[1] = cx < gw - 1 ? c + 1 : -1;
            nb[2] = cy > 0 ? c - gw : -1;
            nb[3] = cy < gh - 1 ? c + gw : -1;
            for (j = 0; j < 4; j++)
                if (nb[j] >= 0 && label[nb[j]] == -1) {
                    label[nb[j]] = label_count;
                    queue[tail++] = nb[j];
                }
        }
        if (tail > best_size) {
            best_size = tail;
            best_label = label_count;
        }
    }

    if (best_size < n / 50) {   /* 사진의 2%도 안 되면 당구대가 아니다 */
        free(label); free(queue); free(edge);
        return -1;
    }

    /* 덩어리의 테두리 칸만 모으고, 대각선 방향 끝점으로 첫 모서리 추정 */
    for (i = 0; i < n; i++) {
        int gx = i % gw, gy = i / gw;
        int inner;
        double s, d;
        if (label[i] != best_label)
            continue;
        inner = gx > 0 && gx < gw - 1 && gy > 0 && gy < gh - 1 &&
            label[i - 1] == best_label && label[i + 1] == best_label &&
            label[i - gw] == best_label && label[i + gw] == best_label;
        if (inner)
            continue;
        edge[edge_count++] = i;
        s = gx + gy;
        d = gx - gy;
        if (s < s_min) { s_min = s; q[0].x = gx; q[0].y = gy; }  /* 왼쪽 위 */
        if (d > d_max) { d_max = d; q[1].x = gx; q[1].y = gy; }  /* 오른쪽 위 */
        if (s > s_max) { s_max = s; q[2].x = gx; q[2].y = gy; }  /* 오른쪽 아래 */
        if (d < d_min) { d_min = d; q[3].x = gx; q[3].y = gy; }  /* 왼쪽 아래 */
    }

    /* 모서리를 하나씩 옮겨 보며 사각형 넓이가 커지면 바꾼다 */
    for (iter = 0; iter < 20; iter++) {
        int changed = 0;
        for (k = 0; k < 4; k++) {
            double best_area = quad_area(q);
            Point keep = q[k];
            for (i = 0; i < edge_count; i++) {
                double a;
                q[k].x = edge[i] % gw;
                q[k].y = edge[i] / gw;
                a = quad_area(q);
                if (a > best_area + 1e-9) {
                    best_area = a;
                    keep = q[k];
                    changed = 1;
                }
            }
            q[k] = keep;
        }
        if (!changed)
            break;
    }

    free(label); free(queue); free(edge);

    if (quad_area(q) < n * 0.02)
        return -1;

    for (k = 0; k < 4; k++) {
        corners[k].x = (q[k].x + 0.5) * step;
        corners[k].y = (q[k].y + 0.5) * step;
    }

    /* 0→1 이 긴 쿠션이 되도록 (사진에서 더 길어 보이는 쪽을 긴 쿠션으로 추정) */
    if (dist(corners[0], corners[1]) + dist(corners[2], corners[3]) <
        dist(corners[1], corners[2]) + dist(corners[3], corners[0])) {
        Point first = corners[0];
        corners[0] = corners[3];
        corners[3] = corners[2];
        corners[2] = corners[1];
        corners[1] = first;
    }
    return 0;
}

/* ---------- 직접 찍은 모서리 정리 ---------- */

void table_fix_corner_order(Point c[4])
{
    Point center = { 0, 0 }, sorted[4];
    double ang[4];
    int idx[4] = { 0, 1, 2, 3 };
    int i, j, p0 = 0, p1 = 0, start;

    for (i = 0; i < 4; i++) {
        center.x += c[i].x / 4.0;
        center.y += c[i].y / 4.0;
    }
    /* 사진 좌표는 y가 아래로 커지므로 각도가 커지는 순서 = 화면에서 시계 방향 */
    for (i = 0; i < 4; i++)
        ang[i] = atan2(c[i].y - center.y, c[i].x - center.x);
    for (i = 0; i < 4; i++)
        for (j = i + 1; j < 4; j++)
            if (ang[idx[j]] < ang[idx[i]]) {
                int tmp = idx[i];
                idx[i] = idx[j];
                idx[j] = tmp;
            }
    for (i = 0; i < 4; i++) {
        if (idx[i] == 0) p0 = i;
        if (idx[i] == 1) p1 = i;
    }
    /* 처음 찍은 두 점(긴 쿠션)이 0→1 이 되도록 시작점 고르기 */
    if (p0 == (p1 + 1) % 4)
        start = p1;
    else
        start = p0;
    for (i = 0; i < 4; i++)
        sorted[i] = c[idx[(start + i) % 4]];
    for (i = 0; i < 4; i++)
        c[i] = sorted[i];
}

void table_corner_targets(const Table* t, int outer, Point dst[4])
{
    double e = outer ? t->cushion_width : 0.0;
    /* 사진에서 시계 방향 = 위에서 본 당구대에서도 시계 방향 */
    dst[0].x = -e;            dst[0].y = t->width + e;   /* 0번: 왼쪽 위 */
    dst[1].x = t->length + e; dst[1].y = t->width + e;   /* 1번: 오른쪽 위 */
    dst[2].x = t->length + e; dst[2].y = -e;             /* 2번: 오른쪽 아래 */
    dst[3].x = -e;            dst[3].y = -e;             /* 3번: 왼쪽 아래 (원점) */
}

/* ---------- 공 위치 검사 ---------- */

int table_check_balls(const Table* t, const Point pos[BALL_COUNT])
{
    double R = t->ball_radius;
    int i, j;
    for (i = 0; i < BALL_COUNT; i++)
        if (pos[i].x < R || pos[i].x > t->length - R ||
            pos[i].y < R || pos[i].y > t->width - R)
            return -1;
    for (i = 0; i < BALL_COUNT; i++)
        for (j = i + 1; j < BALL_COUNT; j++) {
            double dx = pos[i].x - pos[j].x, dy = pos[i].y - pos[j].y;
            if (dx * dx + dy * dy < 4.0 * R * R * 0.999)
                return -2;
        }
    return 0;
}

void table_clamp_balls(const Table* t, Point pos[BALL_COUNT])
{
    double R = t->ball_radius * 1.001;
    int i;
    for (i = 0; i < BALL_COUNT; i++) {
        if (pos[i].x < R) pos[i].x = R;
        if (pos[i].x > t->length - R) pos[i].x = t->length - R;
        if (pos[i].y < R) pos[i].y = R;
        if (pos[i].y > t->width - R) pos[i].y = t->width - R;
    }
}
