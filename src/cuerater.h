/*
 * CueRater 공통 자료형  (팀 전체 공용)
 * ------------------------------------------------------------
 * 이 파일을 바꾸면 모든 파일이 영향을 받으니 꼭 팀원 모두에게 알리고 바꾼다.
 *
 * [당구대 좌표]  (단위 m)
 *   - 플레이 면(쿠션 코 안쪽)의 왼쪽 아래 모서리가 원점
 *   - x: 긴 쿠션 방향 0 ~ length,  y: 짧은 쿠션 방향 0 ~ width
 *   - 각도: +x 축에서 반시계 방향, 단위 도(degree)
 *
 * [사진 좌표]  (단위 픽셀)
 *   - 왼쪽 위가 (0,0), 오른쪽으로 x 증가, 아래로 y 증가
 */
#ifndef CUERATER_H
#define CUERATER_H

#define BALL_COUNT   4
#define BALL_WHITE   0
#define BALL_YELLOW  1
#define BALL_RED1    2
#define BALL_RED2    3

#define MAX_RECOMMEND    3
#define MAX_PATH_POINTS  4096

/* 2차원 점 (사진 좌표 또는 당구대 좌표) */
typedef struct {
    double x, y;
} Point;

/* 그림 한 장: RGB 순서, 맨 위 줄부터 저장, 픽셀 하나 = 3바이트 */
typedef struct {
    int width, height;
    unsigned char *pixels;
} Image;

/* 당구대 규격 + 물리 계수 (table.c 에서 기본값을 채운다) */
typedef struct {
    double length, width;        /* 플레이 면 크기 (m) */
    double ball_radius;          /* 공 반지름 (m) */
    double cushion_width;        /* 위에서 본 쿠션 폭: 쿠션 코 ~ 나무 레일 (m) */
    double mu_slide;             /* 미끄럼 마찰 계수 */
    double mu_roll;              /* 구름 마찰 계수 */
    double mu_spin;              /* 좌우 회전 감쇠 계수 */
    double ball_restitution;     /* 공-공 반발 계수 */
    double cushion_restitution;  /* 쿠션 반발 계수 */
    double cushion_friction;     /* 쿠션 마찰 (회전이 반사각에 주는 영향) */
} Table;

/* 원근 변환 행렬 (3x3, 마지막 값은 1)
 *   [x']   [m0 m1 m2] [x]
 *   [y'] ~ [m3 m4 m5] [y]
 *   [w ]   [m6 m7 m8] [1]     결과 = (x'/w, y'/w)                  */
typedef struct {
    double m[9];
} Homography;

/* 원근 보정된 "위에서 내려다본" 영상 */
typedef struct {
    Image image;
    double px_per_m;     /* 1 m 가 몇 픽셀인가 */
    double margin;       /* 플레이 면 바깥으로 더 보여 주는 폭 (m) */
    double table_width;  /* 당구대 폭 (좌표 변환용) */
} TopView;

/* 큐로 치는 방법 */
typedef struct {
    double angle_deg;  /* 수구가 나가는 방향 (도) */
    double speed;      /* 수구 초속 (m/s) */
    double tip_side;   /* 당점 좌우: -0.5(왼쪽) ~ +0.5(오른쪽), 반지름 단위 */
    double tip_vert;   /* 당점 상하: -0.5(아래=끌기) ~ +0.5(위=밀기) */
} Shot;

/* 추천 결과 하나 */
typedef struct {
    Shot shot;
    int first_target;     /* 처음 맞힐 목적구 */
    double thickness;     /* 두께 0(스침) ~ 1(정면) */
    int hit_side;         /* -1 목적구 왼쪽, +1 오른쪽, 0 정면 */
    int cushions;         /* 득점 전 쿠션 수 */
    int power_level;      /* 세기 1 ~ 10 */
    double margin_deg;    /* 성공하는 방향 폭 (도). 클수록 쉬운 샷 */
    double score;
} Recommendation;

/* 프로그램 전체 상태 (app.c 가 관리, gui.c 가 화면에 그린다) */
typedef struct {
    Table table;

    Image photo;           /* 원본 사진 */
    Point corners[4];      /* 사진 속 당구대 모서리 4개 (픽셀) */
    int corner_count;
    int corners_outer;     /* 1 = 자동 검출(천 바깥 경계), 0 = 직접 찍은 쿠션 코 모서리 */

    int has_homography;
    Homography photo_to_table;   /* 사진 픽셀 -> 당구대 좌표 */
    Homography table_to_photo;   /* 당구대 좌표 -> 사진 픽셀 */
    TopView top;                 /* 원근 보정된 영상 */

    Point balls[BALL_COUNT];     /* 찾은 공 위치 (당구대 좌표) */
    int ball_found[BALL_COUNT];

    int cue;                     /* 수구: BALL_WHITE 또는 BALL_YELLOW */
    Recommendation rec[MAX_RECOMMEND];
    int rec_count;
    Point path[MAX_PATH_POINTS]; /* 추천 1번 수구 예상 경로 */
    int path_count;
    Point target_path[MAX_PATH_POINTS]; /* 추천 1번 목적구 예상 경로 */
    int target_path_count;

    char message[512];           /* 상태 메시지 (UTF-8) */
} App;

#endif /* CUERATER_H */
