#include <boost/filesystem.hpp>
#include <boost/program_options.hpp>
#include <iconv.h>
#include <zlib.h>
#include <minizip/unzip.h>
#include <tbb/task_group.h>
#include <tbb/concurrent_hash_map.h>
#include <tbb/parallel_for.h>
#include <atomic>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <string>
namespace fs = boost::filesystem;
static int fails = 0;
static void check(const char *w, bool ok, const std::string &extra = "") { std::printf("%-30s %s %s\n", w, ok ? "ok" : "FAIL", extra.c_str()); if(!ok) ++fails; }
int main(int argc, char **argv)
{
	std::string base = argc > 1 ? argv[1] : "T:vcmitest";
	try {
		fs::path root(base);
		fs::remove_all(root);
		check("create_directories", fs::create_directories(root / "Data" / "Sub"));
		{ std::ofstream(fs::path(root / "Data" / "h3bitmap.lod").string()) << "LOD\0hello"; }
		check("exists/file_size", fs::exists(root / "Data" / "h3bitmap.lod") && fs::file_size(root / "Data" / "h3bitmap.lod") == 3, std::to_string(fs::file_size(root / "Data" / "h3bitmap.lod")));
		int n = 0; std::string names;
		for(auto &e : fs::recursive_directory_iterator(root)) { ++n; names += e.path().filename().string() + " "; }
		check("recursive_directory_iterator", n == 3, names);
		check("path ops", (root / "Data" / "x.def").extension() == ".def" && (root / "Data").filename() == "Data", (root / "Data" / "x.def").string());
		check("current_path", !fs::current_path().empty(), fs::current_path().string());
		fs::remove_all(root);
		check("remove_all", !fs::exists(root));
	} catch(const std::exception &e) { check("filesystem exception", false, e.what()); }

	namespace po = boost::program_options;
	po::options_description d; d.add_options()("testmap", po::value<std::string>());
	const char *av[] = {"x", "--testmap", "maps/foo.h3m"}; po::variables_map vm;
	po::store(po::parse_command_line(3, av, d), vm);
	check("program_options", vm["testmap"].as<std::string>() == "maps/foo.h3m");

	for(const char *enc : {"CP1252", "CP1250", "CP1251", "GBK"}) {
		iconv_t cd = iconv_open("UTF-8", enc);
		std::string r;
		if(cd != (iconv_t)-1) { char in[] = "\xC0\xE9"; char out[16] = {}; char *ip = in, *op = out; size_t il = 2, ol = sizeof(out); iconv(cd, &ip, &il, &op, &ol); r = out; iconv_close(cd); }
		check((std::string("iconv ") + enc + " -> UTF-8").c_str(), cd != (iconv_t)-1 && !r.empty(), r);
	}
	const char *src = "heroes heroes heroes heroes"; Bytef z[64]; uLongf zl = sizeof z; Bytef back[64]; uLongf bl = sizeof back;
	compress(z, &zl, (const Bytef *)src, strlen(src)); uncompress(back, &bl, z, zl);
	check("zlib round trip", bl == strlen(src) && !memcmp(back, src, bl));

	std::atomic<int> c{0}; { tbb::task_group g; for(int i = 0; i < 8; ++i) g.run([&] { c++; }); g.wait(); }
	tbb::concurrent_hash_map<std::string, int> m; { decltype(m)::accessor a; m.insert(a, "x"); a->second = 5; }
	decltype(m)::const_accessor ca; bool found = m.find(ca, "x"); int v = found ? ca->second : -1; ca.release();
	int s = 0; tbb::parallel_for(tbb::blocked_range<int>(0, 10), [&](auto &r) { for(int i = r.begin(); i < r.end(); ++i) s += i; });
	check("tbb shim", c == 8 && v == 5 && s == 45);
	std::printf("%s (%d failures)\n", fails ? "DEPTEST FAILED" : "DEPTEST PASSED", fails);
	return fails ? 20 : 0;
}
