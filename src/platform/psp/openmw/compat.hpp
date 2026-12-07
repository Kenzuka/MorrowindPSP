#ifndef MWPSP_OPENMW_COMPAT_HPP
#define MWPSP_OPENMW_COMPAT_HPP

#include <cmath>
#include <cstddef>

/* PSPSDK's libc provides this function but its headers do not declare it. */
extern "C" std::size_t strnlen(const char *text, std::size_t limit);

#endif
