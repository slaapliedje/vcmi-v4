// Does the process exit when abort()/exit()/terminate happen while another thread is blocked?
#include <condition_variable>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <exception>
#include <mutex>
#include <thread>
#include <unistd.h>
int main(int argc, char **argv)
{
	static std::mutex m; static std::condition_variable cv;
	std::thread t([] { std::unique_lock l(m); cv.wait(l); }); // blocks forever
	t.detach();
	const char *mode = argc > 1 ? argv[1] : "exit";
	std::printf("mode %s\n", mode); std::fflush(stdout);
	if(!strcmp(mode, "exit")) std::exit(3);
	if(!strcmp(mode, "_exit")) _exit(4);
	if(!strcmp(mode, "abort")) std::abort();
	if(!strcmp(mode, "terminate")) std::terminate();
	return 5;
}
