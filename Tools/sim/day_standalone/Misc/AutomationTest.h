#pragma once

#include "../CoreTypes.h"

#include <string>

enum class EAutomationTestFlags : unsigned
{
	None = 0,
	EditorContext = 1u << 0,
	ClientContext = 1u << 1,
	EngineFilter = 1u << 2,
	ProductFilter = 1u << 3,
};

inline EAutomationTestFlags operator|(const EAutomationTestFlags A, const EAutomationTestFlags B)
{
	return static_cast<EAutomationTestFlags>(static_cast<unsigned>(A) | static_cast<unsigned>(B));
}

class FAutomationTestBase
{
public:
	void AddError(const FString& Message) { Errors.push_back(Message.ToStd()); }
	bool HasAnyErrors() const { return !Errors.empty(); }

	void TestTrue(const char* Label, const bool Value)
	{
		if (!Value) AddError(FString(Label));
	}
	void TestTrue(const FString& Label, const bool Value)
	{
		if (!Value) AddError(Label);
	}
	void TestFalse(const char* Label, const bool Value)
	{
		if (Value) AddError(FString(Label));
	}
	template <typename A, typename B>
	void TestEqual(const char* Label, const A& Actual, const B& Expected)
	{
		if (!(Actual == Expected)) AddError(FString(Label));
	}

private:
	std::vector<std::string> Errors;
};

#define IMPLEMENT_SIMPLE_AUTOMATION_TEST(ClassName, PrettyName, Flags) \
	class ClassName final : public FAutomationTestBase \
	{ \
	public: \
		bool RunTest(const FString& Parameters); \
	};
