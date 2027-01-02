#pragma once

#include <cstdio>

inline int failed = 0;
#define CHECK(what) ((what) ? void() : (std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #what), void(++failed)))
