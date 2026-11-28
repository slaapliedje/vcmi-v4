/* thread_local destructors on AmigaOS: emutls and libstdc++ each keep a pthread key, and
 * libpthread runs key destructors in key order at thread exit. emutls makes its key on the first
 * TLS access, before libstdc++ makes its key for the first thread_local with a destructor, so
 * emutls freed a thread's TLS storage and the destructors then ran on freed memory (and freed
 * what they owned a second time). Registering a thread-exit function first, before any TLS is
 * touched, gives libstdc++ the lower key. Linked by -u ___vcmi_tls_order (toolchain file). */
int __cxa_thread_atexit(void (*fn)(void *), void *obj, void *dso);

static void nothing(void *unused) { (void)unused; }

__attribute__((constructor(101))) void __vcmi_tls_order(void)
{
	__cxa_thread_atexit(nothing, 0, 0);
}
