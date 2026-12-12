/*
 * gui.c — 결과 화면 (Win32 API)
 * 담당: 김민재
 *
 * 화면 구성
 *   ┌ 버튼: 사진 열기 | 자동 모서리 | 모서리 찍기 | 긴쿠션 바꾸기 | 수구 바꾸기 | 분석 ┐
 *   │ 왼쪽: 원본 사진 + 모서리(1~4) + 찾은 공      │ 오른쪽 위: 원근 보정된 당구대 + 예상 경로 │
 *   │                                               │ 오른쪽 아래: 목적구·두께·당점·세기       │
 *   └ 아래: 상태 메시지                                                                        ┘
 *
 * 모서리 찍기: 사진에서 시계 방향으로 4곳. 1번→2번은 긴 쿠션 (쿠션 코가 만나는 모서리).
 * 한글을 쓰기 위해 W(유니코드) 함수를 쓴다.
 */
#ifdef _WIN32

#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif
#include <windows.h>
#include <commdlg.h>

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "app.h"
#include "gui.h"
#include "perspective.h"

#define ID_OPEN     101
#define ID_AUTO     102
#define ID_CLICK    103
#define ID_ROTATE   104
#define ID_CUE      105
#define ID_ANALYZE  106

#define WIN_W   1400
#define WIN_H   860
#define PHOTO_X 10
#define PHOTO_Y 50
#define PHOTO_W 860
#define PHOTO_H 720
#define TOP_X   885
#define TOP_Y   50
#define TOP_W   490
#define TOP_H   270
#define TEXT_X  885
#define TEXT_Y  330
#define TEXT_W  490
#define TEXT_H  500
#define MSG_Y   790

/* 화면에 그리기 위해 Image 를 윈도우 비트맵 형식(BGR, 줄마다 4바이트 맞춤)으로 바꿔 둔 것 */
typedef struct {
    unsigned char *bits;
    int width, height;
    BITMAPINFO info;
} DibCache;

static App *g_app;
static HFONT g_font;
static DibCache g_photo_dib, g_top_dib;
static int g_clicking = 0;
static Point g_clicks[4];
static int g_click_count = 0;

/* ---------- 도우미 ---------- */

static void utf8_to_wide(const char *s, wchar_t *out, int n)
{
    if (MultiByteToWideChar(CP_UTF8, 0, s, -1, out, n) == 0)
        out[0] = 0;
}

static void dib_free(DibCache *d)
{
    free(d->bits);
    d->bits = NULL;
}

static void dib_build(DibCache *d, const Image *img)
{
    int row, x, y;
    dib_free(d);
    if (img->pixels == NULL)
        return;
    row = (img->width * 3 + 3) / 4 * 4;
    d->bits = (unsigned char *)malloc((size_t)row * img->height);
    if (d->bits == NULL)
        return;
    d->width = img->width;
    d->height = img->height;
    for (y = 0; y < img->height; y++)
        for (x = 0; x < img->width; x++) {
            const unsigned char *p = img->pixels + ((size_t)y * img->width + x) * 3;
            unsigned char *q = d->bits + (size_t)y * row + x * 3;
            q[0] = p[2];
            q[1] = p[1];
            q[2] = p[0];
        }
    memset(&d->info, 0, sizeof d->info);
    d->info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    d->info.bmiHeader.biWidth = img->width;
    d->info.bmiHeader.biHeight = -img->height;   /* 음수 = 위 줄부터 */
    d->info.bmiHeader.biPlanes = 1;
    d->info.bmiHeader.biBitCount = 24;
    d->info.bmiHeader.biCompression = BI_RGB;
}

static void refresh_images(void)
{
    dib_build(&g_photo_dib, &g_app->photo);
    dib_build(&g_top_dib, &g_app->top.image);
}

/* 그림을 상자 안에 비율 유지하며 맞출 때의 배율과 위치 */
static void fit_box(int img_w, int img_h, int bx, int by, int bw, int bh,
                    double *scale, int *ox, int *oy)
{
    double sx = (double)bw / img_w, sy = (double)bh / img_h;
    *scale = sx < sy ? sx : sy;
    *ox = bx + (int)((bw - img_w * *scale) / 2);
    *oy = by + (int)((bh - img_h * *scale) / 2);
}

static void draw_dib(HDC dc, const DibCache *d, int x, int y, double scale)
{
    if (d->bits == NULL)
        return;
    SetStretchBltMode(dc, HALFTONE);
    SetBrushOrgEx(dc, 0, 0, NULL);
    StretchDIBits(dc, x, y, (int)(d->width * scale), (int)(d->height * scale),
                  0, 0, d->width, d->height, d->bits, &d->info, DIB_RGB_COLORS, SRCCOPY);
}

