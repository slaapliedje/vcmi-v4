/* Force-included (-include) in every C/C++ file of the VCMI AmigaOS port, dependencies too.
 *
 * m68k-amigaos GCC makes int32_t/uint32_t `long`, but VCMI (like most code that builds on
 * 32-bit Linux/Android) assumes int32_t is `int`: identifier enums static_assert it, and
 * std::max(int, int32_t) etc. fail to deduce. Same size and alignment either way, so C ABIs
 * are unaffected; C++ code must all be built with this header so symbol names agree.
 * After this, the type picture matches ILP32 Linux, with size_t still `unsigned long`. */
#ifndef AMIGA_ILP32_TYPES_H
#define AMIGA_ILP32_TYPES_H
#undef __INT32_TYPE__
#undef __UINT32_TYPE__
#undef __INT_LEAST32_TYPE__
#undef __UINT_LEAST32_TYPE__
#undef __INT32_MAX__
#undef __UINT32_MAX__
#undef __INT_LEAST32_MAX__
#undef __UINT_LEAST32_MAX__
#undef __INT32_C
#undef __UINT32_C
#define __INT32_TYPE__ int
#define __UINT32_TYPE__ unsigned int
#define __INT_LEAST32_TYPE__ int
#define __UINT_LEAST32_TYPE__ unsigned int
#define __INT32_MAX__ 0x7fffffff
#define __UINT32_MAX__ 0xffffffffU
#define __INT_LEAST32_MAX__ 0x7fffffff
#define __UINT_LEAST32_MAX__ 0xffffffffU
#define __INT32_C(c) c
#define __UINT32_C(c) c##U
#endif
