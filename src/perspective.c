/*
 * perspective.c — 원근 보정 (호모그래피)
 * 담당: 이승식
 *
 * 왜 필요한가?
 *   사진을 비스듬히 찍으면 직사각형 당구대가 사다리꼴로 보이고,
 *   먼 쪽 공 사이 거리는 짧게, 가까운 쪽은 길게 찍힌다.
 *   그래서 사진 픽셀을 그대로 쓰면 위치가 틀어진다.
 *
 * 어떻게 고치나?
 *   평면 위의 점은 아래 식 하나로 사진 <-> 당구대 좌표를 바꿀 수 있다.
 *       X = (h0 x + h1 y + h2) / (h6 x + h7 y + 1)
 *       Y = (h3 x + h4 y + h5) / (h6 x + h7 y + 1)
 *   모르는 수가 8개(h0~h7)이므로 대응점 4쌍(모서리 4개)이면 풀 수 있다.
 *   위 식을 정리하면 일차 연립방정식 8개가 되고, 가우스 소거법으로 푼다.
 *
 * 높이 문제
 *   사진에서 보이는 모서리는 쿠션 코(바닥에서 약 3.7cm)이고,
 *   공 중심 높이(3.3cm)와 거의 같다. 그래서 이 높이의 평면으로 변환하면
 *   공 모양 덩어리의 가운데가 곧 공 중심이 되어, 비스듬히 찍어도
 *   공이 카메라 반대쪽으로 밀려 보이는 오차가 거의 생기지 않는다.
 */
#include "perspective.h"
#include "bmp.h"

#include <math.h>

 /* n x (n+1) 확장 행렬 a 를 가우스 소거법으로 풀어 x 에 넣는다. 0 = 성공 */
static int solve_linear(double a[8][9], double x[8], int n)
{
    int col, row, k;

    for (col = 0; col < n; col++) {
        /* 1) 절댓값이 가장 큰 줄을 위로 (부분 피벗) */
        int pivot = col;
        for (row = col + 1; row < n; row++)
            if (fabs(a[row][col]) > fabs(a[pivot][col]))
                pivot = row;
        if (fabs(a[pivot][col]) < 1e-12)
            return -1;               /* 세 점이 한 직선 위에 있는 등 풀 수 없음 */
        if (pivot != col)
            for (k = 0; k <= n; k++) {
                double tmp = a[col][k];
                a[col][k] = a[pivot][k];
                a[pivot][k] = tmp;
            }
        /* 2) 아래 줄들에서 이 열을 0으로 */
        for (row = col + 1; row < n; row++) {
            double f = a[row][col] / a[col][col];
            for (k = col; k <= n; k++)
                a[row][k] -= f * a[col][k];
        }
    }
    /* 3) 뒤에서부터 대입 */
    for (row = n - 1; row >= 0; row--) {
        double s = a[row][n];
        for (k = row + 1; k < n; k++)
            s -= a[row][k] * x[k];
        x[row] = s / a[row][row];
    }
    return 0;
}

int homography_compute(const Point src[4], const Point dst[4], Homography* H)
{
    double a[8][9];
    double h[8];
    int i, k;

    for (i = 0; i < 4; i++) {
        double x = src[i].x, y = src[i].y;
        double X = dst[i].x, Y = dst[i].y;
        double* r1 = a[i * 2], * r2 = a[i * 2 + 1];
        /* h0 x + h1 y + h2 - h6 x X - h7 y X = X */
        r1[0] = x; r1[1] = y; r1[2] = 1; r1[3] = 0; r1[4] = 0; r1[5] = 0;
        r1[6] = -x * X; r1[7] = -y * X; r1[8] = X;
        /* h3 x + h4 y + h5 - h6 x Y - h7 y Y = Y */
        r2[0] = 0; r2[1] = 0; r2[2] = 0; r2[3] = x; r2[4] = y; r2[5] = 1;
        r2[6] = -x * Y; r2[7] = -y * Y; r2[8] = Y;
    }
    if (solve_linear(a, h, 8) != 0)
        return -1;
    for (k = 0; k < 8; k++)
        H->m[k] = h[k];
    H->m[8] = 1.0;
    return 0;
}

