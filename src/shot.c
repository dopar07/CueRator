/*
 * shot.c — 물리 시뮬레이션 + 샷 추천
 * 담당: 이찬민
 *
 * [물리]
 *  - 미끄럼: 공과 천의 접점이 미끄러지는 동안 마찰이 속도와 회전을 바꾼다
 *            (밀기/끌기가 여기서 생긴다)
 *  - 구름:   접점 속도가 0이 되면 구름 마찰로 천천히 느려진다
 *  - 좌우 회전: 시간이 지나면 줄어들고, 쿠션에 맞을 때 반사각을 바꾼다
 *  - 공-공 충돌: 같은 질량, 부딪히는 방향(법선) 속도를 주고받는다
 *  - 2ms 간격으로 계산, 충돌하면 정확히 닿은 순간으로 되감는다
 *
 * [추천]
 *  1) 힘 6단계 x 당점 9곳 x 방향 360도 를 전부 시뮬레이션
 *  2) 같은 힘/당점에서 연속으로 득점하는 방향 구간 = 후보 하나
 *  3) 상위 후보를 0.1도 간격으로 다시 재서 허용 오차 폭을 구하고,
 *     힘을 ±15% 바꿔도 득점하는지 확인
 *  4) "조금 빗나가도 들어가는" 샷일수록 높은 점수
 */
#include "shot.h"
#include "table.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define PI           3.14159265358979323846
#define G_ACCEL      9.81
#define SIM_DT       0.002   /* 2 ms */
#define SIM_MAX_TIME 15.0    /* 초 */
#define EPS_V        1e-3    /* 이보다 느리면 멈춘 것으로 본다 (m/s) */
#define PATH_EVERY   5       /* 궤적 기록 간격 (스텝) */

typedef struct {
    double x, y;
    double vx, vy;
    double wx, wy, wz;  /* 각속도 (rad/s) */
} SimBall;

/* ================= 물리 ================= */

static int ball_is_moving(const SimBall *b, double R)
{
    double ux = b->vx - R * b->wy;
    double uy = b->vy + R * b->wx;
    return fabs(b->vx) > EPS_V || fabs(b->vy) > EPS_V ||
           fabs(ux) > EPS_V || fabs(uy) > EPS_V;
}

static void ball_step(SimBall *b, const Table *t, double dt)
{
    double R = t->ball_radius;
    /* 천과 닿은 점의 속도 = 공 속도 + 회전 때문에 생기는 속도 */
    double ux = b->vx - R * b->wy;
    double uy = b->vy + R * b->wx;
    double us = hypot(ux, uy);
    double v  = hypot(b->vx, b->vy);
    double dw;

    if (us > EPS_V) {
        /* 미끄럼: 마찰 가속도 = mu*g, 접점이 미끄러지는 반대 방향 */
        double a  = t->mu_slide * G_ACCEL;
        double fx = -a * ux / us, fy = -a * uy / us;
        double ts = us / (3.5 * a);     /* 구름으로 바뀌기까지 남은 시간 */
        double h  = ts < dt ? ts : dt;

        b->vx += fx * h;
        b->vy += fy * h;
        b->wx += 2.5 * fy / R * h;
        b->wy -= 2.5 * fx / R * h;
        if (ts < dt) {
            b->wx = -b->vy / R;
            b->wy =  b->vx / R;
        }
    } else if (v > EPS_V) {
        /* 구름 */
        double dv = t->mu_roll * G_ACCEL * dt;
        if (dv >= v) {
            b->vx = b->vy = 0.0;
        } else {
            double k = (v - dv) / v;
            b->vx *= k;
            b->vy *= k;
        }
        b->wx = -b->vy / R;
        b->wy =  b->vx / R;
    } else {
        b->vx = b->vy = 0.0;
        b->wx = b->wy = 0.0;
    }

    /* 좌우 회전 감쇠 */
    dw = 2.5 * t->mu_spin * G_ACCEL / R * dt;
    if (fabs(b->wz) <= dw) b->wz = 0.0;
    else b->wz -= (b->wz > 0 ? dw : -dw);

    b->x += b->vx * dt;
    b->y += b->vy * dt;
}

