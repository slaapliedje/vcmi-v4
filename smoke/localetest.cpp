#include <cstdio>
#include <locale>
#include <sstream>
#include <string>
int main(int argc, char ** argv)
{
	int tries = argc > 1 ? atoi(argv[1]) : 4;
	for (int i = 0; i < tries; i++) {
		try { std::locale l("en_US.UTF-8"); std::puts("locale ok?"); }
		catch (const std::exception & e) { std::printf("failed %d: %s\n", i, e.what()); }
	}
	std::locale c;
	for (int i = 0; i < 20; i++) { std::ostringstream s; s.imbue(c); s << i; }
	std::puts("streams ok");
	{ std::locale copy = std::locale::classic(); }
	std::puts("done");
	return 0;
}
