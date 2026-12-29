// A library of the system's, opened only if it is there: the same three calls on both systems
#pragma once
#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <dlfcn.h>
#endif

namespace monitor::library {

#ifdef _WIN32
inline void *nvml() { return LoadLibraryExW(L"nvml.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32); }
inline void *symbol(void *lib, const char *name) { return reinterpret_cast<void *>(GetProcAddress(static_cast<HMODULE>(lib), name)); }
inline void close(void *lib) { FreeLibrary(static_cast<HMODULE>(lib)); }
#else
inline void *nvml() { return ::dlopen("libnvidia-ml.so.1", RTLD_NOW | RTLD_LOCAL); }
inline void *symbol(void *lib, const char *name) { return ::dlsym(lib, name); }
inline void close(void *lib) { ::dlclose(lib); }
#endif

}  // namespace monitor::library
