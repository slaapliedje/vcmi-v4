#include <pthread.h>
#include <condition_variable>
#include <cstdio>
#include <mutex>
#include <thread>
#include <unistd.h>
static std::mutex m; static std::condition_variable cv;
int main()
{
	std::thread t([] { std::unique_lock l(m); cv.wait(l); std::printf("woke?!\n"); });
	pthread_t h = t.native_handle();
	usleep(200000);
	std::printf("cancel -> %d\n", pthread_cancel(h)); std::fflush(stdout);
	int r = pthread_join(h, nullptr);
	std::printf("join -> %d\n", r);
	t.detach(); // std::thread object must not be joinable at destruction
	return 0;
}
