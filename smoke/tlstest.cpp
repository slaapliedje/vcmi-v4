#include <atomic>
#include <cstdio>
#include <sstream>
#include <thread>
static std::atomic<int> made{0}, gone{0};
struct T { T() { made++; } ~T() { gone++; } };
static void work() { static thread_local T t; static thread_local std::ostringstream s; s << 1; (void)t; }
int main()
{
	for (int i = 0; i < 20; i++) { std::thread th(work); th.join(); }
	std::printf("constructed %d destroyed %d\n", made.load(), gone.load());
	return 0;
}