/* (nx, ny): 쿠션에서 당구대 안쪽을 향하는 방향 */
static void cushion_bounce(SimBall *b, const Table *t, double nx, double ny)
{
    double R  = t->ball_radius;
    double e  = t->cushion_restitution;
    double tx = -ny, ty = nx;
    double vn = b->vx * nx + b->vy * ny;   /* 쿠션에 수직인 속도 (음수 = 쿠션 쪽) */
    double vt = b->vx * tx + b->vy * ty;   /* 쿠션을 따라가는 속도 */
    double slip = vt - R * b->wz;          /* 쿠션과 닿은 점이 미끄러지는 속도 */
    double dvt = -slip / 3.5;
    double lim = t->cushion_friction * (1.0 + e) * fabs(vn);
    if (dvt >  lim) dvt =  lim;
    if (dvt < -lim) dvt = -lim;

    vt    += dvt;
    b->wz -= 2.5 * dvt / R;
    vn     = -e * vn;

    b->vx = vn * nx + vt * tx;
    b->vy = vn * ny + vt * ty;
}

/* 쿠션에 맞았으면 1 */
static int handle_cushions(SimBall *b, const Table *t)
{
    double R = t->ball_radius;
    int hit = 0;
    if (b->x < R && b->vx < 0) {
        cushion_bounce(b, t, 1, 0);  b->x = 2 * R - b->x; hit = 1;
    } else if (b->x > t->length - R && b->vx > 0) {
        cushion_bounce(b, t, -1, 0); b->x = 2 * (t->length - R) - b->x; hit = 1;
    }
    if (b->y < R && b->vy < 0) {
        cushion_bounce(b, t, 0, 1);  b->y = 2 * R - b->y; hit = 1;
    } else if (b->y > t->width - R && b->vy > 0) {
        cushion_bounce(b, t, 0, -1); b->y = 2 * (t->width - R) - b->y; hit = 1;
    }
    return hit;
}

/* 충돌했으면 1. 충돌 직전 a 기준 상대 속도(rvx,rvy)와 법선(nx,ny)을 돌려준다 */
static int collide_balls(SimBall *a, SimBall *b, const Table *t, double dt,
                         double *rvx, double *rvy, double *onx, double *ony)
{
    double R = t->ball_radius;
    double dx = b->x - a->x, dy = b->y - a->y;
    double d2 = dx * dx + dy * dy;
    double dvx, dvy, qa, qb, qc, s, d, nx, ny, rel, j;

    if (d2 >= 4.0 * R * R)
        return 0;

    /* 정확히 닿은 순간으로 되감기: |거리 - 상대속도*s| = 2R 인 s (2차방정식) */
    dvx = b->vx - a->vx;
    dvy = b->vy - a->vy;
    qa = dvx * dvx + dvy * dvy;
    qb = -2.0 * (dx * dvx + dy * dvy);
    qc = d2 - 4.0 * R * R;
    s = 0.0;
    if (qa > 1e-12) {
        double disc = qb * qb - 4.0 * qa * qc;
        if (disc < 0) disc = 0;
        s = (-qb + sqrt(disc)) / (2.0 * qa);
        if (s < 0) s = 0;
        if (s > dt) s = dt;
    }
    a->x -= a->vx * s; a->y -= a->vy * s;
    b->x -= b->vx * s; b->y -= b->vy * s;

    dx = b->x - a->x; dy = b->y - a->y;
    d = sqrt(dx * dx + dy * dy);
    if (d < 1e-9) { nx = 1; ny = 0; } else { nx = dx / d; ny = dy / d; }

    rel = (a->vx - b->vx) * nx + (a->vy - b->vy) * ny;
    if (rel <= 0) {
        /* 이미 멀어지는 중: 겹침만 풀어 준다 */
        double push = (2.0 * R - d) * 0.5;
        a->x += a->vx * s - nx * push; a->y += a->vy * s - ny * push;
        b->x += b->vx * s + nx * push; b->y += b->vy * s + ny * push;
        return 0;
    }

    *rvx = a->vx - b->vx;
    *rvy = a->vy - b->vy;
    *onx = nx;
    *ony = ny;

    j = 0.5 * (1.0 + t->ball_restitution) * rel;
    a->vx -= j * nx; a->vy -= j * ny;
    b->vx += j * nx; b->vy += j * ny;

    a->x += a->vx * s; a->y += a->vy * s;
    b->x += b->vx * s; b->y += b->vy * s;
    return 1;
}

