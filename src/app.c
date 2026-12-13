/*
 * app.c — 전체 흐름
 * 담당: 이찬민
 *
 *   사진(BMP) ──► 모서리 4개 (자동 or 직접 찍기)          bmp.c, table.c
 *            ──► 원근 보정: 위에서 본 영상 만들기          perspective.c
 *            ──► 공 4개 위치 찾기                          ball.c
 *            ──► 샷 추천 (두께·당점·세기)                  shot.c
 *            ──► 화면에 보여 주기                          gui.c
 */
#include "app.h"
#include "ball.h"
#include "bmp.h"
#include "perspective.h"
#include "shot.h"
#include "table.h"

#include <stdio.h>
#include <string.h>

#define TOP_PX_PER_M 400.0   /* 위에서 본 영상: 1 m = 400 픽셀 (2.5 mm/픽셀) */

static void clear_results(App *app)
{
    int i;
    app->has_homography = 0;
    image_free(&app->top.image);
    for (i = 0; i < BALL_COUNT; i++)
        app->ball_found[i] = 0;
    app->rec_count = 0;
    app->path_count = 0;
    app->target_path_count = 0;
}

void app_init(App *app)
{
    memset(app, 0, sizeof *app);
    table_default(&app->table);
    app->cue = BALL_WHITE;
    snprintf(app->message, sizeof app->message, "사진(BMP)을 열어 주세요.");
}

void app_free(App *app)
{
    image_free(&app->photo);
    image_free(&app->top.image);
}

int app_load_photo(App *app, const char *path)
{
    int err;
    clear_results(app);
    image_free(&app->photo);
    app->corner_count = 0;

    err = bmp_load(path, &app->photo);
    if (err != 0) {
        snprintf(app->message, sizeof app->message,
                 err == -3 ? "지원하지 않는 BMP 형식입니다 (24/32비트 무압축만 가능)."
                           : "사진을 열 수 없습니다. BMP 파일인지 확인해 주세요.");
        return -1;
    }
    app_auto_corners(app);
    return 0;
}

int app_auto_corners(App *app)
{
    unsigned char cloth[3];

    clear_results(app);
    if (app->photo.pixels == NULL)
        return -1;
    if (table_find_cloth_color(&app->photo, cloth) != 0 ||
        table_find_corners(&app->photo, cloth, app->corners) != 0) {
        app->corner_count = 0;
        snprintf(app->message, sizeof app->message,
                 "당구대를 자동으로 못 찾았습니다. [모서리 찍기]로 4곳을 직접 찍어 주세요.");
        return -1;
    }
    app->corner_count = 4;
    app->corners_outer = 1;
    {
        /* 모서리가 사진 끝에 붙어 있으면 당구대가 잘려 찍힌 것 -> 위치가 틀어진다 */
        int i, edge = 0;
        double mx = app->photo.width * 0.01, my = app->photo.height * 0.01;
        for (i = 0; i < 4; i++)
            if (app->corners[i].x < mx || app->corners[i].x > app->photo.width - mx ||
                app->corners[i].y < my || app->corners[i].y > app->photo.height - my)
                edge = 1;
        if (edge) {
            snprintf(app->message, sizeof app->message,
                     "주의: 당구대가 사진 밖으로 잘렸습니다. 전체가 나오게 다시 찍거나 [모서리 찍기]로 직접 찍어 주세요.");
            return 1;
        }
    }
    snprintf(app->message, sizeof app->message,
             "모서리를 자동으로 찾았습니다. 맞으면 [분석], 틀리면 [모서리 찍기].");
    return 0;
}

void app_set_corners(App *app, const Point clicked[4])
{
    int i;
    clear_results(app);
    for (i = 0; i < 4; i++)
        app->corners[i] = clicked[i];
    table_fix_corner_order(app->corners);
    app->corner_count = 4;
    app->corners_outer = 0;
    snprintf(app->message, sizeof app->message, "모서리 4개 입력 완료. [분석]을 눌러 주세요.");
}

void app_rotate_corners(App *app)
{
    Point first;
    if (app->corner_count != 4)
        return;
    clear_results(app);
    first = app->corners[0];
    app->corners[0] = app->corners[1];
    app->corners[1] = app->corners[2];
    app->corners[2] = app->corners[3];
    app->corners[3] = first;
    snprintf(app->message, sizeof app->message,
             "긴 쿠션 방향을 바꿨습니다 (1→2 가 긴 쿠션). [분석]을 눌러 주세요.");
}

