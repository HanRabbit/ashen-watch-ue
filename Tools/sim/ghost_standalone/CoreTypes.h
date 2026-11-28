#pragma once

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <optional>
#include <string>
#include <type_traits>
#include <vector>

#ifndef ASHENSIM_API
#define ASHENSIM_API
#endif
#ifndef TEXT
#define TEXT(Value) Value
#endif

using int32 = std::int32_t;
using uint8 = std::uint8_t;
using uint32 = std::uint32_t;
using int64 = std::int64_t;
using uint64 = std::uint64_t;
using TCHAR = char;
using SIZE_T = std::size_t;

inline constexpr int32 INDEX_NONE = -1;

template <typename T>
T&& MoveTemp(T&& Value) { return static_cast<T&&>(Value); }

class FString
{
public:
	FString() = default;
	FString(const char* Value) : Data(Value ? Value : "") {}
	FString(const std::string& Value) : Data(Value) {}

	const char* operator*() const { return Data.c_str(); }
	const std::string& ToStd() const { return Data; }
	bool IsEmpty() const { return Data.empty(); }
	int32 Len() const { return static_cast<int32>(Data.size()); }
	bool Contains(const FString& Other) const { return Data.find(Other.Data) != std::string::npos; }

	FString& operator+=(const char* Value)
	{
		if (Value)
		{
			Data += Value;
		}
		return *this;
	}

	FString& operator+=(const FString& Value)
	{
		Data += Value.Data;
		return *this;
	}

	friend FString operator+(const FString& A, const FString& B)
	{
		return FString(A.Data + B.Data);
	}

	bool operator==(const FString& Other) const { return Data == Other.Data; }
	bool operator==(const char* Other) const { return Data == (Other ? Other : ""); }
	bool operator!=(const FString& Other) const { return !(*this == Other); }

	template <typename... TArgs>
	static FString Printf(const char* Format, TArgs... Args)
	{
		const int Needed = std::snprintf(nullptr, 0, Format, Args...);
		if (Needed <= 0)
		{
			return FString();
		}
		std::vector<char> Buffer(static_cast<std::size_t>(Needed) + 1, '\0');
		std::snprintf(Buffer.data(), Buffer.size(), Format, Args...);
		return FString(std::string(Buffer.data(), static_cast<std::size_t>(Needed)));
	}

private:
	std::string Data;
};

template <typename T>
class TArray
{
public:
	TArray() = default;
	TArray(std::initializer_list<T> Values) : Values(Values) {}

	void Add(const T& Value) { Values.push_back(Value); }
	void Append(const TArray& Other) { Values.insert(Values.end(), Other.Values.begin(), Other.Values.end()); }
	void Reset() { Values.clear(); }
	void Reserve(const std::size_t Count) { Values.reserve(Count); }
	void Init(const T& Value, const int32 Count)
	{
		Values.assign(static_cast<std::size_t>(Count < 0 ? 0 : Count), Value);
	}
	void RemoveAt(const int32 Index)
	{
		if (Index >= 0 && Index < Num())
		{
			Values.erase(Values.begin() + Index);
		}
	}
	int32 Num() const { return static_cast<int32>(Values.size()); }
	bool IsEmpty() const { return Values.empty(); }
	bool Contains(const T& Value) const
	{
		for (const T& Item : Values)
		{
			if (Item == Value)
			{
				return true;
			}
		}
		return false;
	}

	T& operator[](const int32 Index) { return Values[static_cast<std::size_t>(Index)]; }
	const T& operator[](const int32 Index) const { return Values[static_cast<std::size_t>(Index)]; }
	auto begin() { return Values.begin(); }
	auto end() { return Values.end(); }
	auto begin() const { return Values.begin(); }
	auto end() const { return Values.end(); }

private:
	std::vector<T> Values;
};

template <typename T>
class TOptional
{
public:
	TOptional() = default;
	TOptional(const T& Value) : Value(Value) {}
	TOptional& operator=(const T& NewValue) { Value = NewValue; return *this; }

	bool IsSet() const { return Value.has_value(); }
	const T& GetValue() const { return *Value; }
	T& GetValue() { return *Value; }

private:
	std::optional<T> Value;
};