static COLORREF ball_color(int id)
{
    if (id == BALL_WHITE) return RGB(255, 255, 255);
    if (id == BALL_YELLOW) return RGB(255, 210, 0);
    return RGB(230, 30, 30);
}

static void draw_circle(HDC dc, int cx, int cy, int r, COLORREF color, int width)
{
    HPEN pen = CreatePen(PS_SOLID, width, color);
    HGDIOBJ old_pen = SelectObject(dc, pen);
    HGDIOBJ old_brush = SelectObject(dc, GetStockObject(NULL_BRUSH));
    Ellipse(dc, cx - r, cy - r, cx + r + 1, cy + r + 1);
    SelectObject(dc, old_brush);
    SelectObject(dc, old_pen);
    DeleteObject(pen);
}

static void draw_label(HDC dc, int x, int y, const wchar_t *text, COLORREF color)
{
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, RGB(0, 0, 0));
    TextOutW(dc, x + 1, y + 1, text, (int)wcslen(text));
    SetTextColor(dc, color);
    TextOutW(dc, x, y, text, (int)wcslen(text));
}

/* ---------- 그리기 ---------- */

static void paint_photo(HDC dc)
{
    App *a = g_app;
    double s;
    int ox, oy, i;
    HPEN pen;
    HGDIOBJ old;

    if (a->photo.pixels == NULL) {
        draw_label(dc, PHOTO_X + 20, PHOTO_Y + 20, L"[사진 열기]로 당구대 사진(BMP)을 열어 주세요.",
                   RGB(60, 60, 60));
        return;
    }
    fit_box(a->photo.width, a->photo.height, PHOTO_X, PHOTO_Y, PHOTO_W, PHOTO_H, &s, &ox, &oy);
    draw_dib(dc, &g_photo_dib, ox, oy, s);

    /* 모서리 사각형 */
    if (a->corner_count == 4 && !g_clicking) {
        pen = CreatePen(PS_SOLID, 2, RGB(0, 255, 120));
        old = SelectObject(dc, pen);
        MoveToEx(dc, ox + (int)(a->corners[3].x * s), oy + (int)(a->corners[3].y * s), NULL);
        for (i = 0; i < 4; i++)
            LineTo(dc, ox + (int)(a->corners[i].x * s), oy + (int)(a->corners[i].y * s));
        SelectObject(dc, old);
        DeleteObject(pen);
        for (i = 0; i < 4; i++) {
            wchar_t num[4] = { (wchar_t)(L'1' + i), 0 };
            int cx = ox + (int)(a->corners[i].x * s), cy = oy + (int)(a->corners[i].y * s);
            draw_circle(dc, cx, cy, 6, RGB(0, 255, 120), 2);
            draw_label(dc, cx + 8, cy - 20, num, RGB(0, 255, 120));
        }
    }
    /* 찍는 중인 점 */
    if (g_clicking)
        for (i = 0; i < g_click_count; i++) {
            wchar_t num[4] = { (wchar_t)(L'1' + i), 0 };
            int cx = ox + (int)(g_clicks[i].x * s), cy = oy + (int)(g_clicks[i].y * s);
            draw_circle(dc, cx, cy, 6, RGB(255, 0, 255), 2);
            draw_label(dc, cx + 8, cy - 20, num, RGB(255, 0, 255));
        }

    /* 찾은 공을 사진 위에 다시 표시 (원근 보정이 맞는지 눈으로 확인) */
    if (a->has_homography)
        for (i = 0; i < BALL_COUNT; i++) {
            Point p, q;
            if (!a->ball_found[i]) continue;
            p = homography_apply(&a->table_to_photo, a->balls[i]);
            q.x = a->balls[i].x + a->table.ball_radius * 1.6;
            q.y = a->balls[i].y;
            q = homography_apply(&a->table_to_photo, q);
            draw_circle(dc, ox + (int)(p.x * s), oy + (int)(p.y * s),
                        (int)(hypot(q.x - p.x, q.y - p.y) * s) + 2, ball_color(i), 2);
        }
}

