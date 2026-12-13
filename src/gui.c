/*
 * gui.c — 결과 화면 (Win32 API)
 * 담당: 김민재 (화면 디자인 정리: 이찬민)
 *
 * 화면 구성 (제안 발표 "결과 화면" 예상 화면을 따라 만듦)
 *   ┌ 남색 머리줄: 제목 | 사진 열기 · 자동 모서리 · 모서리 찍기 · 긴쿠션 바꾸기 · 수구 바꾸기 · 분석 ┐
 *   │ 왼쪽: 당구대 그림 (위에서 본 모습) + 수구 경로 + 고스트볼     │ 오른쪽: 카드 5칸          │
 *   │       [사진 보기]를 누르면 원본 사진 + 모서리 + 찾은 공      │  목적구 / 두께 / 당점 /   │
 *   │ 추천 번호 · 방향 · 쿠션 수                                    │  회전 / 세기              │
 *   │ [◀ 이전 추천] [다음 추천 ▶] [사진 보기] [result.bmp 저장]    │                           │
 *   └ 상태 메시지                                                                                ┘
 *
 * 모서리 찍기: 사진에서 시계 방향으로 4곳. 1번→2번은 긴 쿠션 (쿠션 코가 만나는 모서리).
 * 한글을 쓰기 위해 W(유니코드) 함수를 쓴다.
 * 버튼은 BS_OWNERDRAW 로 만들어 WM_DRAWITEM 에서 직접 그린다 (둥근 모양, 색).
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
#include "ball.h"
#include "bmp.h"
#include "gui.h"
#include "perspective.h"
#include "shot.h"

/* 버튼 번호 (위 줄 101~106, 아래 줄 107~110) */
#define ID_OPEN     101
#define ID_AUTO     102
#define ID_CLICK    103
#define ID_ROTATE   104
#define ID_CUE      105
#define ID_ANALYZE  106
#define ID_PREV     107
#define ID_NEXT     108
#define ID_VIEW     109
#define ID_SAVE     110

/* 화면 배치 (창 안쪽 크기 기준, 픽셀) */
#define CLIENT_W  1364
#define CLIENT_H  800
#define HEAD_H    56
#define TBL_X     24       /* 왼쪽 큰 그림 상자 */
#define TBL_Y     76
#define TBL_W     960
#define TBL_H     514
#define RAIL      34       /* 그림 속 나무 레일 두께 */
#define INFO_Y    602
#define BTN_Y     632
#define LEGEND_Y  692
#define MSG_Y     738
#define CARD_X    1004     /* 오른쪽 카드 */
#define CARD_Y    76
#define CARD_W    336
#define CARD_H    700

/* 색 */
#define C_NAVY    RGB(20, 32, 68)
#define C_NAVY2   RGB(46, 62, 108)
#define C_BG      RGB(243, 245, 250)
#define C_CARD    RGB(255, 255, 255)
#define C_LINE    RGB(224, 228, 238)
#define C_TEXT    RGB(28, 32, 44)
#define C_GRAY    RGB(128, 134, 150)
#define C_BLUE    RGB(72, 104, 232)
#define C_RAIL    RGB(108, 74, 44)
#define C_CUSHION RGB(34, 74, 146)
#define C_CLOTH   RGB(44, 92, 172)
#define C_GREEN   RGB(0, 230, 120)
#define C_ORANGE  RGB(246, 150, 52)
#define C_CUE     RGB(18, 176, 96)

#define VIEW_PHOTO  0
#define VIEW_RESULT 1

/* 화면에 그리기 위해 Image 를 윈도우 비트맵 형식(BGR, 줄마다 4바이트 맞춤)으로 바꿔 둔 것 */
typedef struct {
    unsigned char *bits;
    int width, height;
    BITMAPINFO info;
} DibCache;

static App *g_app;
static HFONT g_font_title, g_font_btn, g_font_text, g_font_small, g_font_label, g_font_value;
static DibCache g_photo_dib;
static int g_view = VIEW_PHOTO;   /* 왼쪽 상자에 사진 / 결과 중 무엇을 보여 줄지 */
static int g_sel = 0;             /* 지금 보고 있는 추천 번호 (0부터) */
static int g_analyzed = 0;        /* 지금 상태로 [분석]을 했는지 (수구·모서리를 바꾸면 0) */
static int g_clicking = 0;
static Point g_clicks[4];
static int g_click_count = 0;
static HWND g_buttons[10];

/* ---------- 도우미 ---------- */

static void utf8_to_wide(const char *s, wchar_t *out, int n)
{
    if (MultiByteToWideChar(CP_UTF8, 0, s, -1, out, n) == 0)
        out[0] = 0;
}