/* 큐로 치기: 방향·세기·당점 -> 처음 속도와 회전 */
static void strike(SimBall *b, const Table *t, const Shot *s)
{
    double R  = t->ball_radius;
    double an = s->angle_deg * PI / 180.0;
    double dx = cos(an), dy = sin(an);
    double V  = s->speed;
    double side = s->tip_side, vert = s->tip_vert;
    double off = hypot(side, vert);

    if (off > 0.55) {   /* 너무 가장자리를 치면 미스큐 -> 한계로 제한 */
        side *= 0.55 / off;
        vert *= 0.55 / off;
    }
    b->vx = V * dx;
    b->vy = V * dy;
    b->wx = 2.5 * vert * V / R * (-dy);
    b->wy = 2.5 * vert * V / R * ( dx);
    b->wz = 2.5 * side * V / R;   /* 오른쪽 당점 -> 위에서 볼 때 반시계 회전 */
}

int shot_simulate(const Table *t, const Point pos[BALL_COUNT], int cue,
                  const Shot *shot, SimResult *res)
{
    SimBall b[BALL_COUNT];
    int moving[BALL_COUNT];
    int opp, i, j, step, max_steps;
    int hit_red1 = 0, hit_red2 = 0;
    int record = (res->path != NULL && res->path_capacity > 0);
    double R = t->ball_radius;

    if (cue != BALL_WHITE && cue != BALL_YELLOW)
        return -1;
    opp = (cue == BALL_WHITE) ? BALL_YELLOW : BALL_WHITE;

    res->scored = 0;
    res->foul = 0;
    res->first_hit = -1;
    res->thickness = 0.0;
    res->hit_side = 0;
    res->cushions = 0;
    res->path_count = 0;
    res->target_path_count = 0;

    memset(b, 0, sizeof b);
    for (i = 0; i < BALL_COUNT; i++) {
        b[i].x = pos[i].x;
        b[i].y = pos[i].y;
    }
    strike(&b[cue], t, shot);

    max_steps = (int)(SIM_MAX_TIME / SIM_DT);
    for (step = 0; step < max_steps; step++) {
        int any = 0;
        for (i = 0; i < BALL_COUNT; i++) {
            moving[i] = ball_is_moving(&b[i], R);
            if (!moving[i]) continue;
            any = 1;
            ball_step(&b[i], t, SIM_DT);
            if (handle_cushions(&b[i], t) && i == cue && !res->scored)
                res->cushions++;
        }
        if (!any)
            break;

        for (i = 0; i < BALL_COUNT; i++)
            for (j = i + 1; j < BALL_COUNT; j++) {
                double rvx, rvy, nx, ny;
                int other;
                if (!moving[i] && !moving[j]) continue;
                if (!collide_balls(&b[i], &b[j], t, SIM_DT, &rvx, &rvy, &nx, &ny))
                    continue;
                moving[i] = moving[j] = 1;
                if (i != cue && j != cue)
                    continue;
                other = (i == cue) ? j : i;
                if (j == cue) { rvx = -rvx; rvy = -rvy; nx = -nx; ny = -ny; }

                if (res->first_hit < 0) {
                    /* 두께: 진행선과 목적구 중심 거리 d = 2R sin(θ) -> 1 - sin(θ) */
                    double rv = hypot(rvx, rvy);
                    double sn = 0.0, cr = 0.0;
                    if (rv > 1e-9) {
                        cr = (rvx * ny - rvy * nx) / rv;
                        sn = fabs(cr);
                    }
                    res->first_hit = other;
                    res->thickness = 1.0 - sn;
                    res->hit_side = (sn < 0.03) ? 0 : (cr > 0 ? 1 : -1);
                }
                if (other == opp) res->foul = 1;
                else if (other == BALL_RED1) hit_red1 = 1;
                else if (other == BALL_RED2) hit_red2 = 1;
                if (hit_red1 && hit_red2 && !res->foul)
                    res->scored = 1;
            }

        if (record && step % PATH_EVERY == 0 && res->path_count < res->path_capacity) {
            res->path[res->path_count].x = b[cue].x;
            res->path[res->path_count].y = b[cue].y;
            res->path_count++;
        }
        /* 목적구 궤적: 맞기 전 자리에서 시작해 멈출 때까지 */
        if (record && res->target_path != NULL && res->first_hit >= 0 && step % PATH_EVERY == 0
            && res->target_path_count < res->path_capacity) {
            if (res->target_path_count == 0)
                res->target_path[res->target_path_count++] = pos[res->first_hit];
            res->target_path[res->target_path_count].x = b[res->first_hit].x;
            res->target_path[res->target_path_count].y = b[res->first_hit].y;
            res->target_path_count++;
        }
        if (!record && (res->foul || res->scored))
            break;
        if (!record && !ball_is_moving(&b[cue], R) && res->first_hit >= 0)
            break;
    }
    return 0;
}

