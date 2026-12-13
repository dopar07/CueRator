/*
 * test_all.c — 자동 테스트 + 가짜 당구대 사진 만들기
 * 담당: 이승식
 *
 * 실제 사진은 공의 "정답 위치"를 모르기 때문에, 위치를 아는 가상 당구대를
 * 가상 카메라로 비스듬히 찍은 사진을 직접 만들어(광선 추적) 검사한다.
 *   - 카메라를 여러 위치에 두고 찍어도 공 위치 오차가 작아야 원근 보정 성공
 *   - 만든 사진은 sample_front.bmp, sample_corner.bmp 로 저장 → GUI 연습용
 */
#include "../src/app.h"
#include "../src/ball.h"
#include "../src/bmp.h"
#include "../src/perspective.h"
#include "../src/shot.h"
#include "../src/table.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#include <windows.h>
#endif

#define CUSHION_H 0.037   /* 쿠션 코 높이 (m) */
#define RAIL_W    0.12    /* 나무 레일 폭 (m) */

static int g_fail = 0;

static void check(int ok, const char* name)
{
    printf("[%s] %s\n", ok ? "통과" : "실패", name);
    if (!ok) g_fail++;
}

/* ---------- 3차원 벡터 ---------- */

typedef struct { double x, y, z; } Vec3;

