/* vcmi_fastcopy.h: copy routines of libvcmicompat (compat/src/fastcopy.c). ASCII only. */
#pragma once
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif
/* rows of rowBytes bytes from src to dst, each pointer advancing by its pitch per row; no overlap */
void __vcmi_copy_rect(void *dst, long dstPitch, const void *src, long srcPitch, size_t rowBytes, size_t rows);
#ifdef __cplusplus
}
#endif

#ifdef __cplusplus
extern "C" {
#endif
/* 0 MOVE16 when aligned alike, 1 move.l only, 2 new MOVE16 (needs VCMI_COPY=new or cycle and a core
   that has it); returns the mode in use */
int __vcmi_copy_mode_set(int mode);
/* 1 if VCMI_COPY=cycle: the program should rotate the modes */
int __vcmi_copy_cycle(void);
#ifdef __cplusplus
}
#endif