/* ================= 추천 ================= */

static const double SPEEDS[] = { 1.2, 1.7, 2.3, 3.0, 3.8, 4.8 };
static const double SPINS[]  = { -0.3, 0.0, 0.3 };
#define N_SPEEDS  6
#define N_SPINS   3
#define N_ANGLES  360
#define MAX_CANDS 2048
#define N_REFINE  40
#define FINE_STEP 0.1
#define FINE_MAX  4.0

typedef struct {
    Shot shot;
    double width;     /* 득점하는 방향 폭 (도) */
    int speed_ok;     /* 힘 ±15% 테스트 통과 수 (0~2) */
    double score;
} Candidate;

static int shot_scores(const Table *t, const Point *pos, int cue, const Shot *s)
{
    SimResult r;
    memset(&r, 0, sizeof r);
    shot_simulate(t, pos, cue, s, &r);
    return r.scored;
}

static int cmp_width_desc(const void *a, const void *b)
{
    double d = ((const Candidate *)b)->width - ((const Candidate *)a)->width;
    return (d > 0) - (d < 0);
}

static int cmp_score_desc(const void *a, const void *b)
{
    double d = ((const Candidate *)b)->score - ((const Candidate *)a)->score;
    return (d > 0) - (d < 0);
}

static double angle_diff(double a, double b)
{
    double d = fmod(fabs(a - b), 360.0);
    return d > 180.0 ? 360.0 - d : d;
}

/* 가운데 방향에서 양쪽으로 몇 도까지 득점이 이어지는지 잰다 */
static void refine(const Table *t, const Point *pos, int cue, Candidate *c)
{
    Shot s = c->shot;
    double center = c->shot.angle_deg, lo = 0.0, hi = 0.0, k;

    for (k = FINE_STEP; k <= FINE_MAX; k += FINE_STEP) {
        s.angle_deg = center + k;
        if (!shot_scores(t, pos, cue, &s)) break;
        hi = k;
    }
    for (k = FINE_STEP; k <= FINE_MAX; k += FINE_STEP) {
        s.angle_deg = center - k;
        if (!shot_scores(t, pos, cue, &s)) break;
        lo = k;
    }
    c->shot.angle_deg = fmod(center + (hi - lo) * 0.5 + 360.0, 360.0);
    c->width = hi + lo + FINE_STEP;

    s = c->shot;
    c->speed_ok = 0;
    s.speed = c->shot.speed * 0.85;
    c->speed_ok += shot_scores(t, pos, cue, &s);
    s.speed = c->shot.speed * 1.15;
    c->speed_ok += shot_scores(t, pos, cue, &s);

    /* 방향 여유 + 힘 여유가 클수록, 회전을 덜 쓸수록 좋은 샷 */
    c->score = c->width * (1.0 + 0.5 * c->speed_ok)
             - 0.4 * (fabs(c->shot.tip_side) + fabs(c->shot.tip_vert)) / 0.3
             - 0.05 * c->shot.speed;
}

