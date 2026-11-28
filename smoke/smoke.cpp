// Toolchain smoke test for the VCMI Vampire V4 port.
// Exercises the C++20 / libstdc++ features VCMI leans on, threads, exceptions,
// and reports byte order. Run on the V4 over rsh; every line should say "ok".
#include <algorithm>
#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <ranges>
#include <span>
#include <stdexcept>
#include <string>
#include <thread>
#include <variant>
#include <vector>

static int failures = 0;
static void check(const char *what, bool ok)
{
	std::printf("%-28s %s\n", what, ok ? "ok" : "FAIL");
	if(!ok)
		++failures;
}

struct Obj { virtual ~Obj() = default; virtual int v() const { return 1; } };
struct Der : Obj { int v() const override { return 2; } };

static thread_local int tls = 0;

int main()
{
	// byte order: VCMI must be built with VCMI_ENDIAN_BIG here
	const uint32_t probe = 0x01020304;
	uint8_t b[4];
	std::memcpy(b, &probe, 4);
	check("big endian", b[0] == 1);

	// ranges / views
	std::vector<int> v{5, 3, 9, 1, 7};
	std::ranges::sort(v);
	auto odd = v | std::views::filter([](int x) { return x % 2; }) | std::views::transform([](int x) { return x * 10; });
	int sum = 0;
	for(int x : odd)
		sum += x;
	check("ranges sort/filter", v.front() == 1 && sum == 250);

	// optional / variant / span / string ops
	std::optional<int> o = 42;
	std::variant<int, std::string> var = std::string("hero");
	std::span<const int> sp(v);
	std::string s = "castle.def";
	check("optional/variant/span", o.value() == 42 && std::get<std::string>(var) == "hero" && sp.size() == 5);
	check("starts_with/ends_with", s.starts_with("cast") && s.ends_with(".def"));

	// RTTI + exceptions (VCMI throws across library boundaries)
	std::unique_ptr<Obj> p = std::make_unique<Der>();
	check("dynamic_cast", dynamic_cast<Der *>(p.get()) && p->v() == 2);
	bool caught = false;
	try { throw std::runtime_error("lod not found"); }
	catch(const std::exception &e) { caught = std::strcmp(e.what(), "lod not found") == 0; }
	check("exceptions", caught);

	// threads, mutex, atomics, thread_local
	std::atomic<int> counter{0};
	std::mutex m;
	std::map<int, int> shared;
	std::vector<std::thread> pool;
	for(int t = 0; t < 4; ++t)
		pool.emplace_back([&, t] {
			tls = t + 100;
			for(int i = 0; i < 10000; ++i)
				counter.fetch_add(1, std::memory_order_relaxed);
			std::lock_guard lock(m);
			shared[t] = tls;
		});
	for(auto &th : pool)
		th.join();
	check("std::thread x4 + atomics", counter == 40000);
	check("mutex + thread_local", shared.size() == 4 && shared[3] == 103 && tls == 0);

	// static-local guard
	static std::string once = [] { return std::string("init"); }();
	check("static local init", once == "init");

	std::printf("%s (%d failures)\n", failures ? "SMOKE FAILED" : "SMOKE PASSED", failures);
	return failures ? 20 : 0;
}
