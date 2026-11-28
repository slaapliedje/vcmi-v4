#include <condition_variable>
#include <cstdio>
#include <mutex>
#include <thread>
#include <chrono>
int main()
{
	std::mutex m; std::condition_variable cv; bool go = false;
	auto t0 = std::chrono::steady_clock::now();
	std::thread t([&]{
		std::unique_lock l(m);
		bool r = cv.wait_for(l, std::chrono::seconds(1), [&]{ return go; });
		auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - t0).count();
		std::fprintf(stderr, "worker: woken=%d after %lld ms\n", (int)r, (long long)ms);
	});
	t.join();
	std::fprintf(stderr, "joined\n");
	return 0;
}
