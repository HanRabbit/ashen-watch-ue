#pragma once
#include "AshCollision.h"
#include "AshLevel.h"
namespace Ashen
{
struct FDayState;
struct FDayTarget;
enum class EInteractId : uint8;
enum class EWindResult : uint8
{
    Pending,
    Rattled,
    Muffled,
    Skipped
};
struct FWindChain
{
    bool Active = false, Omen = false, Hooked = false, Hurt = false;
    std::uint32_t Seed = 0;
    double GustAt = 12;
    EWindResult Night = EWindResult::Pending;
};
inline constexpr double WindStandX = (1.82 + 2.92) / 2, WindStandZ = 27.32 - 1.37, WindSourceZ = 27.32 - .18;
ASHENSIM_API FWindChain NewWindChain(std::uint32_t Seed, bool FirstWatch);
ASHENSIM_API bool WindChainCanHear(const FDoors &, double X, double Y, double Z, EFloor Floor, double Range);
ASHENSIM_API void PickWindChainTarget(const FDayState &, double X, double Y, double Z, EFloor, double Yaw,
                                      double &BestScore, FDayTarget &Best);
ASHENSIM_API void UseWindChain(FDayState &, EInteractId);
/** Called after ghost AI. Returns true only when the patrolling grey may investigate. */
ASHENSIM_API bool TickWindChain(FDayState &, double X, double Y, double Z, EFloor, bool Hurt, bool UnderThreat);
} // namespace Ashen
