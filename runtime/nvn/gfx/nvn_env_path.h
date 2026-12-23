#pragma once
// Win32 getenv uses the ANSI code page. The NVN file helpers expect UTF-8.
// Read the original wide environment even when the path cannot fit that page.
#ifdef _WIN32
#include <windows.h>
static inline const char *nvn_env_path(const char *name, char *out, int size) {
    wchar_t key[64], value[2048];
    if (!MultiByteToWideChar(CP_UTF8, 0, name, -1, key, 64)) return NULL;
    DWORD n = GetEnvironmentVariableW(key, value, 2048);
    if (!n || n >= 2048 || !WideCharToMultiByte(CP_UTF8, 0, value, -1, out, size, NULL, NULL)) return NULL;
    return out;
}
#define NVN_ENV_PATH(var, name) char var##_path[4096]; const char *var = nvn_env_path(name, var##_path, sizeof var##_path)
#else
#define NVN_ENV_PATH(var, name) const char *var = getenv(name)
#endif