static void paint_top(HDC dc)
{
    App *a = g_app;
    double s;
    int ox, oy, i;

    if (a->top.image.pixels == NULL) {
        draw_label(dc, TOP_X + 10, TOP_Y + 10, L"원근 보정 결과가 여기에 나옵니다.", RGB(60, 60, 60));
        return;
    }
    fit_box(a->top.image.width, a->top.image.height, TOP_X, TOP_Y, TOP_W, TOP_H, &s, &ox, &oy);
    draw_dib(dc, &g_top_dib, ox, oy, s);

    /* 추천 1번 예상 경로 */
    if (a->path_count > 1) {
        HPEN pen = CreatePen(PS_DOT, 1, RGB(255, 255, 255));
        HGDIOBJ old = SelectObject(dc, pen);
        SetBkMode(dc, TRANSPARENT);
        for (i = 0; i < a->path_count; i++) {
            Point q = table_to_top(&a->top, a->path[i]);
            int x = ox + (int)(q.x * s), y = oy + (int)(q.y * s);
            if (i == 0) MoveToEx(dc, x, y, NULL);
            else LineTo(dc, x, y);
        }
        SelectObject(dc, old);
        DeleteObject(pen);
    }
    for (i = 0; i < BALL_COUNT; i++) {
        Point q;
        int r = (int)(a->table.ball_radius * a->top.px_per_m * s) + 2;
        if (!a->ball_found[i]) continue;
        q = table_to_top(&a->top, a->balls[i]);
        draw_circle(dc, ox + (int)(q.x * s), oy + (int)(q.y * s), r, ball_color(i), 2);
        if (i == a->cue)
            draw_circle(dc, ox + (int)(q.x * s), oy + (int)(q.y * s), r + 4, RGB(0, 255, 120), 1);
    }
}

static void paint_all(HWND hwnd, HDC dc)
{
    static char text[4096];
    static wchar_t wtext[4096];
    RECT rc;
    HGDIOBJ old_font = SelectObject(dc, g_font);

    GetClientRect(hwnd, &rc);
    FillRect(dc, &rc, (HBRUSH)GetStockObject(WHITE_BRUSH));

    paint_photo(dc);
    paint_top(dc);

    app_result_text(g_app, text, sizeof text);
    utf8_to_wide(text, wtext, 4096);
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, RGB(20, 20, 20));
    rc.left = TEXT_X; rc.top = TEXT_Y; rc.right = TEXT_X + TEXT_W; rc.bottom = TEXT_Y + TEXT_H;
    DrawTextW(dc, wtext, -1, &rc, DT_LEFT | DT_TOP | DT_WORDBREAK);

    utf8_to_wide(g_app->message, wtext, 4096);
    SetTextColor(dc, RGB(0, 70, 160));
    rc.left = PHOTO_X; rc.top = MSG_Y; rc.right = PHOTO_X + PHOTO_W; rc.bottom = MSG_Y + 44;
    DrawTextW(dc, wtext, -1, &rc, DT_LEFT | DT_TOP | DT_WORDBREAK);

    SelectObject(dc, old_font);
}

/* ---------- 버튼 동작 ---------- */

static void on_open(HWND hwnd)
{
    wchar_t wpath[1024] = L"";
    char path[3072];
    OPENFILENAMEW ofn;

    memset(&ofn, 0, sizeof ofn);
    ofn.lStructSize = sizeof ofn;
    ofn.hwndOwner = hwnd;
    ofn.lpstrFilter = L"BMP 그림 (*.bmp)\0*.bmp\0모든 파일\0*.*\0";
    ofn.lpstrFile = wpath;
    ofn.nMaxFile = 1024;
    ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST;
    if (!GetOpenFileNameW(&ofn))
        return;
    WideCharToMultiByte(CP_UTF8, 0, wpath, -1, path, sizeof path, NULL, NULL);
    g_clicking = 0;
    app_load_photo(g_app, path);
    refresh_images();
}

static void on_analyze(HWND hwnd)
{
    HCURSOR old = SetCursor(LoadCursor(NULL, IDC_WAIT));
    snprintf(g_app->message, sizeof g_app->message, "분석 중... (몇 초 걸립니다)");
    InvalidateRect(hwnd, NULL, FALSE);
    UpdateWindow(hwnd);
    g_clicking = 0;
    app_analyze(g_app);
    refresh_images();
    SetCursor(old);
}

static void on_photo_click(int mx, int my)
{
    App *a = g_app;
    double s;
    int ox, oy;
    Point p;

    if (!g_clicking || a->photo.pixels == NULL)
        return;
    fit_box(a->photo.width, a->photo.height, PHOTO_X, PHOTO_Y, PHOTO_W, PHOTO_H, &s, &ox, &oy);
    p.x = (mx - ox) / s;
    p.y = (my - oy) / s;
    if (p.x < 0 || p.y < 0 || p.x >= a->photo.width || p.y >= a->photo.height)
        return;
    g_clicks[g_click_count++] = p;
    if (g_click_count < 4) {
        snprintf(a->message, sizeof a->message, "%d번 모서리를 찍어 주세요.", g_click_count + 1);
    } else {
        g_clicking = 0;
        app_set_corners(a, g_clicks);
        refresh_images();
    }
}

