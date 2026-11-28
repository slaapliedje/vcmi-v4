#include <random>
#include <cstdio>
#include <string>
int main()
{
	for(const char *t : {"default", "mt19937", "12345", "getentropy", "arc4random", "rdrand", "rand_s", "/dev/urandom", "/dev/random"})
	{
		try { std::random_device rd(t); unsigned a = rd(), b = rd(); std::printf("%-14s ok  %08x %08x entropy=%g\n", t, a, b, rd.entropy()); }
		catch(const std::exception &e) { std::printf("%-14s FAIL %s\n", t, e.what()); }
	}
}
