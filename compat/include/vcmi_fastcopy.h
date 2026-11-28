/* vcmi_fastcopy.h: copy routines of libvcmicompat (compat/src/fastcopy.c). ASCII only. */
#pragma once
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif
/* rows of rowBytes bytes from src to dst, each pointer advancing by its pitch per row; no overlap */
void __vcmi_copy_rect(void *dst, long dstPitch, const void *src, long srcPitch, size_t rowBytes, size_t rows);
/* the same, leaving words equal to $F81F unwritten (sprites); 0 if the core cannot (then nothing done).
   With 0 rows: only tells whether the core can */
int __vcmi_copy_rect_keyed(void *dst, long dstPitch, const void *src, long srcPitch, size_t rowBytes, size_t rows);
#ifdef __cplusplus
}
#endif

#ifdef __cplusplus
extern "C" {
#endif
/* 0 MOVE16 with a move.l rest, 1 move.l only, 2 MOVE16.count rest and MOVE16.WM sprites, 3 the same
   without MOVE16.WM (2 and 3 need a core that has them); returns the mode in use */
int __vcmi_copy_mode_set(int mode);
/* VCMI_COPY=cycle: 1, rotate modes 0-2; wmcycle: 2, alternate modes 2 and 3; otherwise 0 */
int __vcmi_copy_cycle(void);
#ifdef __cplusplus
}
#endif
