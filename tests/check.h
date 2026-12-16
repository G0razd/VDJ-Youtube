#pragma once

#include <iostream>

inline int failedChecks = 0;

template <typename Actual, typename Expected>
void CheckEqual(const char *name, const Actual &actual, const Expected &expected)
{
	if (actual == expected)
		return;
	++failedChecks;
	std::cerr << "FAILED " << name << "\n  expected: " << expected << "\n  actual:   " << actual << "\n";
}
