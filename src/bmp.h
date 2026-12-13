/* bmp.h — 그림 파일 읽기/쓰기   담당: 김민재 */
#ifndef BMP_H
#define BMP_H

#include "cuerater.h"

int  image_create(Image *img, int width, int height);  /* 0 = 성공 */
void image_free(Image *img);
unsigned char *image_at(const Image *img, int x, int y); /* (x,y) 픽셀의 R 주소 */

/* 24/32비트 BMP 읽기. 0 = 성공, -1 파일 없음, -2 BMP 아님, -3 지원 안 하는 형식 */
int bmp_load(const char *path, Image *img);
/* 사진 읽기: BMP, 윈도우에서는 JPG·PNG 도 (휴대폰 사진 방향도 바로 세움). 돌려주는 값은 bmp_load 와 같다 */
int image_load(const char *path, Image *img);
/* 24비트 BMP 저장. 0 = 성공 */
int bmp_save(const char *path, const Image *img);

#endif