int shot_solve(const Table *t, const Point pos[BALL_COUNT], int cue,
               Recommendation *out, int max_out)
{
    Candidate *cands;
    int ncand = 0, nout = 0;
    int si, sa, sb, a, i, k;
    unsigned char ok[N_ANGLES];

    if (cue != BALL_WHITE && cue != BALL_YELLOW) return -1;
    if (table_check_balls(t, pos) != 0) return -2;
    if (max_out <= 0) return 0;

    cands = (Candidate *)malloc(sizeof(Candidate) * MAX_CANDS);
    if (cands == NULL) return -3;

    /* 1~2) 전체 탐색 + 연속 구간 묶기 */
    for (si = 0; si < N_SPEEDS; si++)
        for (sa = 0; sa < N_SPINS; sa++)
            for (sb = 0; sb < N_SPINS; sb++) {
                Shot s;
                int start;
                s.speed = SPEEDS[si];
                s.tip_side = SPINS[sa];
                s.tip_vert = SPINS[sb];
                for (a = 0; a < N_ANGLES; a++) {
                    s.angle_deg = (double)a;
                    ok[a] = (unsigned char)shot_scores(t, pos, cue, &s);
                }
                /* 0도/359도 경계에서 구간이 끊기지 않게 실패 지점부터 센다 */
                start = 0;
                for (a = 0; a < N_ANGLES; a++)
                    if (!ok[a]) { start = a; break; }

                for (k = 1; k <= N_ANGLES; k++) {
                    int idx = (start + k) % N_ANGLES;
                    int len = 0;
                    if (!ok[idx]) continue;
                    while (len < N_ANGLES && ok[(idx + len) % N_ANGLES]) len++;
                    if (ncand < MAX_CANDS) {
                        Candidate *c = &cands[ncand++];
                        c->shot = s;
                        c->shot.angle_deg = fmod(idx + (len - 1) * 0.5, 360.0);
                        c->width = len;
                        c->speed_ok = 0;
                        c->score = 0;
                    }
                    k += len;
                }
            }

    if (ncand == 0) {
        free(cands);
        return 0;
    }

    /* 3) 상위 후보 정밀 측정 */
    qsort(cands, (size_t)ncand, sizeof(Candidate), cmp_width_desc);
    if (ncand > N_REFINE) ncand = N_REFINE;
    for (i = 0; i < ncand; i++)
        refine(t, pos, cue, &cands[i]);
    qsort(cands, (size_t)ncand, sizeof(Candidate), cmp_score_desc);

    /* 4) 서로 다른 샷만 골라 결과 채우기 */
    for (i = 0; i < ncand && nout < max_out; i++) {
        SimResult r;
        Recommendation *o;
        int dup = 0;

        memset(&r, 0, sizeof r);
        shot_simulate(t, pos, cue, &cands[i].shot, &r);
        if (!r.scored) continue;

        for (k = 0; k < nout; k++)
            if (out[k].first_target == r.first_hit &&
                angle_diff(out[k].shot.angle_deg, cands[i].shot.angle_deg) < 3.0) {
                dup = 1;
                break;
            }
        if (dup) continue;

        o = &out[nout++];
        o->shot = cands[i].shot;
        o->first_target = r.first_hit;
        o->thickness = r.thickness;
        o->hit_side = r.hit_side;
        o->cushions = r.cushions;
        o->power_level = shot_power_level(cands[i].shot.speed);
        o->margin_deg = cands[i].width;
        o->score = cands[i].score;
    }

    free(cands);
    return nout;
}

/* ================= 결과 표시용 글 ================= */

/* 빈 당구대에서 짧은 쿠션 앞에 둔 공을 긴 쪽으로 정면(무회전) 쳤을 때
 * 멈출 때까지 굴러가는 거리 (m). 쿠션에 튕겨도 계속 센다. */
