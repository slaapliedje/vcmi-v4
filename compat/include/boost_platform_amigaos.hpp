// Boost platform config for AmigaOS 3 with newlib + libpthread (GCC 16.2), VCMI port.
// Replaces boost/config/platform/amigaos.hpp, which predates both and disables threads,
// <cwchar> and std::wstring. Selected with -DBOOST_PLATFORM_CONFIG="<boost_platform_amigaos.hpp>".
#define BOOST_PLATFORM "AmigaOS (newlib, pthreads)"
#define BOOST_HAS_UNISTD_H
#include <boost/config/detail/posix_features.hpp>
#ifndef BOOST_HAS_PTHREADS
#define BOOST_HAS_PTHREADS
#endif
#define BOOST_HAS_GETTIMEOFDAY
#define BOOST_HAS_SCHED_YIELD
