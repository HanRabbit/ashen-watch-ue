#pragma once

#include <algorithm>
#include <cmath>

struct FMath
{
	template <typename T>
	static T Min(const T A, const T B) { return std::min(A, B); }

	template <typename T>
	static T Max(const T A, const T B) { return std::max(A, B); }

	template <typename T>
	static T Square(const T Value) { return Value * Value; }

	template <typename T>
	static bool IsNearlyEqual(const T A, const T B, const T Tolerance = static_cast<T>(1e-8))
	{
		return std::abs(A - B) <= Tolerance;
	}
};
