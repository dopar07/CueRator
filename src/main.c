/*
 * main.c — 프로그램 시작
 * 담당: 이찬민
 *
 * 사용법
 *   cuerater                      창(GUI)을 띄운다 (윈도우)
 *   cuerater 사진.bmp             사진을 열고 창을 띄운다
 *   cuerater 사진.bmp --text [--yellow] [--corners x1 y1 x2 y2 x3 y3 x4 y4]
 *                                 창 없이 결과를 글로 출력 (테스트용)
 *                                 원근 보정 영상은 top_view.bmp 로 저장
 *   --corners: 사진 속 쿠션 코 모서리 4곳 (픽셀), 시계 방향, 1→2 가 긴 쿠션
 */
#include "app.h"
#include "bmp.h"
#include "gui.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#ifdef _WIN32
#include <windows.h>
#endif

static int run_text_mode(App *app, const char *path, int has_corners, const Point corners[4])
{
    static char text[4096];
    clock_t t0;

    if (path == NULL) {
        printf("사진 파일을 지정해 주세요.\n");
        return 1;
    }
    if (app_load_photo(app, path) != 0) {
        printf("%s\n", app->message);
        return 1;
    }
    if (has_corners)
        app_set_corners(app, corners);
    if (app->corner_count != 4) {
        printf("%s\n", app->message);
        return 1;
    }
    printf("모서리 (%s): ", has_corners ? "직접 입력" : "자동 검출");
    {
        int i;
        for (i = 0; i < 4; i++)
            printf("(%.0f, %.0f) ", app->corners[i].x, app->corners[i].y);
    }
    printf("\n%s\n분석 중...\n", app->message);

    t0 = clock();
    app_analyze(app);
    printf("계산 시간: %.2f초\n%s\n\n", (double)(clock() - t0) / CLOCKS_PER_SEC, app->message);

    app_result_text(app, text, sizeof text);
    printf("%s\n", text);

    if (app->top.image.pixels != NULL && bmp_save("top_view.bmp", &app->top.image) == 0)
        printf("원근 보정 영상을 top_view.bmp 로 저장했습니다.\n");
    return app->rec_count > 0 ? 0 : 2;
}

int main(int argc, char **argv)
{
    App *app = (App *)malloc(sizeof(App));
    const char *path = NULL;
    int text_mode = 0, has_corners = 0, i, k, result;
    Point corners[4];

    if (app == NULL)
        return 1;
#ifdef _WIN32
    SetConsoleOutputCP(CP_UTF8);
#endif
    app_init(app);

    for (i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--text") == 0) {
            text_mode = 1;
        } else if (strcmp(argv[i], "--yellow") == 0) {
            app->cue = BALL_YELLOW;
        } else if (strcmp(argv[i], "--corners") == 0 && i + 8 < argc) {
            for (k = 0; k < 4; k++) {
                corners[k].x = atof(argv[i + 1 + k * 2]);
                corners[k].y = atof(argv[i + 2 + k * 2]);
            }
            has_corners = 1;
            i += 8;
        } else {
            path = argv[i];
        }
    }

#ifdef _WIN32
    if (!text_mode)
        result = gui_run(app, path);
    else
        result = run_text_mode(app, path, has_corners, corners);
#else
    (void)text_mode;
    result = run_text_mode(app, path, has_corners, corners);
#endif

    app_free(app);
    free(app);
    return result;
}
