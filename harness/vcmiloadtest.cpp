// Headless VCMI library load test for the AmigaOS / Vampire V4 port.
// Mirrors serverapp/EntryPoint.cpp with --dummy-run: initialise the library (mounts the H3
// archives, parses every config and mod) and exit, printing timings and counts.
//   vcmiloadtest [drawer]     drawer = directory holding config/ Mods/ Data/ (default: current dir)
#include "StdInc.h"

#include "../../vcmi/lib/CConsoleHandler.h"
#include "../../vcmi/lib/GameLibrary.h"
#include "../../vcmi/lib/VCMIDirs.h"
#include "../../vcmi/lib/entities/artifact/CArtHandler.h"
#include "../../vcmi/lib/entities/faction/CTownHandler.h"
#include "../../vcmi/lib/entities/hero/CHeroHandler.h"
#include "../../vcmi/lib/CCreatureHandler.h"
#include "../../vcmi/lib/filesystem/Filesystem.h"
#include "../../vcmi/lib/logging/CBasicLogConfigurator.h"
#include "../../vcmi/lib/spells/CSpellHandler.h"

#include <chrono>
#include <cstdio>
#include <ctime>

#ifdef __amigaos__
// libnix ignores __stack; newlib honours it. VCMI's mod loading recurses deeply.
extern "C" { unsigned long __stack = 2 * 1024 * 1024; }
#endif

static void stamp(const char * what)
{
	std::time_t now = std::time(nullptr);
	char buf[32];
	std::strftime(buf, sizeof(buf), "%H:%M:%S", std::localtime(&now));
	std::printf("WALL %s %s\n", buf, what);
	std::fflush(stdout);
}

static double secondsSince(std::chrono::steady_clock::time_point t)
{
	return std::chrono::duration<double>(std::chrono::steady_clock::now() - t).count();
}

int main(int argc, const char * argv[])
{
	stamp("main entered");
	std::atexit([] { stamp("atexit handler (static destructors follow)"); });
	if(argc > 2 && std::string(argv[2]) == "quick")
		return 0;
	try { throw std::runtime_error("probe"); } catch(const std::exception & e) { std::printf("exception probe: %s\n", e.what()); }
	if(argc > 2)
	{
		try { boost::filesystem::is_directory("."); std::printf("probe2: no throw\n"); } catch(const std::exception & e) { std::printf("probe2 (boost frame): %s\n", e.what()); }
		try { CResourceHandler::initialize(); std::printf("probe3: no throw\n"); } catch(const std::exception & e) { std::printf("probe3 (vcmi frames): %s\n", e.what()); }
		return 0;
	}
	if(argc > 1)
		boost::filesystem::current_path(argv[1]);
	std::printf("cwd: %s  main=%p\n", boost::filesystem::current_path().string().c_str(), (void *)&main);

	auto t0 = std::chrono::steady_clock::now();
	CConsoleHandler console;
	CBasicLogConfigurator logConfigurator(VCMIDirs::get().userLogsPath() / "VCMI_LoadTest_log.txt", &console);
	logConfigurator.configureDefault();

	try
	{
		initializeBaseFilesystem(false);
		std::printf("[%7.2fs] base filesystem mounted\n", secondsSince(t0));

		auto library = std::make_unique<GameLibrary>();
		library->initializeFilesystem();
		logConfigurator.configure();
		std::printf("[%7.2fs] mod filesystems mounted\n", secondsSince(t0));

		library->initializeLibrary();
		std::printf("[%7.2fs] library initialised\n", secondsSince(t0));

		std::printf("creatures %zu, heroes %zu, artifacts %zu, spells %zu, factions %zu\n",
			library->creh->size(), library->heroh->size(), library->arth->size(),
			library->spellh->size(), library->townh->size());

		setGameLibrary(std::move(library));
	}
	catch(const std::exception & e)
	{
		std::printf("LOADTEST FAILED: %s\n", e.what());
		logConfigurator.deconfigure();
		return 20;
	}

	logConfigurator.deconfigure();
	setGameLibrary(nullptr);
	std::printf("[%7.2fs] LOADTEST PASSED\n", secondsSince(t0));
	stamp("returning from main");
	return 0;
}