static HFONT make_font(int size, int weight)
{
    return CreateFontW(size, 0, 0, 0, weight, 0, 0, 0, HANGUL_CHARSET, 0, 0,
                       CLEARTYPE_QUALITY, 0, L"맑은 고딕");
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

/* 그림을 상자 안에 비율 유지하며 맞출 때의 배율과 위치 */
static void fit_box(int img_w, int img_h, int bx, int by, int bw, int bh,
                    double *scale, int *ox, int *oy)
{
    double sx = (double)bw / img_w, sy = (double)bh / img_h;
    *scale = sx < sy ? sx : sy;
    *ox = bx + (int)((bw - img_w * *scale) / 2);
    *oy = by + (int)((bh - img_h * *scale) / 2);
}

/* 사진 상자: 둘레에 8픽셀 여백 */
static void photo_fit(double *s, int *ox, int *oy)
{
    fit_box(g_app->photo.width, g_app->photo.height, TBL_X + 8, TBL_Y + 8, TBL_W - 16, TBL_H - 16,
            s, ox, oy);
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

/* 사진 위 표시용 공 색 (밝은 원) */
static COLORREF mark_color(int id)
{
    if (id == BALL_WHITE) return RGB(255, 255, 255);
    if (id == BALL_YELLOW) return RGB(255, 210, 0);
    return RGB(255, 60, 60);
}

/* 당구대 그림용 공 색 */
static COLORREF ball_fill(int id)
{
    if (id == BALL_WHITE) return RGB(248, 248, 242);
    if (id == BALL_YELLOW) return RGB(246, 196, 60);
    return RGB(220, 66, 54);
}

/* 둥근 사각형 채우기. border 가 fill 과 같으면 테두리 없음처럼 보인다 */
static void fill_round(HDC dc, int x, int y, int w, int h, int r, COLORREF fill, COLORREF border)
{
    HBRUSH brush = CreateSolidBrush(fill);
    HPEN pen = CreatePen(PS_SOLID, 1, border);
    HGDIOBJ ob = SelectObject(dc, brush), op = SelectObject(dc, pen);
    RoundRect(dc, x, y, x + w, y + h, r, r);
    SelectObject(dc, ob);
    SelectObject(dc, op);
    DeleteObject(brush);
    DeleteObject(pen);
}

static void fill_rect(HDC dc, int x, int y, int w, int h, COLORREF color)
{
    RECT rc;
    HBRUSH brush = CreateSolidBrush(color);
    rc.left = x; rc.top = y; rc.right = x + w; rc.bottom = y + h;
    FillRect(dc, &rc, brush);
    DeleteObject(brush);
}

/* 원: fill 이 -1 이면 속은 비운다 */
static void circle(HDC dc, int cx, int cy, int r, long fill, COLORREF border, int width)
{
    HPEN pen = CreatePen(PS_SOLID, width, border);
    HBRUSH brush = fill >= 0 ? CreateSolidBrush((COLORREF)fill) : NULL;
    HGDIOBJ op = SelectObject(dc, pen);
    HGDIOBJ ob = SelectObject(dc, brush != NULL ? (HGDIOBJ)brush : GetStockObject(NULL_BRUSH));
    Ellipse(dc, cx - r, cy - r, cx + r + 1, cy + r + 1);
    SelectObject(dc, ob);
    SelectObject(dc, op);
    DeleteObject(pen);
    if (brush != NULL)
        DeleteObject(brush);
}

/* 광택이 있는 공 하나. k = 크게 그릴 때의 배율 (테두리 두께에 곱한다) */
static void draw_ball_k(HDC dc, int cx, int cy, int r, int id, int k)
{
    COLORREF edge = id == BALL_WHITE ? RGB(170, 170, 165) : RGB(60, 30, 20);
    circle(dc, cx, cy, r, (long)ball_fill(id), edge, k);
    circle(dc, cx - r / 3, cy - r / 3, r / 4 + 1, (long)RGB(255, 255, 255), RGB(255, 255, 255), 1);
}

static void text_w(HDC dc, int x, int y, const wchar_t *s, HFONT font, COLORREF color)
{
    HGDIOBJ old = SelectObject(dc, font);
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, color);
    TextOutW(dc, x, y, s, (int)wcslen(s));
    SelectObject(dc, old);
}

static void text_u8(HDC dc, int x, int y, const char *s, HFONT font, COLORREF color)
{
    wchar_t w[512];
    utf8_to_wide(s, w, 512);
    text_w(dc, x, y, w, font, color);
}

/* 사진 위 글씨: 검은 그림자를 깔아 어느 배경에서도 잘 보이게 */
static void label_shadow(HDC dc, int x, int y, const wchar_t *s, COLORREF color)
{
    text_w(dc, x + 1, y + 1, s, g_font_text, RGB(0, 0, 0));
    text_w(dc, x, y, s, g_font_text, color);
}

/* ---------- 당구대 좌표 ↔ 화면 ---------- */

typedef struct {
    double left, top;   /* 플레이 면 왼쪽 위 (화면 픽셀) */
    double s;           /* 1 m 당 픽셀 */
} TableMap;

static TableMap table_map(int bx, int by, int bw, int bh)
{
    TableMap m;
    const Table *t = &g_app->table;
    double sx = (bw - 2.0 * RAIL) / t->length, sy = (bh - 2.0 * RAIL) / t->width;
    m.s = sx < sy ? sx : sy;
    m.left = bx + (bw - t->length * m.s) / 2;
    m.top = by + (bh - t->width * m.s) / 2;
    return m;
}

/* 당구대 좌표는 y 가 위로, 화면은 y 가 아래로 커지므로 뒤집는다 */
static POINT table_to_screen(const TableMap *m, Point p)
{
    POINT q;
    q.x = (LONG)floor(m->left + p.x * m->s + 0.5);
    q.y = (LONG)floor(m->top + (g_app->table.width - p.y) * m->s + 0.5);
    return q;
}

/* 수구 경로에서 처음 목적구에 닿는 점(고스트볼 자리)의 번호. 없으면 -1 */
static int ghost_index(void)
{
    const App *a = g_app;
    int i, target;
    double touch;
    if (a->rec_count == 0)
        return -1;
    target = a->rec[g_sel].first_target;
    touch = a->table.ball_radius * 2.0 * 1.02;
    for (i = 0; i < a->path_count; i++)
        if (hypot(a->path[i].x - a->balls[target].x, a->path[i].y - a->balls[target].y) <= touch)
            return i;
    return -1;
}

/* 굵은 선 펜. dashed = 1 이면 점선 */
static HPEN thick_pen(int width, COLORREF color, int dashed)
{
    LOGBRUSH lb;
    lb.lbStyle = BS_SOLID;
    lb.lbColor = color;
    lb.lbHatch = 0;
    return ExtCreatePen(PS_GEOMETRIC | (dashed ? PS_DASH : PS_SOLID) | PS_ENDCAP_ROUND | PS_JOIN_ROUND,
                        (DWORD)width, &lb, 0, NULL);
}

/* ---------- 부드럽게 그리기 (안티에일리어싱) ----------
 * GDI 로 그린 선과 원은 가장자리가 계단처럼 보인다.
 * 그래서 SS 배 크게 그린 뒤 줄여서 붙인다. 줄일 때 HALFTONE 모드가 주변 픽셀을
 * 평균 내 주므로 가장자리가 부드러워진다. 글씨는 원래 크기로 따로 쓴다 (더 선명함). */
#define SS 3

typedef struct {
    HDC big;
    HBITMAP bmp;
    HGDIOBJ old;
    int x, y, w, h;
} Smooth;

/* (x, y, w, h) 칸을 SS 배 크기로 그릴 준비. 돌려준 DC 에 그린 뒤 smooth_end 를 부른다 */
static HDC smooth_begin(Smooth *sm, HDC dc, int x, int y, int w, int h, COLORREF bg)
{
    sm->x = x; sm->y = y; sm->w = w; sm->h = h;
    sm->big = CreateCompatibleDC(dc);
    sm->bmp = CreateCompatibleBitmap(dc, w * SS, h * SS);
    sm->old = SelectObject(sm->big, sm->bmp);
    fill_rect(sm->big, 0, 0, w * SS, h * SS, bg);
    return sm->big;
}

static void smooth_end(Smooth *sm, HDC dc)
{
    SetStretchBltMode(dc, HALFTONE);
    SetBrushOrgEx(dc, 0, 0, NULL);
    StretchBlt(dc, sm->x, sm->y, sm->w, sm->h, sm->big, 0, 0, sm->w * SS, sm->h * SS, SRCCOPY);
    SelectObject(sm->big, sm->old);
    DeleteObject(sm->bmp);
    DeleteDC(sm->big);
}

/* ---------- 왼쪽: 당구대 그림 ---------- */

/* 경로를 화면 점으로 바꾼다. 앞 점과 너무 가까운 점은 건너뛰어 선이 떨려 보이지 않게 한다 */
static int path_to_points(const TableMap *m, const Point *src, int from, int to, POINT *out, int k)
{
    int i, n = 0;
    for (i = from; i <= to; i++) {
        POINT q = table_to_screen(m, src[i]);
        if (n > 0 && i < to && hypot(q.x - out[n - 1].x, q.y - out[n - 1].y) < 2.5 * k)
            continue;
        out[n++] = q;
    }
    return n;
}

/* 수구 위에 붙이는 "수구" 표시 칸. 위쪽 쿠션에 너무 가까우면 공 아래에 붙인다 */
static RECT cue_badge(const TableMap *m, int k)
{
    RECT b;
    POINT q = table_to_screen(m, g_app->balls[g_app->cue]);
    int r = (int)(g_app->table.ball_radius * m->s + 0.5);
    int w = 50 * k, h = 24 * k, top = q.y - r - 9 * k - h;
    if (top < m->top)
        top = q.y + r + 9 * k;
    b.left = q.x - w / 2;
    b.right = b.left + w;
    b.top = top;
    b.bottom = top + h;
    return b;
}

static void path_line(HDC dc, const POINT *pts, int n, int width, COLORREF color, int dashed)
{
    HPEN pen = thick_pen(width, color, dashed);
    HGDIOBJ old = SelectObject(dc, pen);
    Polyline(dc, pts, n);
    SelectObject(dc, old);
    DeleteObject(pen);
}

/* 당구대의 그림 부분 (k 배 크기 좌표로 그린다) */
static void draw_table_shapes(HDC dc, const TableMap *m, int k)
{
    static POINT pts[MAX_PATH_POINTS];
    const App *a = g_app;
    const Table *t = &a->table;
    int pw = (int)(t->length * m->s + 0.5), ph = (int)(t->width * m->s + 0.5);
    int px = (int)(m->left + 0.5), py = (int)(m->top + 0.5);
    int r = (int)(t->ball_radius * m->s + 0.5);
    int rail = RAIL * k, i, n, g;
    COLORREF dia = RGB(240, 232, 214), white = RGB(255, 255, 255);

    /* 레일(나무) → 쿠션 → 천 */
    fill_round(dc, px - rail, py - rail, pw + 2 * rail, ph + 2 * rail, 30 * k, C_RAIL, C_RAIL);
    fill_rect(dc, px - 7 * k, py - 7 * k, pw + 14 * k, ph + 14 * k, C_CUSHION);
    fill_rect(dc, px, py, pw, ph, C_CLOTH);

    /* 다이아몬드(레일 위 점): 긴 쿠션 8칸, 짧은 쿠션 4칸 */
    for (i = 1; i < 8; i++) {
        int x = px + pw * i / 8;
        circle(dc, x, py - rail / 2 - 3 * k, 3 * k, (long)dia, dia, 1);
        circle(dc, x, py + ph + rail / 2 + 3 * k, 3 * k, (long)dia, dia, 1);
    }
    for (i = 1; i < 4; i++) {
        int y = py + ph * i / 4;
        circle(dc, px - rail / 2 - 3 * k, y, 3 * k, (long)dia, dia, 1);
        circle(dc, px + pw + rail / 2 + 3 * k, y, 3 * k, (long)dia, dia, 1);
    }

    /* 목적구 경로: 주황 실선, 멈추는 곳은 주황 원 */
    if (a->rec_count > 0 && a->target_path_count > 1) {
        n = path_to_points(m, a->target_path, 0, a->target_path_count - 1, pts, k);
        path_line(dc, pts, n, 3 * k, C_ORANGE, 0);
        circle(dc, pts[n - 1].x, pts[n - 1].y, r, -1, C_ORANGE, 2 * k);
    }

    /* 수구 경로: 맞기 전은 점선, 고스트볼은 점선 원, 맞은 뒤는 실선 */
    if (a->rec_count > 0 && a->path_count > 1) {
        g = ghost_index();
        if (g < 0) g = 0;
        if (g > 0) {
            n = path_to_points(m, a->path, 0, g, pts, k);
            path_line(dc, pts, n, 3 * k, white, 1);
        }
        n = path_to_points(m, a->path, g, a->path_count - 1, pts, k);
        path_line(dc, pts, n, 3 * k, white, 0);
        circle(dc, pts[n - 1].x, pts[n - 1].y, r, -1, RGB(225, 232, 255), 2 * k);   /* 수구가 멈추는 곳 */
        if (g > 0) {
            POINT gp = table_to_screen(m, a->path[g]);
            HPEN pen = thick_pen(2 * k, white, 1);
            HGDIOBJ op = SelectObject(dc, pen), ob = SelectObject(dc, GetStockObject(NULL_BRUSH));
            Ellipse(dc, gp.x - r, gp.y - r, gp.x + r, gp.y + r);
            SelectObject(dc, ob);
            SelectObject(dc, op);
            DeleteObject(pen);
        }
    }

    /* 공. 수구는 초록 고리 + "수구" 표시 칸 */
    for (i = 0; i < BALL_COUNT; i++) {
        POINT q;
        if (!a->ball_found[i]) continue;
        q = table_to_screen(m, a->balls[i]);
        if (i == a->cue)
            circle(dc, q.x, q.y, r + 6 * k, -1, C_CUE, 3 * k);
        if (i == BALL_RED1 || i == BALL_RED2)   /* 빨간공은 번호를 쓰므로 광택 점 없이 */
            circle(dc, q.x, q.y, r, (long)ball_fill(i), RGB(60, 30, 20), k);
        else
            draw_ball_k(dc, q.x, q.y, r, i, k);
    }
    if (a->ball_found[a->cue]) {
        RECT b = cue_badge(m, k);
        fill_round(dc, b.left, b.top, b.right - b.left, b.bottom - b.top, b.bottom - b.top, C_CUE, C_CUE);
    }
}

/* 당구대 위 글씨 (원래 크기로 써야 선명하다) */
static void draw_table_labels(HDC dc, const TableMap *m)
{
    const App *a = g_app;
    int r = (int)(a->table.ball_radius * m->s + 0.5), i;
    POINT q;

    /* 빨간공 번호는 공 안에 쓴다 (경로 선과 겹치지 않게) */
    for (i = BALL_RED1; i <= BALL_RED2; i++) {
        RECT box;
        HGDIOBJ old;
        if (!a->ball_found[i]) continue;
        q = table_to_screen(m, a->balls[i]);
        old = SelectObject(dc, g_font_btn);
        SetBkMode(dc, TRANSPARENT);
        box.left = q.x - r + 1; box.right = q.x + r + 1; box.top = q.y - r + 1; box.bottom = q.y + r + 1;
        SetTextColor(dc, RGB(110, 20, 15));
        DrawTextW(dc, i == BALL_RED1 ? L"1" : L"2", -1, &box, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        OffsetRect(&box, -1, -1);
        SetTextColor(dc, RGB(255, 255, 255));
        DrawTextW(dc, i == BALL_RED1 ? L"1" : L"2", -1, &box, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        SelectObject(dc, old);
    }
    if (a->ball_found[a->cue]) {
        RECT b = cue_badge(m, 1);
        HGDIOBJ old = SelectObject(dc, g_font_btn);
        SetBkMode(dc, TRANSPARENT);
        SetTextColor(dc, RGB(255, 255, 255));
        DrawTextW(dc, L"수구", -1, &b, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        SelectObject(dc, old);
    }
}

static void paint_table(HDC dc, int bx, int by, int bw, int bh)
{
    Smooth sm;
    TableMap m1 = table_map(bx, by, bw, bh);   /* 원래 크기 (글씨용) */
    TableMap mk = table_map(0, 0, bw, bh);     /* SS 배 크기 (그림용) */
    HDC big = smooth_begin(&sm, dc, bx, by, bw, bh, C_BG);
    mk.left *= SS;
    mk.top *= SS;
    mk.s *= SS;
    draw_table_shapes(big, &mk, SS);
    smooth_end(&sm, dc);
    draw_table_labels(dc, &m1);
}

/* ---------- 왼쪽: 원본 사진 (모서리 확인/찍기용) ---------- */

static void paint_photo(HDC dc)
{
    App *a = g_app;
    double s;
    int ox, oy, i;
    HPEN pen;
    HGDIOBJ old;

    fill_round(dc, TBL_X, TBL_Y, TBL_W, TBL_H, 24, RGB(34, 38, 50), RGB(34, 38, 50));
    if (a->photo.pixels == NULL) {
        text_w(dc, TBL_X + 300, TBL_Y + 230, L"[사진 열기]로 당구대 사진(BMP)을 열어 주세요.",
               g_font_text, RGB(200, 205, 220));
        return;
    }
    photo_fit(&s, &ox, &oy);
    draw_dib(dc, &g_photo_dib, ox, oy, s);

    /* 모서리 사각형 */
    if (a->corner_count == 4 && !g_clicking) {
        pen = CreatePen(PS_SOLID, 2, C_GREEN);
        old = SelectObject(dc, pen);
        MoveToEx(dc, ox + (int)(a->corners[3].x * s), oy + (int)(a->corners[3].y * s), NULL);
        for (i = 0; i < 4; i++)
            LineTo(dc, ox + (int)(a->corners[i].x * s), oy + (int)(a->corners[i].y * s));
        SelectObject(dc, old);
        DeleteObject(pen);
        for (i = 0; i < 4; i++) {
            wchar_t num[4] = { (wchar_t)(L'1' + i), 0 };
            int cx = ox + (int)(a->corners[i].x * s), cy = oy + (int)(a->corners[i].y * s);
            circle(dc, cx, cy, 6, -1, C_GREEN, 2);
            label_shadow(dc, cx + 8, cy - 22, num, C_GREEN);
        }
    }
    /* 찍는 중인 점 */
    if (g_clicking)
        for (i = 0; i < g_click_count; i++) {
            wchar_t num[4] = { (wchar_t)(L'1' + i), 0 };
            int cx = ox + (int)(g_clicks[i].x * s), cy = oy + (int)(g_clicks[i].y * s);
            circle(dc, cx, cy, 6, -1, RGB(255, 0, 255), 2);
            label_shadow(dc, cx + 8, cy - 22, num, RGB(255, 0, 255));
        }

    /* 찾은 공을 사진 위에 다시 표시 (원근 보정이 맞는지 눈으로 확인) */
    if (a->has_homography)
        for (i = 0; i < BALL_COUNT; i++) {
            Point p, q;
            int rad;
            if (!a->ball_found[i]) continue;
            p = homography_apply(&a->table_to_photo, a->balls[i]);
            q.x = a->balls[i].x + a->table.ball_radius * 1.6;
            q.y = a->balls[i].y;
            q = homography_apply(&a->table_to_photo, q);
            rad = (int)(hypot(q.x - p.x, q.y - p.y) * s) + 2;
            circle(dc, ox + (int)(p.x * s), oy + (int)(p.y * s), rad, -1, mark_color(i), 2);
            if (i == a->cue) {
                circle(dc, ox + (int)(p.x * s), oy + (int)(p.y * s), rad + 5, -1, C_GREEN, 3);
                label_shadow(dc, ox + (int)(p.x * s) - 16, oy + (int)(p.y * s) - rad - 30, L"수구", C_GREEN);
            }
        }
}

/* ---------- 오른쪽 카드의 그림 아이콘 (k 배 크기로 그린다) ---------- */

/* 두께: 목적구(색 공)와 수구(테두리 원)가 겹친 정도 */
static void icon_thickness(HDC dc, int cx, int cy, int k, const Recommendation *r)
{
    int rad = 24 * k;
    double off = 2.0 * rad * (1.0 - r->thickness);   /* 정면이면 0, 스치면 지름만큼 */
    int side = r->hit_side;
    int tx = cx - (int)(side * off / 2), ux = cx + (int)(side * off / 2);
    draw_ball_k(dc, tx, cy, rad, r->first_target, k);
    circle(dc, ux, cy, rad, -1, C_TEXT, 3 * k);
}

/* 당점: 수구 정면에 빨간 점 */
static void icon_tip(HDC dc, int cx, int cy, int k, const Shot *s)
{
    int rad = 30 * k;
    HPEN pen = CreatePen(PS_SOLID, k, RGB(200, 200, 190));
    HGDIOBJ old;
    circle(dc, cx, cy, rad, (long)RGB(250, 248, 240), C_TEXT, 2 * k);
    old = SelectObject(dc, pen);
    MoveToEx(dc, cx - rad + 3 * k, cy, NULL); LineTo(dc, cx + rad - 2 * k, cy);
    MoveToEx(dc, cx, cy - rad + 3 * k, NULL); LineTo(dc, cx, cy + rad - 2 * k);
    SelectObject(dc, old);
    DeleteObject(pen);
    /* 당점 값은 반지름 단위 (-0.5 ~ +0.5) */
    circle(dc, cx + (int)(s->tip_side * rad), cy - (int)(s->tip_vert * rad), 6 * k,
           (long)RGB(220, 66, 54), RGB(220, 66, 54), 1);
}

/* 화살표 머리: (x,y) 끝에서 (dx,dy) 방향 */
static void arrow_head(HDC dc, double x, double y, double dx, double dy, COLORREF color, int k)
{
    POINT p[3];
    double len = hypot(dx, dy);
    HBRUSH brush = CreateSolidBrush(color);
    HPEN pen = CreatePen(PS_SOLID, 1, color);
    HGDIOBJ ob = SelectObject(dc, brush), op = SelectObject(dc, pen);
    dx /= len; dy /= len;
    p[0].x = (LONG)(x + dx * 9 * k);  p[0].y = (LONG)(y + dy * 9 * k);
    p[1].x = (LONG)(x - dy * 7 * k);  p[1].y = (LONG)(y + dx * 7 * k);
    p[2].x = (LONG)(x + dy * 7 * k);  p[2].y = (LONG)(y - dx * 7 * k);
    Polygon(dc, p, 3);
    SelectObject(dc, ob);
    SelectObject(dc, op);
    DeleteObject(brush);
    DeleteObject(pen);
}

/* 회전: 좌우 회전은 둥근 화살표, 밀기/끌기는 위/아래 화살표 */
static void icon_spin(HDC dc, int cx, int cy, int k, const Shot *s)
{
    int has_side = fabs(s->tip_side) >= 0.05, has_vert = fabs(s->tip_vert) >= 0.05;
    int rad = 24 * k;
    HPEN pen;
    HGDIOBJ old;

    if (!has_side && !has_vert) {
        circle(dc, cx, cy, rad, -1, C_LINE, 3 * k);
        circle(dc, cx, cy, 4 * k, (long)C_GRAY, C_GRAY, 1);
        return;
    }
    pen = thick_pen(4 * k, C_BLUE, 0);
    old = SelectObject(dc, pen);
    if (has_side) {
        /* 원호 280도. 오른쪽 회전 = 시계 방향 */
        POINT p[41];
        double dir = s->tip_side > 0 ? -1.0 : 1.0, start = s->tip_side > 0 ? 100.0 : 80.0;
        double th = 0;
        int j;
        for (j = 0; j <= 40; j++) {
            th = (start + dir * 280.0 * j / 40) * 3.14159265 / 180.0;
            p[j].x = cx + (LONG)(rad * cos(th));
            p[j].y = cy - (LONG)(rad * sin(th));
        }
        Polyline(dc, p, 41);
        arrow_head(dc, p[40].x, p[40].y, dir * -sin(th), dir * -cos(th), C_BLUE, k);
    }
    if (has_vert) {
        int len = (has_side ? 10 : 22) * k, up = s->tip_vert > 0 ? -1 : 1;
        MoveToEx(dc, cx, cy - up * len, NULL);
        LineTo(dc, cx, cy + up * (len - 4 * k));
        arrow_head(dc, cx, cy + up * (len - 4 * k), 0, up, C_BLUE, k);
    }
    SelectObject(dc, old);
    DeleteObject(pen);
}

/* 세기: 10칸 막대 */
static void icon_power(HDC dc, int x, int cy, int level)
{
    int i;
    for (i = 0; i < 10; i++)
        fill_round(dc, x + i * 16, cy - 16, 12, 32, 6,
                   i < level ? C_BLUE : RGB(226, 230, 242), i < level ? C_BLUE : RGB(226, 230, 242));
}

/* ---------- 오른쪽: 카드 5칸 ---------- */

static void rotation_words(const Shot *s, char *buf, int size)
{
    const char *v = s->tip_vert >= 0.05 ? "밀기" : s->tip_vert <= -0.05 ? "끌기" : NULL;
    const char *h = s->tip_side >= 0.05 ? "우회전" : s->tip_side <= -0.05 ? "좌회전" : NULL;
    if (v && h)      snprintf(buf, (size_t)size, "%s + %s", v, h);
    else if (v)      snprintf(buf, (size_t)size, "%s", v);
    else if (h)      snprintf(buf, (size_t)size, "%s", h);
    else             snprintf(buf, (size_t)size, "무회전");
}

static const char *rotation_hint(const Shot *s)
{
    if (s->tip_vert >= 0.05)  return "맞힌 뒤 수구가 앞으로 더 나갑니다";
    if (s->tip_vert <= -0.05) return "맞힌 뒤 수구가 뒤로 끌려옵니다";
    if (fabs(s->tip_side) >= 0.05) return "쿠션에 맞고 꺾이는 각이 달라집니다";
    return "두께대로 자연스럽게 갈라집니다";
}

static void paint_cards(HDC dc)
{
    static const wchar_t *labels[5] = { L"목적구", L"두께", L"당점", L"회전", L"세기" };
    const App *a = g_app;
    const Recommendation *r = a->rec_count > 0 ? &a->rec[g_sel] : NULL;
    int row_h = (CARD_H - 24) / 5, i;
    int lx = CARD_X + 26, icx = CARD_X + CARD_W - 66;
    char value[128], sub[128];
    Smooth sm;
    HDC big;
    const int box = 110, c = box / 2 * SS;   /* 아이콘 칸 크기, 큰 그림에서의 가운데 */

    fill_round(dc, CARD_X, CARD_Y, CARD_W, CARD_H, 22, C_CARD, C_LINE);

    for (i = 0; i < 5; i++) {
        int y = CARD_Y + 12 + i * row_h, cy = y + row_h / 2;
        if (i > 0)
            fill_rect(dc, CARD_X + 22, y, CARD_W - 44, 1, C_LINE);
        text_w(dc, lx, y + 26, labels[i], g_font_label, C_GRAY);

        if (r == NULL) {
            text_w(dc, lx, y + 52, L"—", g_font_value, RGB(200, 204, 214));
            continue;
        }
        value[0] = sub[0] = '\0';
        switch (i) {
        case 0:
            snprintf(value, sizeof value, "%s", ball_name(r->first_target));
            snprintf(sub, sizeof sub, "수구(%s)로 먼저 맞힐 공", ball_name(a->cue));
            big = smooth_begin(&sm, dc, icx - box / 2, cy - box / 2, box, box, C_CARD);
            draw_ball_k(big, c, c, 30 * SS, r->first_target, SS);
            smooth_end(&sm, dc);
            break;
        case 1:
            if (r->hit_side == 0 || r->thickness > 0.94)
                snprintf(value, sizeof value, "정면");
            else
                snprintf(value, sizeof value, "%s %s", r->hit_side < 0 ? "왼쪽" : "오른쪽",
                         shot_thickness_text(r->thickness));
            snprintf(sub, sizeof sub, "목적구와 %.0f%% 겹치게", r->thickness * 100.0);
            big = smooth_begin(&sm, dc, icx - box / 2, cy - box / 2, box, box, C_CARD);
            icon_thickness(big, c, c, SS, r);
            smooth_end(&sm, dc);
            break;
        case 2: {
            char *cut;
            shot_tip_text(r->shot.tip_side, r->shot.tip_vert, value, sizeof value);
            cut = strstr(value, " (");        /* "(왼쪽 회전)" 부분은 회전 칸에서 보여 준다 */
            if (cut != NULL) *cut = '\0';
            snprintf(sub, sizeof sub, "수구 정면을 시계로 봤을 때");
            big = smooth_begin(&sm, dc, icx - box / 2, cy - box / 2, box, box, C_CARD);
            icon_tip(big, c, c, SS, &r->shot);
            smooth_end(&sm, dc);
            break;
        }
        case 3:
            rotation_words(&r->shot, value, sizeof value);
            snprintf(sub, sizeof sub, "%s", rotation_hint(&r->shot));
            big = smooth_begin(&sm, dc, icx - box / 2, cy - box / 2, box, box, C_CARD);
            icon_spin(big, c, c, SS, &r->shot);
            smooth_end(&sm, dc);
            break;
        case 4:
            snprintf(value, sizeof value, "%d / 10", r->power_level);
            snprintf(sub, sizeof sub, "초속 %.1f m/s", r->shot.speed);
            icon_power(dc, CARD_X + CARD_W - 26 - 156, cy, r->power_level);
            break;
        }
        text_u8(dc, lx, y + 50, value, g_font_value, C_TEXT);
        text_u8(dc, lx, y + 92, sub, g_font_small, C_GRAY);
    }
}

/* ---------- 화면 전체 ---------- */

static void paint_header(HDC dc)
{
    Smooth sm;
    HDC big;
    fill_rect(dc, 0, 0, CLIENT_W, HEAD_H, C_NAVY);
    big = smooth_begin(&sm, dc, 18, HEAD_H / 2 - 14, 28, 28, C_NAVY);
    draw_ball_k(big, 14 * SS, 14 * SS, 11 * SS, BALL_RED1, SS);
    smooth_end(&sm, dc);
    text_w(dc, 54, 14, L"CueRater  —  4구 샷 추천", g_font_title, RGB(255, 255, 255));
}

static void paint_legend(HDC dc)
{
    HPEN pen;
    HGDIOBJ old;
    int y = LEGEND_Y + 10;

    pen = thick_pen(3, C_GRAY, 1);
    old = SelectObject(dc, pen);
    MoveToEx(dc, TBL_X + 4, y, NULL); LineTo(dc, TBL_X + 38, y);
    SelectObject(dc, old); DeleteObject(pen);
    text_w(dc, TBL_X + 46, y - 10, L"수구 (맞기 전)", g_font_small, C_GRAY);

    pen = thick_pen(3, C_GRAY, 0);
    old = SelectObject(dc, pen);
    MoveToEx(dc, TBL_X + 166, y, NULL); LineTo(dc, TBL_X + 200, y);
    SelectObject(dc, old); DeleteObject(pen);
    text_w(dc, TBL_X + 208, y - 10, L"수구 (맞은 뒤)", g_font_small, C_GRAY);

    pen = thick_pen(3, C_ORANGE, 0);
    old = SelectObject(dc, pen);
    MoveToEx(dc, TBL_X + 326, y, NULL); LineTo(dc, TBL_X + 360, y);
    SelectObject(dc, old); DeleteObject(pen);
    text_w(dc, TBL_X + 368, y - 10, L"목적구 경로", g_font_small, C_GRAY);

    pen = thick_pen(2, C_GRAY, 1);
    old = SelectObject(dc, pen);
    SelectObject(dc, GetStockObject(NULL_BRUSH));
    Ellipse(dc, TBL_X + 470, y - 9, TBL_X + 488, y + 9);
    SelectObject(dc, old); DeleteObject(pen);
    text_w(dc, TBL_X + 496, y - 10, L"고스트볼: 맞는 순간 수구 자리", g_font_small, C_GRAY);

    {
        RECT b;
        HGDIOBJ old_font;
        b.left = TBL_X + 730; b.top = y - 11; b.right = b.left + 46; b.bottom = y + 11;
        fill_round(dc, b.left, b.top, 46, 22, 22, C_CUE, C_CUE);
        old_font = SelectObject(dc, g_font_small);
        SetTextColor(dc, RGB(255, 255, 255));
        DrawTextW(dc, L"수구", -1, &b, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        SelectObject(dc, old_font);
        text_w(dc, TBL_X + 784, y - 10, L"지금 칠 공", g_font_small, C_GRAY);
    }
}

static void paint_all(HWND hwnd, HDC dc)
{
    App *a = g_app;
    RECT rc;
    char info[256];
    wchar_t wmsg[600];

    GetClientRect(hwnd, &rc);
    fill_rect(dc, 0, 0, rc.right, rc.bottom, C_BG);
    paint_header(dc);

    if (g_view == VIEW_RESULT && !g_clicking)
        paint_table(dc, TBL_X, TBL_Y, TBL_W, TBL_H);
    else
        paint_photo(dc);

    /* 그림 아래 한 줄 정보 */
    if (a->rec_count > 0) {
        const Recommendation *r = &a->rec[g_sel];
        snprintf(info, sizeof info, "추천 %d / %d   ·   방향 %.1f°   ·   성공 폭 ±%.1f°   ·   쿠션 %d회",
                 g_sel + 1, a->rec_count, r->shot.angle_deg, r->margin_deg * 0.5, r->cushions);
    } else if (g_analyzed && a->has_homography) {
        snprintf(info, sizeof info, "득점 가능한 샷이 없습니다");
    } else if (a->has_homography) {
        snprintf(info, sizeof info, "[분석]을 누르면 %s 기준 추천 샷이 나옵니다", ball_name(a->cue));
    } else {
        snprintf(info, sizeof info, "모서리를 확인한 뒤 [분석]을 누르면 추천 샷이 나옵니다");
    }
    text_u8(dc, TBL_X + 4, INFO_Y, info, g_font_text, C_GRAY);
    paint_legend(dc);
    paint_cards(dc);

    /* 상태 메시지 */
    fill_round(dc, TBL_X, MSG_Y, TBL_W, 38, 18, RGB(228, 234, 252), RGB(228, 234, 252));
    circle(dc, TBL_X + 20, MSG_Y + 19, 4, (long)C_BLUE, C_BLUE, 1);
    utf8_to_wide(a->message, wmsg, 600);
    text_w(dc, TBL_X + 34, MSG_Y + 9, wmsg, g_font_text, RGB(40, 64, 150));
}

/* 버튼 하나 그리기 (WM_DRAWITEM) */
static void draw_button(const DRAWITEMSTRUCT *d)
{
    HDC dc = d->hDC;
    int id = (int)d->CtlID;
    int top_row = id <= ID_ANALYZE;
    int primary = id == ID_ANALYZE || id == ID_SAVE;
    int pressed = (d->itemState & ODS_SELECTED) != 0, disabled = (d->itemState & ODS_DISABLED) != 0;
    int w = d->rcItem.right - d->rcItem.left, h = d->rcItem.bottom - d->rcItem.top;
    COLORREF fill, border, ink;
    wchar_t text[64];
    RECT rc = d->rcItem;

    if (primary) {
        fill = pressed ? RGB(52, 80, 200) : C_BLUE;
        border = fill;
        ink = RGB(255, 255, 255);
    } else if (top_row) {
        fill = pressed ? RGB(70, 88, 140) : C_NAVY2;
        border = fill;
        ink = RGB(235, 240, 255);
    } else {
        fill = pressed ? RGB(232, 236, 246) : RGB(255, 255, 255);
        border = RGB(200, 206, 222);
        ink = C_TEXT;
    }
    if (disabled) {
        fill = top_row ? C_NAVY2 : RGB(246, 247, 250);
        border = top_row ? C_NAVY2 : C_LINE;
        ink = top_row ? RGB(120, 132, 170) : RGB(184, 188, 200);
    }
    if (id == ID_CUE && !disabled)
        border = C_CUE;                                  /* 수구 버튼은 "수구" 표시와 같은 초록 테두리 */
    fill_rect(dc, 0, 0, w, h, top_row ? C_NAVY : C_BG);   /* 둥근 모서리 바깥 */
    fill_round(dc, 0, 0, w, h, 12, fill, border);

    if (id == ID_CUE) {   /* 지금 수구를 공 그림으로 보여 준다 */
        Smooth sm;
        HDC big = smooth_begin(&sm, dc, 12, h / 2 - 10, 20, 20, fill);
        draw_ball_k(big, 10 * SS, 10 * SS, 8 * SS, g_app->cue, SS);
        smooth_end(&sm, dc);
        rc.left += 26;
    }
    GetWindowTextW(d->hwndItem, text, 64);
    SelectObject(dc, g_font_btn);
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, ink);
    DrawTextW(dc, text, -1, &rc, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
}

/* 지금 상태에 맞게 아래 줄 버튼을 켜고 끈다 */
static void update_buttons(void)
{
    App *a = g_app;
    int has_result = a->has_homography;
    EnableWindow(g_buttons[ID_PREV - ID_OPEN], a->rec_count > 1);
    EnableWindow(g_buttons[ID_NEXT - ID_OPEN], a->rec_count > 1);
    EnableWindow(g_buttons[ID_VIEW - ID_OPEN], has_result);
    EnableWindow(g_buttons[ID_SAVE - ID_OPEN], has_result);
    SetWindowTextW(g_buttons[ID_VIEW - ID_OPEN],
                   g_view == VIEW_RESULT ? L"사진 보기" : L"결과 보기");
    SetWindowTextW(g_buttons[ID_CUE - ID_OPEN],
                   a->cue == BALL_WHITE ? L"수구: 흰공" : L"수구: 노란공");
    InvalidateRect(g_buttons[ID_CUE - ID_OPEN], NULL, FALSE);
    if (!has_result)
        g_view = VIEW_PHOTO;
}

/* ---------- 버튼 동작 ---------- */

static void refresh_photo(void)
{
    dib_build(&g_photo_dib, &g_app->photo);
    g_view = VIEW_PHOTO;
    g_sel = 0;
    g_analyzed = 0;
}

/* 추천 i 번을 고르고 그 경로를 다시 계산 */
static void select_rec(int i)
{
    SimResult r;
    App *a = g_app;
    if (a->rec_count == 0)
        return;
    g_sel = (i + a->rec_count) % a->rec_count;
    memset(&r, 0, sizeof r);
    r.path = a->path;
    r.path_capacity = MAX_PATH_POINTS;
    r.target_path = a->target_path;
    shot_simulate(&a->table, a->balls, a->cue, &a->rec[g_sel].shot, &r);
    a->path_count = r.path_count;
    a->target_path_count = r.target_path_count;
}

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
    refresh_photo();
}

static void on_analyze(HWND hwnd)
{
    HCURSOR old = SetCursor(LoadCursor(NULL, IDC_WAIT));
    snprintf(g_app->message, sizeof g_app->message, "분석 중... (몇 초 걸립니다)");
    InvalidateRect(hwnd, NULL, FALSE);
    UpdateWindow(hwnd);
    g_clicking = 0;
    app_analyze(g_app);
    g_analyzed = 1;
    g_sel = 0;
    g_view = g_app->has_homography ? VIEW_RESULT : VIEW_PHOTO;
    SetCursor(old);
}

/* 왼쪽 당구대 그림을 result.bmp 로 저장 */
static void on_save(void)
{
    App *a = g_app;
    BITMAPINFO bi;
    void *bits = NULL;
    HDC mem = CreateCompatibleDC(NULL);
    HBITMAP bmp;
    HGDIOBJ old;
    Image img;
    int x, y, ok = 0;

    memset(&bi, 0, sizeof bi);
    bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bi.bmiHeader.biWidth = TBL_W;
    bi.bmiHeader.biHeight = -TBL_H;   /* 위 줄부터 */
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 32;
    bi.bmiHeader.biCompression = BI_RGB;
    bmp = CreateDIBSection(mem, &bi, DIB_RGB_COLORS, &bits, NULL, 0);
    if (bmp != NULL && bits != NULL) {
        old = SelectObject(mem, bmp);
        fill_rect(mem, 0, 0, TBL_W, TBL_H, C_BG);
        paint_table(mem, 0, 0, TBL_W, TBL_H);
        GdiFlush();
        if (image_create(&img, TBL_W, TBL_H) == 0) {
            for (y = 0; y < TBL_H; y++)
                for (x = 0; x < TBL_W; x++) {
                    const unsigned char *p = (const unsigned char *)bits + ((size_t)y * TBL_W + x) * 4;
                    unsigned char *q = image_at(&img, x, y);
                    q[0] = p[2];   /* 윈도우는 BGR 순서 */
                    q[1] = p[1];
                    q[2] = p[0];
                }
            ok = bmp_save("result.bmp", &img) == 0;
            image_free(&img);
        }
        SelectObject(mem, old);
        DeleteObject(bmp);
    }
    DeleteDC(mem);

    if (ok) {
        wchar_t full[MAX_PATH];
        char full8[MAX_PATH * 3];
        GetFullPathNameW(L"result.bmp", MAX_PATH, full, NULL);
        WideCharToMultiByte(CP_UTF8, 0, full, -1, full8, sizeof full8, NULL, NULL);
        snprintf(a->message, sizeof a->message, "저장했습니다: %s", full8);
    } else {
        snprintf(a->message, sizeof a->message, "result.bmp 저장에 실패했습니다.");
    }
}

static void on_photo_click(int mx, int my)
{
    App *a = g_app;
    double s;
    int ox, oy;
    Point p;

    if (!g_clicking || a->photo.pixels == NULL)
        return;
    photo_fit(&s, &ox, &oy);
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
        refresh_photo();
    }
}

static LRESULT CALLBACK window_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg) {
    case WM_CREATE: {
        static const wchar_t *labels[10] = {
            L"사진 열기", L"자동 모서리", L"모서리 찍기", L"긴쿠션 바꾸기", L"수구 바꾸기", L"분석",
            L"◀  이전 추천", L"다음 추천  ▶", L"결과 보기", L"result.bmp 저장"
        };
        static const int top_w[6] = { 98, 106, 106, 118, 140, 90 };   /* 머리줄 버튼 너비 */
        int i, top_x = CLIENT_W - 16 - (98 + 106 + 106 + 118 + 140 + 90) - 5 * 8;
        for (i = 0; i < 10; i++) {
            int x, y, w, h;
            if (i < 6) {   /* 머리줄 오른쪽 */
                w = top_w[i]; h = 36;
                x = top_x;
                top_x += w + 8;
                y = (HEAD_H - h) / 2;
            } else {       /* 당구대 그림 아래 */
                w = 176; h = 44;
                x = TBL_X + (i - 6) * (w + 14);
                y = BTN_Y;
            }
            g_buttons[i] = CreateWindowW(L"BUTTON", labels[i], WS_CHILD | WS_VISIBLE | BS_OWNERDRAW,
                                         x, y, w, h, hwnd, (HMENU)(INT_PTR)(ID_OPEN + i),
                                         GetModuleHandleW(NULL), NULL);
        }
        update_buttons();
        return 0;
    }
    case WM_DRAWITEM:
        draw_button((const DRAWITEMSTRUCT *)lp);
        return TRUE;

    case WM_COMMAND:
        switch (LOWORD(wp)) {
        case ID_OPEN:
            on_open(hwnd);
            break;
        case ID_AUTO:
            g_clicking = 0;
            app_auto_corners(g_app);
            refresh_photo();
            break;
        case ID_CLICK:
            if (g_app->photo.pixels == NULL) break;
            g_clicking = 1;
            g_click_count = 0;
            g_view = VIEW_PHOTO;
            snprintf(g_app->message, sizeof g_app->message,
                     "쿠션 코가 만나는 모서리 4곳을 시계 방향으로 찍어 주세요. "
                     "1번→2번은 긴 쿠션입니다. 1번 모서리를 찍어 주세요.");
            break;
        case ID_ROTATE:
            app_rotate_corners(g_app);
            refresh_photo();
            break;
        case ID_CUE:
            g_app->cue = (g_app->cue == BALL_WHITE) ? BALL_YELLOW : BALL_WHITE;
            g_app->rec_count = 0;
            g_app->path_count = 0;
            g_app->target_path_count = 0;
            g_sel = 0;
            g_analyzed = 0;
            snprintf(g_app->message, sizeof g_app->message, "수구를 %s(으)로 바꿨습니다. [분석]을 눌러 주세요.",
                     g_app->cue == BALL_WHITE ? "흰공" : "노란공");
            break;
        case ID_ANALYZE:
            on_analyze(hwnd);
            break;
        case ID_PREV:
            select_rec(g_sel - 1);
            g_view = VIEW_RESULT;
            break;
        case ID_NEXT:
            select_rec(g_sel + 1);
            g_view = VIEW_RESULT;
            break;
        case ID_VIEW:
            g_view = g_view == VIEW_RESULT ? VIEW_PHOTO : VIEW_RESULT;
            break;
        case ID_SAVE:
            on_save();
            break;
        }
        update_buttons();
        InvalidateRect(hwnd, NULL, FALSE);
        return 0;

    case WM_LBUTTONDOWN:
        on_photo_click((short)LOWORD(lp), (short)HIWORD(lp));
        update_buttons();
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
    RECT rc;
    DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX;
    HINSTANCE inst = GetModuleHandleW(NULL);

    g_app = app;
    g_font_title = make_font(24, FW_BOLD);
    g_font_btn   = make_font(17, FW_SEMIBOLD);
    g_font_text  = make_font(18, FW_NORMAL);
    g_font_small = make_font(15, FW_NORMAL);
    g_font_label = make_font(17, FW_NORMAL);
    g_font_value = make_font(30, FW_BOLD);
    if (photo_path != NULL) {
        app_load_photo(app, photo_path);
        refresh_photo();
    }

    memset(&wc, 0, sizeof wc);
    wc.lpfnWndProc = window_proc;
    wc.hInstance = inst;
    wc.hCursor = LoadCursor(NULL, IDC_ARROW);
    wc.lpszClassName = L"CueRaterWindow";
    RegisterClassW(&wc);

    /* 창 안쪽이 정확히 CLIENT_W x CLIENT_H 가 되도록 테두리 크기를 더한다 */
    rc.left = 0; rc.top = 0; rc.right = CLIENT_W; rc.bottom = CLIENT_H;
    AdjustWindowRect(&rc, style, FALSE);
    hwnd = CreateWindowW(L"CueRaterWindow", L"CueRater - 4구 샷 추천", style,
                         CW_USEDEFAULT, CW_USEDEFAULT, rc.right - rc.left, rc.bottom - rc.top,
                         NULL, NULL, inst, NULL);
    if (hwnd == NULL)
        return -1;
    ShowWindow(hwnd, SW_SHOW);
    UpdateWindow(hwnd);

    while (GetMessageW(&msg, NULL, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    dib_free(&g_photo_dib);
    DeleteObject(g_font_title);
    DeleteObject(g_font_btn);
    DeleteObject(g_font_text);
    DeleteObject(g_font_small);
    DeleteObject(g_font_label);
    DeleteObject(g_font_value);
    return 0;
}

#endif /* _WIN32 */