static double roll_distance(const Table *t, double speed)
{
    SimBall b;
    Shot s;
    double dist = 0.0;
    int step, max_steps = (int)(SIM_MAX_TIME / SIM_DT);

    memset(&b, 0, sizeof b);
    memset(&s, 0, sizeof s);
    b.x = t->ball_radius * 2.0;   /* 짧은 쿠션 앞에서 긴 쪽으로 친다 */
    b.y = t->width / 2.0;
    s.speed = speed;
    strike(&b, t, &s);
    for (step = 0; step < max_steps && ball_is_moving(&b, t->ball_radius); step++) {
        dist += hypot(b.vx, b.vy) * SIM_DT;
        ball_step(&b, t, SIM_DT);
        handle_cushions(&b, t);
    }
    return dist;
}

/* 세기 비유 1: 빈 당구대에서 긴 쪽으로 정면으로 치면 어디까지 가는지 (시뮬레이션으로 잰다) */
const char *shot_roll_feel(const Table *t, double speed)
{
    double lengths = roll_distance(t, speed) / t->length;   /* 당구대 긴 쪽 길이의 몇 배 */
    if (lengths < 0.5) return "빈 당구대 절반도 못 갈 힘";
    if (lengths < 1.0) return "빈 당구대 끝 쿠션까지 갈 힘";
    if (lengths < 1.5) return "끝 쿠션 맞고 조금 돌아올 힘";
    if (lengths < 2.0) return "끝 쿠션 맞고 가운데까지 올 힘";
    return "끝 쿠션 맞고 한 번 왕복할 힘";
}

/* 세기 비유 2: 공이 처음 나가는 빠르기를 사람 걸음과 비교 (걷기 약 1.4 m/s, 달리기 약 4 m/s) */
const char *shot_speed_feel(double speed)
{
    if (speed < 1.0) return "천천히 걷는 빠르기";
    if (speed < 1.6) return "보통 걸음 빠르기";
    if (speed < 2.4) return "빠른 걸음 빠르기";
    if (speed < 3.8) return "가볍게 뛰는 빠르기";
    return "달리기 빠르기";
}

int shot_power_level(double speed)
{
    int lv = (int)floor(speed / 0.5 + 0.5);   /* 0.5 m/s 당 1단계 */
    if (lv < 1) lv = 1;
    if (lv > 10) lv = 10;
    return lv;
}

const char *shot_thickness_text(double th)
{
    static const char *names[] = {
        "스침", "1/8", "1/4", "3/8", "1/2", "5/8", "3/4", "7/8", "정면"
    };
    int i = (int)floor(th * 8.0 + 0.5);
    if (i < 0) i = 0;
    if (i > 8) i = 8;
    return names[i];
}

/* 당점을 "몇 시 방향 몇 팁"으로 (1팁 = 반지름의 0.15배로 가정) */
void shot_tip_text(double side, double vert, char *buf, int size)
{
    double off = hypot(side, vert);
    int hour, tips;
    const char *kind;

    if (off < 0.05) {
        snprintf(buf, (size_t)size, "중앙 (무회전)");
        return;
    }
    hour = (int)floor(atan2(side, vert) * 180.0 / PI / 30.0 + 0.5);
    hour = ((hour % 12) + 12) % 12;
    if (hour == 0) hour = 12;
    tips = (int)floor(off / 0.15 + 0.5);
    if (tips < 1) tips = 1;

    if (fabs(side) < 0.05)      kind = vert > 0 ? "밀기" : "끌기";
    else if (fabs(vert) < 0.05) kind = side > 0 ? "오른쪽 회전" : "왼쪽 회전";
    else if (vert > 0)          kind = side > 0 ? "오른쪽 회전 + 밀기" : "왼쪽 회전 + 밀기";
    else                        kind = side > 0 ? "오른쪽 회전 + 끌기" : "왼쪽 회전 + 끌기";

    snprintf(buf, (size_t)size, "%d시 방향 %d팁 (%s)", hour, tips, kind);
}