int app_analyze(App *app)
{
    Point dst[4];
    int found, i, check;

    clear_results(app);
    if (app->photo.pixels == NULL) {
        snprintf(app->message, sizeof app->message, "먼저 사진을 열어 주세요.");
        return -1;
    }
    if (app->corner_count != 4) {
        snprintf(app->message, sizeof app->message, "당구대 모서리 4개가 필요합니다.");
        return -1;
    }

    /* 1) 원근 보정: 사진 모서리 -> 당구대 좌표 */
    table_corner_targets(&app->table, app->corners_outer, dst);
    if (homography_compute(app->corners, dst, &app->photo_to_table) != 0 ||
        homography_inverse(&app->photo_to_table, &app->table_to_photo) != 0) {
        snprintf(app->message, sizeof app->message,
                 "모서리 위치가 이상합니다 (세 점이 한 줄에 있음). 다시 찍어 주세요.");
        return -1;
    }
    app->has_homography = 1;
    if (perspective_make_top_view(&app->photo, &app->table_to_photo, &app->table,
                                  TOP_PX_PER_M, &app->top) != 0) {
        snprintf(app->message, sizeof app->message, "메모리가 부족합니다.");
        return -1;
    }

    /* 2) 공 찾기 */
    found = ball_detect(&app->top, &app->table, app->balls, app->ball_found);
    for (i = 0; i < BALL_COUNT; i++)
        app->ball_found[i] = app->ball_found[i] ? 1 : 0;
    if (found < BALL_COUNT) {
        char missing[128] = "";
        for (i = 0; i < BALL_COUNT; i++)
            if (!app->ball_found[i]) {
                strcat(missing, " ");
                strcat(missing, ball_name(i));
            }
        snprintf(app->message, sizeof app->message,
                 "공을 다 찾지 못했습니다 (못 찾음:%s). 모서리나 조명을 확인해 주세요.", missing);
        return -2;
    }
    table_clamp_balls(&app->table, app->balls);
    check = table_check_balls(&app->table, app->balls);
    if (check != 0) {
        snprintf(app->message, sizeof app->message,
                 check == -2 ? "공 두 개가 겹쳐 보입니다. 다른 각도에서 다시 찍어 주세요."
                             : "당구대 밖에 있는 공이 있습니다.");
        return -2;
    }

    /* 3) 샷 추천 */
    app->rec_count = shot_solve(&app->table, app->balls, app->cue, app->rec, MAX_RECOMMEND);
    if (app->rec_count <= 0) {
        app->rec_count = 0;
        snprintf(app->message, sizeof app->message,
                 "득점 가능한 샷을 찾지 못했습니다. 수비 위주로 치는 것을 권장합니다.");
        return 0;
    }

    /* 4) 추천 1번 경로 기록 (그리기용) */
    {
        SimResult r;
        memset(&r, 0, sizeof r);
        r.path = app->path;
        r.path_capacity = MAX_PATH_POINTS;
        r.target_path = app->target_path;
        shot_simulate(&app->table, app->balls, app->cue, &app->rec[0].shot, &r);
        app->path_count = r.path_count;
        app->target_path_count = r.target_path_count;
    }
    snprintf(app->message, sizeof app->message, "분석 완료: 추천 샷 %d개", app->rec_count);
    return 0;
}

void app_result_text(const App *app, char *buf, int size)
{
    int i, len = 0;

    buf[0] = '\0';
    len += snprintf(buf + len, (size_t)(size - len), "수구: %s\n", ball_name(app->cue));
    for (i = 0; i < BALL_COUNT && len < size; i++)
        if (app->ball_found[i])
            len += snprintf(buf + len, (size_t)(size - len), "  %s (%.2f, %.2f)%s",
                            ball_name(i), app->balls[i].x, app->balls[i].y,
                            i % 2 == 1 ? "\n" : "");

    for (i = 0; i < app->rec_count && len < size; i++) {
        const Recommendation *r = &app->rec[i];
        char tip[96];
        const char *side = r->hit_side > 0 ? "오른쪽" : r->hit_side < 0 ? "왼쪽" : "가운데";
        shot_tip_text(r->shot.tip_side, r->shot.tip_vert, tip, sizeof tip);
        len += snprintf(buf + len, (size_t)(size - len),
                        "\n[추천 %d]\n"
                        "  목적구: %s\n"
                        "  두께: %s (%.0f%%), 목적구의 %s\n"
                        "  당점: %s\n"
                        "  세기: %d / 10 (초속 %.1f m/s)\n"
                        "  방향: %.1f도 (오차 ±%.1f도까지 OK), 쿠션 %d회\n",
                        i + 1, ball_name(r->first_target),
                        shot_thickness_text(r->thickness), r->thickness * 100.0, side,
                        tip, r->power_level, r->shot.speed,
                        r->shot.angle_deg, r->margin_deg * 0.5, r->cushions);
    }
}