int homography_inverse(const Homography* H, Homography* inv)
{
    const double* m = H->m;
    double r[9], det;
    int k;

    /* 3x3 역행렬 = 수반행렬 / 행렬식 */
    r[0] = m[4] * m[8] - m[5] * m[7];
    r[1] = -(m[1] * m[8] - m[2] * m[7]);
    r[2] = m[1] * m[5] - m[2] * m[4];
    r[3] = -(m[3] * m[8] - m[5] * m[6]);
    r[4] = m[0] * m[8] - m[2] * m[6];
    r[5] = -(m[0] * m[5] - m[2] * m[3]);
    r[6] = m[3] * m[7] - m[4] * m[6];
    r[7] = -(m[0] * m[7] - m[1] * m[6]);
    r[8] = m[0] * m[4] - m[1] * m[3];
    det = m[0] * r[0] + m[1] * r[3] + m[2] * r[6];
    if (fabs(det) < 1e-15 || fabs(r[8]) < 1e-15)
        return -1;
    /* 마지막 값이 1이 되도록 나눈다 (전체 배율은 결과에 영향 없음) */
    for (k = 0; k < 9; k++)
        inv->m[k] = r[k] / r[8];
    return 0;
}

Point homography_apply(const Homography* H, Point p)
{
    const double* m = H->m;
    double w = m[6] * p.x + m[7] * p.y + m[8];
    Point out;
    if (fabs(w) < 1e-12)
        w = 1e-12;
    out.x = (m[0] * p.x + m[1] * p.y + m[2]) / w;
    out.y = (m[3] * p.x + m[4] * p.y + m[5]) / w;
    return out;
}

/* ---------- 위에서 본 영상 ---------- */

Point top_to_table(const TopView* top, double px, double py)
{
    Point p;
    p.x = (px + 0.5) / top->px_per_m - top->margin;
    p.y = top->table_width + top->margin - (py + 0.5) / top->px_per_m;
    return p;
}

Point table_to_top(const TopView* top, Point p)
{
    Point q;
    q.x = (p.x + top->margin) * top->px_per_m - 0.5;
    q.y = (top->table_width + top->margin - p.y) * top->px_per_m - 0.5;
    return q;
}

/* 사진에서 (x, y) 위치 색을 주변 4픽셀 섞어서 가져온다 (쌍선형 보간) */
static void sample_bilinear(const Image* img, double x, double y, unsigned char out[3])
{
    int x0 = (int)floor(x), y0 = (int)floor(y);
    double fx = x - x0, fy = y - y0;
    int c;

    if (x0 < 0 || y0 < 0 || x0 + 1 >= img->width || y0 + 1 >= img->height) {
        out[0] = out[1] = out[2] = 0;
        return;
    }
    for (c = 0; c < 3; c++) {
        double v00 = image_at(img, x0, y0)[c], v10 = image_at(img, x0 + 1, y0)[c];
        double v01 = image_at(img, x0, y0 + 1)[c], v11 = image_at(img, x0 + 1, y0 + 1)[c];
        double v = (v00 * (1 - fx) + v10 * fx) * (1 - fy) + (v01 * (1 - fx) + v11 * fx) * fy;
        out[c] = (unsigned char)(v + 0.5);
    }
}

int perspective_make_top_view(const Image* photo, const Homography* table_to_photo,
    const Table* t, double px_per_m, TopView* top)
{
    int w, h, x, y;

    top->px_per_m = px_per_m;
    top->margin = t->cushion_width;
    top->table_width = t->width;
    w = (int)((t->length + 2 * top->margin) * px_per_m + 0.5);
    h = (int)((t->width + 2 * top->margin) * px_per_m + 0.5);
    if (image_create(&top->image, w, h) != 0)
        return -1;

    /* 결과 영상의 픽셀마다 "사진의 어디였나"를 거꾸로 찾아 색을 가져온다
       (앞으로 옮기면 빈 구멍이 생기므로 거꾸로 찾는 방식을 쓴다) */
    for (y = 0; y < h; y++)
        for (x = 0; x < w; x++) {
            Point tp = top_to_table(top, x, y);
            Point pp = homography_apply(table_to_photo, tp);
            sample_bilinear(photo, pp.x, pp.y, image_at(&top->image, x, y));
        }
    return 0;
}
