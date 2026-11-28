#include <cstdio>
#include <cxxabi.h>
static void nothing(void *) {}
__attribute__((constructor(101))) static void tlsOrder() { __cxxabiv1::__cxa_thread_atexit(nothing, nullptr, nullptr); }
#include <map>
#include <string>
#include <thread>
static void work()
{
	static thread_local std::string name;
	static thread_local std::map<int, std::string> cache;
	name = "a fairly long thread name that needs the heap";
	cache[1] = "a fairly long cached value that needs the heap";
}
int main()
{
	for (int i = 0; i < 3; i++) { std::thread t(work); t.join(); }
	std::puts("joined");
	return 0;
}
