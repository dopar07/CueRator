/* shot.h — 물리 시뮬레이션 + 샷 추천   담당: 이찬민 */
#ifndef SHOT_H
#define SHOT_H

#include "cuerater.h"

/* 샷 하나를 시뮬레이션한 결과 */
typedef struct {
    int scored;        /* 득점 (빨간공 2개 모두 맞힘, 상대공 안 맞힘) */
    int foul;          /* 상대 수구를 맞힘 */
    int first_hit;     /* 처음 맞힌 공 (없으면 -1) */
    double thickness;  /* 첫 충돌 두께 1 = 정면, 0 = 스침 */
    int hit_side;      /* -1 목적구 왼쪽, +1 오른쪽, 0 정면 */
    int cushions;      /* 득점 전 수구가 맞은 쿠션 수 */

    /* 궤적 기록 (그리기용). path 가 NULL 이면 기록 안 하고 결과가 나오면 바로 멈춘다 */
    Point *path;
    int path_capacity;
    int path_count;

    /* 처음 맞힌 목적구의 궤적 (그리기용). NULL 이면 기록 안 함. 크기는 path_capacity 와 같다 */
    Point *target_path;
    int target_path_count;
} SimResult;

/* cue = BALL_WHITE 또는 BALL_YELLOW. 0 = 성공 */
int shot_simulate(const Table *t, const Point pos[BALL_COUNT], int cue,
                  const Shot *shot, SimResult *res);

/* 득점 가능한 샷을 쉬운 순서로 out 에 채운다. 찾은 개수 (음수 = 오류) */
int shot_solve(const Table *t, const Point pos[BALL_COUNT], int cue,
               Recommendation *out, int max_out);

/* 세기를 어림잡게 하는 비유 (UTF-8 글) */
const char *shot_roll_feel(const Table *t, double speed);   /* 예: "끝 쿠션 맞고 조금 돌아올 힘" */
const char *shot_speed_feel(double speed);                   /* 예: "빠른 걸음 빠르기" */

/* 결과를 사람이 읽는 말로 */
int shot_power_level(double speed);
const char *shot_thickness_text(double thickness);
void shot_tip_text(double side, double vert, char *buf, int size);

#endif
