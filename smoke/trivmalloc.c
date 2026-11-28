#include <exec/memory.h>
#include <proto/exec.h>
#include <reent.h>
#include <string.h>
void *malloc(size_t n) { ULONG *p = AllocVec(n + 8, MEMF_ANY); if (!p) return 0; p[0] = n; return p + 2; }
void free(void *m) { if (m) FreeVec((ULONG *)m - 2); }
void *realloc(void *m, size_t n) { void *q = malloc(n); if (m && q) { size_t o = ((ULONG *)m)[-2]; memcpy(q, m, o < n ? o : n); free(m); } return q; }
void *calloc(size_t a, size_t b) { void *q = malloc(a * b); if (q) memset(q, 0, a * b); return q; }
void *_malloc_r(struct _reent *r, size_t n) { return malloc(n); }
void _free_r(struct _reent *r, void *p) { free(p); }
void *_realloc_r(struct _reent *r, void *p, size_t n) { return realloc(p, n); }
void *_calloc_r(struct _reent *r, size_t a, size_t b) { return calloc(a, b); }
void *memalign(size_t a, size_t n) { (void)a; return malloc(n); }
void *aligned_alloc(size_t a, size_t n) { (void)a; return malloc(n); }
int posix_memalign(void **p, size_t a, size_t n) { (void)a; *p = malloc(n); return *p ? 0 : 12; }
size_t malloc_usable_size(void *m) { return m ? ((ULONG *)m)[-2] : 0; }
void *_memalign_r(struct _reent *r, size_t a, size_t n) { return malloc(n); }
size_t _malloc_usable_size_r(struct _reent *r, void *m) { return malloc_usable_size(m); }
