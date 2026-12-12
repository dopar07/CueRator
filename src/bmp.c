/*
 * bmp.c — 그림 파일 읽기/쓰기
 * 담당: 김민재
 *
 * BMP 파일 구조 (리틀 엔디언)
 *   0  'B''M'
 *   10 픽셀 데이터 시작 위치 (4바이트)
 *   18 가로 (4바이트), 22 세로 (4바이트, 음수면 위에서부터 저장)
 *   28 픽셀당 비트 수 (2바이트), 30 압축 방식 (4바이트, 0 = 없음)
 *   한 줄은 4바이트 배수가 되도록 뒤에 0을 채운다. 색 순서는 B, G, R.
 *
 * 휴대폰 사진(JPG)은 그림판에서 "다른 이름으로 저장 → BMP"로 바꿔서 쓴다.
 */
#include "bmp.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#include <windows.h>
#endif

int image_create(Image *img, int width, int height)
{
    img->width = width;
    img->height = height;
    img->pixels = (unsigned char *)calloc((size_t)width * height * 3, 1);
    return img->pixels != NULL ? 0 : -1;
}

void image_free(Image *img)
{
    free(img->pixels);
    img->pixels = NULL;
    img->width = 0;
    img->height = 0;
}

unsigned char *image_at(const Image *img, int x, int y)
{
    return img->pixels + ((size_t)y * img->width + x) * 3;
}

static unsigned int read_u32(const unsigned char *p)
{
    return (unsigned int)p[0] | ((unsigned int)p[1] << 8) |
           ((unsigned int)p[2] << 16) | ((unsigned int)p[3] << 24);
}

static unsigned int read_u16(const unsigned char *p)
{
    return (unsigned int)p[0] | ((unsigned int)p[1] << 8);
}

static void write_u32(unsigned char *p, unsigned int v)
{
    p[0] = (unsigned char)(v & 0xFF);
    p[1] = (unsigned char)((v >> 8) & 0xFF);
    p[2] = (unsigned char)((v >> 16) & 0xFF);
    p[3] = (unsigned char)((v >> 24) & 0xFF);
}

static void write_u16(unsigned char *p, unsigned int v)
{
    p[0] = (unsigned char)(v & 0xFF);
    p[1] = (unsigned char)((v >> 8) & 0xFF);
}

/* 윈도우에서 한글 경로(UTF-8)도 열 수 있게 한다 */
static FILE *open_file(const char *path, const char *mode)
{
#ifdef _WIN32
    wchar_t wpath[1024], wmode[8];
    if (MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, path, -1, wpath, 1024) > 0 &&
        MultiByteToWideChar(CP_UTF8, 0, mode, -1, wmode, 8) > 0) {
        FILE *fp = _wfopen(wpath, wmode);
        if (fp != NULL)
            return fp;
    }
#endif
    return fopen(path, mode);
}

int bmp_load(const char *path, Image *img)
{
    unsigned char header[54];
    unsigned char *row;
    unsigned int offset, bpp, compression;
    int width, height, top_down, row_size, bytes, x, i;
    FILE *fp = open_file(path, "rb");

    img->pixels = NULL;
    if (fp == NULL)
        return -1;
    if (fread(header, 1, 54, fp) != 54 || header[0] != 'B' || header[1] != 'M') {
        fclose(fp);
        return -2;
    }
    offset      = read_u32(header + 10);
    width       = (int)read_u32(header + 18);
    height      = (int)read_u32(header + 22);
    bpp         = read_u16(header + 28);
    compression = read_u32(header + 30);

    /* 32비트는 압축 방식이 3(BITFIELDS)으로 저장되는 경우가 많다 (BGRA 순서로 가정) */
    if ((bpp != 24 && bpp != 32) || (compression != 0 && !(compression == 3 && bpp == 32))) {
        fclose(fp);
        return -3;
    }
    top_down = height < 0;
    if (top_down)
        height = -height;
    if (width <= 0 || height <= 0 || width > 20000 || height > 20000) {
        fclose(fp);
        return -3;
    }

    bytes = (int)bpp / 8;
    row_size = ((width * (int)bpp + 31) / 32) * 4;
    row = (unsigned char *)malloc((size_t)row_size);
    if (row == NULL || image_create(img, width, height) != 0) {
        free(row);
        fclose(fp);
        return -1;
    }

    for (i = 0; i < height; i++) {
        int y = top_down ? i : height - 1 - i;   /* 보통 BMP는 아래 줄부터 저장 */
        if (fseek(fp, (long)offset + (long)i * row_size, SEEK_SET) != 0 ||
            fread(row, 1, (size_t)row_size, fp) != (size_t)row_size) {
            free(row);
            image_free(img);
            fclose(fp);
            return -2;
        }
        for (x = 0; x < width; x++) {
            unsigned char *src = row + x * bytes;
            unsigned char *dst = image_at(img, x, y);
            dst[0] = src[2];  /* R */
            dst[1] = src[1];  /* G */
            dst[2] = src[0];  /* B */
        }
    }
    free(row);
    fclose(fp);
    return 0;
}

int bmp_save(const char *path, const Image *img)
{
    unsigned char header[54];
    unsigned char *row;
    int row_size = (img->width * 3 + 3) / 4 * 4;
    int x, i;
    FILE *fp = open_file(path, "wb");

    if (fp == NULL)
        return -1;
    memset(header, 0, sizeof header);
    header[0] = 'B';
    header[1] = 'M';
    write_u32(header + 2, (unsigned int)(54 + row_size * img->height));
    write_u32(header + 10, 54);
    write_u32(header + 14, 40);
    write_u32(header + 18, (unsigned int)img->width);
    write_u32(header + 22, (unsigned int)img->height);
    write_u16(header + 26, 1);
    write_u16(header + 28, 24);
    write_u32(header + 34, (unsigned int)(row_size * img->height));
    fwrite(header, 1, 54, fp);

    row = (unsigned char *)calloc((size_t)row_size, 1);
    if (row == NULL) {
        fclose(fp);
        return -1;
    }
    for (i = 0; i < img->height; i++) {
        int y = img->height - 1 - i;
        for (x = 0; x < img->width; x++) {
            const unsigned char *src = image_at(img, x, y);
            row[x * 3 + 0] = src[2];
            row[x * 3 + 1] = src[1];
            row[x * 3 + 2] = src[0];
        }
        fwrite(row, 1, (size_t)row_size, fp);
    }
    free(row);
    fclose(fp);
    return 0;
}
