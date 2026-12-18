// SPDX-License-Identifier: MIT
// Windows / MSVC spellings used by the FidelityFX SDK 1.1.4 sources, for building its FSR 3.1 upscaler on Linux (Liftoff).
#pragma once
#ifdef __cplusplus
#include <cstddef>
#include <cstring>
#include <cwchar>
#include <cstdio>
#include <cstdint>
template <typename T, size_t N> constexpr size_t ffx_countof_(T (&)[N]) { return N; }
#define _countof(a) ffx_countof_(a)
static inline int wcscpy_s(wchar_t *d, size_t n, const wchar_t *s) { if (!d || !n) return 1; wcsncpy(d, s ? s : L"", n - 1); d[n - 1] = 0; return 0; }
template <size_t N> static inline int wcscpy_s(wchar_t (&d)[N], const wchar_t *s) { return wcscpy_s(d, N, s); }
static inline int strcpy_s(char *d, size_t n, const char *s) { if (!d || !n) return 1; strncpy(d, s ? s : "", n - 1); d[n - 1] = 0; return 0; }
template <size_t N> static inline int strcpy_s(char (&d)[N], const char *s) { return strcpy_s(d, N, s); }
static inline int wcsncpy_s(wchar_t *d, size_t n, const wchar_t *s, size_t c) { if (!d || !n) return 1; size_t m = c < n - 1 ? c : n - 1; wcsncpy(d, s ? s : L"", m); d[m] = 0; return 0; }
static inline int strncpy_s(char *d, size_t n, const char *s, size_t c) { if (!d || !n) return 1; size_t m = c < n - 1 ? c : n - 1; strncpy(d, s ? s : "", m); d[m] = 0; return 0; }
static inline int wcscat_s(wchar_t *d, size_t n, const wchar_t *s) { size_t l = wcslen(d); return wcscpy_s(d + l, n - l, s); }
#include <cstdarg>
#include <cstdlib>
#include <strings.h>
static inline int wcstombs_s(size_t *ret, char *d, size_t n, const wchar_t *s, size_t c) {
    size_t r = wcstombs(d, s, c < n ? c : n - 1); if (r == (size_t)-1) { if (d && n) d[0] = 0; if (ret) *ret = 0; return 1; }
    if (d && r < n) d[r] = 0; if (ret) *ret = r + 1; return 0; }
static inline int swprintf_s(wchar_t *d, size_t n, const wchar_t *f, ...) { va_list a; va_start(a, f); int r = vswprintf(d, n, f, a); va_end(a); return r; }
template <size_t N> static inline int swprintf_s(wchar_t (&d)[N], const wchar_t *f, ...) { va_list a; va_start(a, f); int r = vswprintf(d, N, f, a); va_end(a); return r; }
static inline int sprintf_s(char *d, size_t n, const char *f, ...) { va_list a; va_start(a, f); int r = vsnprintf(d, n, f, a); va_end(a); return r; }
template <size_t N> static inline int sprintf_s(char (&d)[N], const char *f, ...) { va_list a; va_start(a, f); int r = vsnprintf(d, N, f, a); va_end(a); return r; }
#define _LIBCPP_ENABLE_CXX17_REMOVED_CODECVT
#define _LIBCPP_ENABLE_CXX20_REMOVED_CODECVT
#include <locale>
#include <codecvt>
#define _wcsicmp wcscasecmp
#define _stricmp strcasecmp
#ifndef FFX_UNUSED
#define FFX_UNUSED(x) ((void)(x))
#endif
#endif