static LRESULT CALLBACK window_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg) {
    case WM_CREATE: {
        static const wchar_t *labels[6] = {
            L"사진 열기", L"자동 모서리", L"모서리 찍기", L"긴쿠션 바꾸기", L"수구 바꾸기", L"분석"
        };
        int i;
        for (i = 0; i < 6; i++) {
            HWND b = CreateWindowW(L"BUTTON", labels[i], WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
                                   10 + i * 140, 10, 130, 32, hwnd,
                                   (HMENU)(INT_PTR)(ID_OPEN + i), GetModuleHandleW(NULL), NULL);
            SendMessageW(b, WM_SETFONT, (WPARAM)g_font, TRUE);
        }
        return 0;
    }
    case WM_COMMAND:
        switch (LOWORD(wp)) {
        case ID_OPEN:
            on_open(hwnd);
            break;
        case ID_AUTO:
            g_clicking = 0;
            app_auto_corners(g_app);
            refresh_images();
            break;
        case ID_CLICK:
            if (g_app->photo.pixels == NULL) break;
            g_clicking = 1;
            g_click_count = 0;
            snprintf(g_app->message, sizeof g_app->message,
                     "쿠션 코가 만나는 모서리 4곳을 시계 방향으로 찍어 주세요. "
                     "1번→2번은 긴 쿠션입니다. 1번 모서리를 찍어 주세요.");
            break;
        case ID_ROTATE:
            app_rotate_corners(g_app);
            refresh_images();
            break;
        case ID_CUE:
            g_app->cue = (g_app->cue == BALL_WHITE) ? BALL_YELLOW : BALL_WHITE;
            g_app->rec_count = 0;
            g_app->path_count = 0;
            snprintf(g_app->message, sizeof g_app->message, "수구를 %s(으)로 바꿨습니다. [분석]을 눌러 주세요.",
                     g_app->cue == BALL_WHITE ? "흰공" : "노란공");
            break;
        case ID_ANALYZE:
            on_analyze(hwnd);
            break;
        }
        InvalidateRect(hwnd, NULL, FALSE);
        return 0;

    case WM_LBUTTONDOWN:
        on_photo_click((short)LOWORD(lp), (short)HIWORD(lp));
        InvalidateRect(hwnd, NULL, FALSE);
        return 0;

    case WM_ERASEBKGND:
        return 1;   /* 깜빡임 방지: 배경은 WM_PAINT 에서 한 번에 그린다 */

    case WM_PAINT: {
        PAINTSTRUCT ps;
        RECT rc;
        HDC dc = BeginPaint(hwnd, &ps);
        HDC mem;
        HBITMAP bmp;
        HGDIOBJ old;
        /* 메모리에 먼저 그린 뒤 한 번에 복사 (더블 버퍼링) */
        GetClientRect(hwnd, &rc);
        mem = CreateCompatibleDC(dc);
        bmp = CreateCompatibleBitmap(dc, rc.right, rc.bottom);
        old = SelectObject(mem, bmp);
        paint_all(hwnd, mem);
        BitBlt(dc, 0, 0, rc.right, rc.bottom, mem, 0, 0, SRCCOPY);
        SelectObject(mem, old);
        DeleteObject(bmp);
        DeleteDC(mem);
        EndPaint(hwnd, &ps);
        return 0;
    }
    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

int gui_run(App *app, const char *photo_path)
{
    WNDCLASSW wc;
    HWND hwnd;
    MSG msg;
    HINSTANCE inst = GetModuleHandleW(NULL);

    g_app = app;
    g_font = CreateFontW(18, 0, 0, 0, FW_NORMAL, 0, 0, 0, HANGUL_CHARSET, 0, 0,
                         CLEARTYPE_QUALITY, 0, L"맑은 고딕");
    if (photo_path != NULL) {
        app_load_photo(app, photo_path);
        refresh_images();
    }

    memset(&wc, 0, sizeof wc);
    wc.lpfnWndProc = window_proc;
    wc.hInstance = inst;
    wc.hCursor = LoadCursor(NULL, IDC_ARROW);
    wc.lpszClassName = L"CueRaterWindow";
    RegisterClassW(&wc);

    hwnd = CreateWindowW(L"CueRaterWindow", L"CueRater - 4구 샷 추천",
                         WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX,
                         CW_USEDEFAULT, CW_USEDEFAULT, WIN_W, WIN_H, NULL, NULL, inst, NULL);
    if (hwnd == NULL)
        return -1;
    ShowWindow(hwnd, SW_SHOW);
    UpdateWindow(hwnd);

    while (GetMessageW(&msg, NULL, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    dib_free(&g_photo_dib);
    dib_free(&g_top_dib);
    DeleteObject(g_font);
    return 0;
}

#endif /* _WIN32 */