static Vec3 v3(double x, double y, double z) { Vec3 v; v.x = x; v.y = y; v.z = z; return v; }
static Vec3 vsub(Vec3 a, Vec3 b) { return v3(a.x - b.x, a.y - b.y, a.z - b.z); }
static Vec3 vadd(Vec3 a, Vec3 b) { return v3(a.x + b.x, a.y + b.y, a.z + b.z); }
static Vec3 vmul(Vec3 a, double k) { return v3(a.x * k, a.y * k, a.z * k); }
static double vdot(Vec3 a, Vec3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
static Vec3 vcross(Vec3 a, Vec3 b)
{
    return v3(a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x);
}
static Vec3 vnorm(Vec3 a) { return vmul(a, 1.0 / sqrt(vdot(a, a))); }

/* ---------- 가상 카메라 ---------- */

typedef struct {
    Vec3 pos, fwd, right, up;
    double f, cx, cy;
    int w, h;
} Camera;

static Camera camera_look(Vec3 pos, Vec3 target, double f, int w, int h)
{
    Camera c;
    c.pos = pos;
    c.fwd = vnorm(vsub(target, pos));
    c.right = vnorm(vcross(c.fwd, v3(0, 0, 1)));
    c.up = vcross(c.right, c.fwd);
    c.f = f;
    c.w = w;
    c.h = h;
    c.cx = w / 2.0;
    c.cy = h / 2.0;
    return c;
}

static Point camera_project(const Camera* c, Vec3 p)
{
    Vec3 d = vsub(p, c->pos);
    double z = vdot(d, c->fwd);
    Point q;
    q.x = c->cx + c->f * vdot(d, c->right) / z;
    q.y = c->cy - c->f * vdot(d, c->up) / z;
    return q;
}

static void set_rgb(unsigned char* p, double r, double g, double b)
{
    p[0] = (unsigned char)(r > 255 ? 255 : r);
    p[1] = (unsigned char)(g > 255 ? 255 : g);
    p[2] = (unsigned char)(b > 255 ? 255 : b);
}

/* 광선 추적으로 사진 만들기: 공(구) / 쿠션·레일(높이 CUSHION_H 평면) / 천(바닥) / 바닥 */
static void render_photo(const Camera* c, const Table* t, const Point balls[BALL_COUNT], Image* img)
{
    static const double colors[BALL_COUNT][3] = {
        { 235, 235, 225 }, { 235, 190, 30 }, { 200, 30, 30 }, { 200, 30, 30 }
    };
    Vec3 light = vnorm(v3(0.3, 0.2, 1.0));
    double R = t->ball_radius, L = t->length, W = t->width, cw = t->cushion_width;
    int px, py, i;

    image_create(img, c->w, c->h);
    for (py = 0; py < c->h; py++)
        for (px = 0; px < c->w; px++) {
            unsigned char* out = image_at(img, px, py);
            Vec3 dir = vnorm(vadd(vadd(vmul(c->fwd, c->f), vmul(c->right, px + 0.5 - c->cx)),
                vmul(c->up, c->cy - (py + 0.5))));
            double best_t = 1e9;
            int best_ball = -1;
            Vec3 hit;

            /* 공 */
            for (i = 0; i < BALL_COUNT; i++) {
                Vec3 oc = vsub(c->pos, v3(balls[i].x, balls[i].y, R));
                double b = vdot(oc, dir), cc = vdot(oc, oc) - R * R, disc = b * b - cc;
                if (disc > 0) {
                    double tt = -b - sqrt(disc);
                    if (tt > 0 && tt < best_t) { best_t = tt; best_ball = i; }
                }
            }
            /* 쿠션 윗면 높이의 평면 */
            if (dir.z < 0) {
                double t1 = (CUSHION_H - c->pos.z) / dir.z;
                Vec3 p1 = vadd(c->pos, vmul(dir, t1));
                int in_play = p1.x >= 0 && p1.x <= L && p1.y >= 0 && p1.y <= W;
                int in_cushion = p1.x >= -cw && p1.x <= L + cw && p1.y >= -cw && p1.y <= W + cw;
                int in_rail = p1.x >= -cw - RAIL_W && p1.x <= L + cw + RAIL_W &&
                    p1.y >= -cw - RAIL_W && p1.y <= W + cw + RAIL_W;
                if (!in_play && in_rail && t1 < best_t) {
                    if (in_cushion) set_rgb(out, 35, 80, 170);
                    else set_rgb(out, 110, 70, 40);
                    continue;
                }
                if (in_play) {
                    double t0 = -c->pos.z / dir.z;
                    Vec3 p0 = vadd(c->pos, vmul(dir, t0));
                    if (best_ball < 0 || t0 < best_t) {
                        if (p0.x >= 0 && p0.x <= L && p0.y >= 0 && p0.y <= W)
                            set_rgb(out, 40, 90, 190);   /* 천 */
                        else
                            set_rgb(out, 30, 70, 150);   /* 쿠션 안쪽 면 */
                        continue;
                    }
                }
            }
            if (best_ball >= 0) {
                Vec3 n;
                double lam, k;
                hit = vadd(c->pos, vmul(dir, best_t));
                n = vnorm(vsub(hit, v3(balls[best_ball].x, balls[best_ball].y, R)));
                lam = vdot(n, light);
                if (lam < 0) lam = 0;
                k = 0.6 + 0.4 * lam;
                /* 반사광 (빨간공 위의 작은 흰 점) */
                if (vdot(vnorm(vsub(light, dir)), n) > 0.995)
                    set_rgb(out, 255, 255, 255);
                else
                    set_rgb(out, colors[best_ball][0] * k, colors[best_ball][1] * k,
                        colors[best_ball][2] * k);
                continue;
            }
            set_rgb(out, 60, 60, 60);   /* 바닥 */
        }
}

/* ---------- 테스트들 ---------- */

static void test_homography(void)
{
    Point src[4] = { { 100, 80 }, { 900, 120 }, { 1000, 700 }, { 50, 650 } };
    Point dst[4] = { { 0, 1.12 }, { 2.24, 1.12 }, { 2.24, 0 }, { 0, 0 } };
    Homography H, Hi;
    double err = 0;
    int i;
    int ok = homography_compute(src, dst, &H) == 0 && homography_inverse(&H, &Hi) == 0;
    for (i = 0; ok && i < 4; i++) {
        Point a = homography_apply(&H, src[i]);
        Point b = homography_apply(&Hi, dst[i]);
        err += hypot(a.x - dst[i].x, a.y - dst[i].y) + hypot(b.x - src[i].x, b.y - src[i].y) * 1e-3;
    }
    check(ok && err < 1e-6, "호모그래피: 모서리 4개가 정확히 옮겨지고 역변환도 맞다");
}

static void test_bmp(void)
{
    Image a, b;
    int x, y, same = 1;
    image_create(&a, 7, 5);   /* 가로 7: 줄 끝 채움(padding) 확인 */
    for (y = 0; y < 5; y++)
        for (x = 0; x < 7; x++)
            set_rgb(image_at(&a, x, y), x * 30, y * 50, 100 + x + y);
    bmp_save("test_tmp.bmp", &a);
    if (bmp_load("test_tmp.bmp", &b) != 0 || b.width != 7 || b.height != 5) {
        same = 0;
    }
    else {
        same = memcmp(a.pixels, b.pixels, 7 * 5 * 3) == 0;
        image_free(&b);
    }
    image_free(&a);
    remove("test_tmp.bmp");
    check(same, "BMP: 저장했다가 다시 읽으면 같은 그림");
}

static void test_physics(void)
{
    Table t;
    Point pos[BALL_COUNT] = { { 0.5, 0.56 }, { 2.0, 1.0 }, { 1.2, 0.56 }, { 1.8, 0.2 } };
    Shot s = { 0.0, 2.0, 0.0, 0.0 };
    SimResult r;
    table_default(&t);
    memset(&r, 0, sizeof r);
    shot_simulate(&t, pos, BALL_WHITE, &s, &r);
    check(r.first_hit == BALL_RED1 && r.thickness > 0.95, "물리: 정면으로 치면 빨간공1을 두께 정면으로 맞힌다");
}

/* 가상 사진 한 장으로 전체 흐름 검사. 공 위치 최대 오차(m)를 돌려준다 */
static double run_scene(const char* name, Vec3 cam_pos, int use_auto, const char* save_as)
{
    static App app;
    Table t;
    Camera cam;
    Point truth[BALL_COUNT] = { { 0.56, 0.30 }, { 1.90, 0.95 }, { 1.20, 0.55 }, { 1.65, 0.40 } };
    Point corners[4];
    double max_err = 0;
    int i;

    table_default(&t);
    cam = camera_look(cam_pos, v3(t.length / 2, t.width / 2, 0), 1100, 1280, 960);

    app_init(&app);
    render_photo(&cam, &t, truth, &app.photo);
    if (save_as != NULL)
        bmp_save(save_as, &app.photo);

    if (use_auto) {
        if (app_auto_corners(&app) < 0) {
            printf("    %s: %s\n", name, app.message);
            app_free(&app);
            return 1e9;
        }
    }
    else {
        /* 쿠션 코 모서리를 카메라로 투영 = 사람이 정확히 찍었다고 가정 */
        corners[0] = camera_project(&cam, v3(0, t.width, CUSHION_H));
        corners[1] = camera_project(&cam, v3(t.length, t.width, CUSHION_H));
        corners[2] = camera_project(&cam, v3(t.length, 0, CUSHION_H));
        corners[3] = camera_project(&cam, v3(0, 0, CUSHION_H));
        app_set_corners(&app, corners);
    }

    app_analyze(&app);
    for (i = 0; i < BALL_COUNT; i++) {
        double e;
        int k = i;
        if (!app.ball_found[i]) { max_err = 1e9; break; }
        /* 빨간공 두 개는 순서가 바뀔 수 있다 */
        if (i >= BALL_RED1) {
            double e1 = hypot(app.balls[i].x - truth[BALL_RED1].x, app.balls[i].y - truth[BALL_RED1].y);
            double e2 = hypot(app.balls[i].x - truth[BALL_RED2].x, app.balls[i].y - truth[BALL_RED2].y);
            k = e1 < e2 ? BALL_RED1 : BALL_RED2;
        }
        e = hypot(app.balls[i].x - truth[k].x, app.balls[i].y - truth[k].y);
        if (e > max_err) max_err = e;
    }
    printf("    %s: 최대 오차 %.1f mm, 추천 %d개 (%s)\n", name, max_err * 1000, app.rec_count, app.message);
    app_free(&app);
    return max_err;
}

/* 원근 보정 없이 사진 픽셀을 비율로만 바꾸면 얼마나 틀리는지 (비교용) */
static double naive_error(Vec3 cam_pos)
{
    Table t;
    Camera cam;
    Point a, b, c, d, p;
    double u, v;
    table_default(&t);
    cam = camera_look(cam_pos, v3(t.length / 2, t.width / 2, 0), 1100, 1280, 960);
    a = camera_project(&cam, v3(0, t.width, CUSHION_H));
    b = camera_project(&cam, v3(t.length, t.width, CUSHION_H));
    c = camera_project(&cam, v3(t.length, 0, CUSHION_H));
    d = camera_project(&cam, v3(0, 0, CUSHION_H));
    p = camera_project(&cam, v3(1.20, 0.55, t.ball_radius));   /* 빨간공1 */
    /* 사진 속 사각형의 위/아래 변 사이를 단순 비율로 계산 */
    u = (p.x - (a.x + d.x) / 2) / ((b.x + c.x) / 2 - (a.x + d.x) / 2);
    v = (p.y - (a.y + b.y) / 2) / ((d.y + c.y) / 2 - (a.y + b.y) / 2);
    return hypot(u * t.length - 1.20, (1 - v) * t.width - 0.55);
}

int main(void)
{
    double e;
#ifdef _WIN32
    SetConsoleOutputCP(CP_UTF8);
#endif
    printf("== CueRater 테스트 ==\n");
    test_homography();
    test_bmp();
    test_physics();

    printf("  (참고) 원근 보정 없이 비율로만 계산하면 빨간공1 오차: %.0f mm\n",
        naive_error(v3(1.12, -1.5, 1.1)) * 1000);

    e = run_scene("정면 비스듬히, 모서리 직접", v3(1.12, -1.5, 1.1), 0, "sample_front.bmp");
    check(e < 0.010, "원근 보정: 정면 비스듬한 사진에서 공 위치 오차 1 cm 미만");

    e = run_scene("대각선 낮은 각도, 모서리 직접", v3(-0.9, -0.8, 0.9), 0, "sample_corner.bmp");
    check(e < 0.015, "원근 보정: 모서리 쪽에서 낮게 찍은 사진에서도 오차 1.5 cm 미만");

    e = run_scene("정면 비스듬히, 모서리 자동", v3(1.12, -2.3, 1.6), 1, "sample_front_far.bmp");
    check(e < 0.025, "자동 모서리: 오차 2.5 cm 미만");

    e = run_scene("거의 위에서, 모서리 자동", v3(1.0, 0.3, 3.3), 1, "sample_top.bmp");
    check(e < 0.025, "자동 모서리 (위에서 찍음): 오차 2.5 cm 미만");

    printf("\n%s (실패 %d개)\n", g_fail == 0 ? "모든 테스트 통과" : "실패한 테스트가 있습니다", g_fail);
    return g_fail == 0 ? 0 : 1;
}
