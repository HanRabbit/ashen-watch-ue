#include "AshGhost.h"

#include "AshWindChain.h"

#include <algorithm>
#include <cmath>

namespace Ashen
{
namespace GhostData
{
#include "AshGhostData.inl"
}

namespace
{
constexpr double DoorFrontX = 0.0;
constexpr double DoorFrontZ = 1.25;
constexpr double EyeHeight = 1.5;
constexpr double Pi = 3.14159265358979323846;

struct FGhostPatrolDef
{
	const int32* Nodes;
	int32 Count;
};

FGhostPatrolDef PatrolFor(const EGhostKind Kind)
{
	if (Kind == EGhostKind::Grey)
	{
		return {GhostData::PatrolGrey, static_cast<int32>(sizeof(GhostData::PatrolGrey) / sizeof(GhostData::PatrolGrey[0]))};
	}
	return {GhostData::PatrolWraith, static_cast<int32>(sizeof(GhostData::PatrolWraith) / sizeof(GhostData::PatrolWraith[0]))};
}

const FGhostKindConfig& ConfigFor(const EGhostKind Kind)
{
	return Kind == EGhostKind::Grey ? GhostData::GhostConfigData.Grey : GhostData::GhostConfigData.Wraith;
}

const TCHAR* GhostName(const EGhostKind Kind)
{
	return Kind == EGhostKind::Grey ? TEXT("灰影") : TEXT("黑影");
}

FGhostEvent MakeSfx(const TCHAR* Id, const double X, const double Y, const double Z)
{
	FGhostEvent Event;
	Event.Kind = EGhostEventKind::Sfx;
	Event.Id = Id;
	Event.X = X;
	Event.Y = Y;
	Event.Z = Z;
	return Event;
}

FGhostEvent MakeSubtitle(const TCHAR* Text, const double X, const double Y, const double Z)
{
	FGhostEvent Event;
	Event.Kind = EGhostEventKind::Subtitle;
	Event.Text = Text;
	Event.X = X;
	Event.Y = Y;
	Event.Z = Z;
	return Event;
}

FGhostEvent MakeToast(const TCHAR* Text)
{
	FGhostEvent Event;
	Event.Kind = EGhostEventKind::Toast;
	Event.Text = Text;
	return Event;
}

void EmitSfx(FGhostWorld& World, const TCHAR* Id, const FGhostState& Ghost)
{
	World.Events.Add(MakeSfx(Id, Ghost.X, Ghost.Y, Ghost.Z));
}

void EmitSubtitle(FGhostWorld& World, const TCHAR* Text, const FGhostState& Ghost)
{
	World.Events.Add(MakeSubtitle(Text, Ghost.X, Ghost.Y, Ghost.Z));
}

void SetMode(FGhostState& Ghost, const EGhostMode Mode)
{
	if (Mode == EGhostMode::Patrol)
	{
		Ghost.LightT = 0.0;
	}
	Ghost.Mode = Mode;
	Ghost.T = 0.0;
	Ghost.bWaiting = false;
}

void ReleasePermit(FGhostWorld& World, const FGhostState& Ghost, const FDayState& Day)
{
	if (World.Attack.bHasHolder && World.Attack.Holder == Ghost.Kind)
	{
		World.Attack.bHasHolder = false;
		World.Attack.LastRelease = Day.NightT;
	}
}

void FaceTo(FGhostState& Ghost, const double X, const double Z, const double Dt, const double Rate = 6.0)
{
	const double Want = std::atan2(X - Ghost.X, Z - Ghost.Z);
	double Delta = Want - Ghost.Yaw;
	while (Delta > Pi)
	{
		Delta -= Pi * 2.0;
	}
	while (Delta < -Pi)
	{
		Delta += Pi * 2.0;
	}
	const double MaxTurn = Rate * Dt;
	Ghost.Yaw += std::max(-MaxTurn, std::min(MaxTurn, Delta));
}

double Dist3(const FGhostState& Ghost, const FWalker& Player)
{
	return std::hypot(Player.X - Ghost.X, Player.Z - Ghost.Z, Player.Y - Ghost.Y);
}

bool HasLineOfSightToPlayer(const FDayState& Day, const FGhostState& Ghost, const FWalker& Player, const FCollisionBoxes* Dressing)
{
    if (Dressing) for (const auto& B:*Dressing)
        if (B.bBlocksSight && std::isfinite(SegBox3T(Ghost.X,Ghost.Y+EyeHeight,Ghost.Z,Player.X,Player.Y+EyeHeight,Player.Z,B))) return false;
	return HasLineOfSight(
		Ghost.X, Ghost.Y + EyeHeight, Ghost.Z,
		Player.X, Player.Y + EyeHeight, Player.Z,
		Day.Doors);
}

// Same mounted obstacles as the player's walker and shoulder camera. Never borrow a box
// from a room directly above/below this ghost, or retain a world pointer across a step.
FCollisionBoxes GhostSolids(const FDoors& Doors,double Y,const FCollisionBoxes* Dressing)
{
    auto Boxes=SolidBoxes(Doors,Y);
    if (Dressing) for (const auto& B:*Dressing)
        if (B.Y0 < Y+1.7 && B.H > Y+.1) Boxes.push_back(B);
    return Boxes;
}

// Recovery is a lock on the next attack, not a lock on awareness or locomotion.
// A miss can flow into one guarded pursuit step. Never close into striking distance,
// push the player, cut a corner through a wall, step off a ledge or enter a safe light.
void RecoverFooting(FGhostState& G, const FWalker& Player, const FDayState& Day,
                    const TArray<FGhostLightZone>& Lit, const FGhostKindConfig& Config, double Dt, const FCollisionBoxes* Dressing)
{
    if (!G.bCanSee || G.Floor!=Player.Floor || !HasLineOfSightToPlayer(Day,G,Player,Dressing)) return;
    const double DX=Player.X-G.X, DZ=Player.Z-G.Z, Distance=std::hypot(DX,DZ);
    if (Distance<1.e-4) return;
    const double T=G.T/Config.Recover;
    // Commit the initial sweep to the old heading; pick the opponent back up with the exit.
    const double Gather=FMath::SmoothStep(.12,.42,T);
    FaceTo(G,Player.X,Player.Z,Dt,.45+3.25*Gather);
    const double Gap=Distance-(Config.AttackRange+.40);
    if (Gap<=0. || Gather<=0.) return;
    const double Step=std::min(Gap,Config.PatrolSpeed*.67*Gather*Dt);
    double X=G.X,Z=G.Z;
    MoveCircle(X,Z,DX*Step/Distance,DZ*Step/Distance,GhostData::GhostConfigData.Radius,
               GhostSolids(Day.Doors,G.Y,Dressing),CylindersAt(G.Y));
    const auto Support=SupportY(X,Z,G.Y);
    if (!Support.IsSet() || Support->Floor!=G.Floor || std::abs(Support->Y-G.Y)>.22 ||
        GhostInAnyLightZone(Lit,X,Z,0.,true,G.Floor)) return;
    G.X=X; G.Z=Z; G.Y=Support->Y;
}

bool PlayerIsLit(
	const FDayState& Day,
	const FWalker& Player,
	const TArray<FGhostLightZone>& Lit)
{
	if (Day.LanternOn && Day.LanternOil > 0.0)
	{
		return true;
	}
	if (GhostInAnyLightZone(Lit, Player.X, Player.Z, 0.0, true, Player.Floor))
	{
		return true;
	}
	return Day.Hearth.Lit && Player.Floor == EFloor::F1 && RegionAt(Player.X, Player.Z) == ERegion::Gatehouse;
}

bool SeesPlayer(
	const FDayState& Day,
	const FWalker& Player,
	const FGhostState& Ghost,
	const TArray<FGhostLightZone>& Lit, const FCollisionBoxes* Dressing=nullptr)
{
	const FGhostKindConfig& Config = ConfigFor(Ghost.Kind);
	const double DX = Player.X - Ghost.X;
	const double DZ = Player.Z - Ghost.Z;
	const double D2 = DX * DX + DZ * DZ + (Player.Y - Ghost.Y) * (Player.Y - Ghost.Y);
	const double Range = PlayerIsLit(Day, Player, Lit) ? Config.SightLit : Config.SightDark;
	bool bSee = Ghost.Cowed <= 0.0 && D2 < Range * Range;
	if (bSee)
	{
		const bool bEngaged = Ghost.Mode == EGhostMode::Chase
			|| Ghost.Mode == EGhostMode::Windup
			|| Ghost.Mode == EGhostMode::Alert
			|| Ghost.Mode == EGhostMode::Recover;
		if (!bEngaged && D2 > 2.2 * 2.2)
		{
			const double D = std::sqrt(D2);
			const double Dot = (std::sin(Ghost.Yaw) * DX + std::cos(Ghost.Yaw) * DZ) / D;
			if (Dot < std::cos(Config.FovHalf))
			{
				bSee = false;
			}
		}
	}
	return bSee && HasLineOfSightToPlayer(Day, Ghost, Player, Dressing);
}

void Sense(
	FGhostState& Ghost,
	const FDayState& Day,
	const FWalker& Player,
	const TArray<FGhostLightZone>& Lit,
	const bool bPlayerSprinting, const FCollisionBoxes* Dressing)
{
	Ghost.bCanSee = SeesPlayer(Day, Player, Ghost, Lit, Dressing);
	if (Ghost.bCanSee)
	{
		Ghost.bHasLastKnown = true;
		Ghost.LastKnownX = Player.X;
		Ghost.LastKnownZ = Player.Z;
		Ghost.LoseT = 0.0;
		if (bPlayerSprinting)
		{
			Ghost.bSawSprint = true;
		}
	}
}

void BuildContext(const FDayState& Day, FGhostNavContext& OutContext)
{
	OutContext.Doors = Day.Doors;
	BuildGhostLightZones(Day.LampBurn, Day.Braziers.Chapel, Day.Braziers.Side, OutContext.Lit);
}

bool SetGoal(
	FGhostState& Ghost,
	const FGhostNavContext& Context,
	const FGhostNavPoint& Goal,
	const bool bExact = true)
{
	const FGhostNavPoint From = FGhostNavPoint::At(Ghost.X, Ghost.Y, Ghost.Z, Ghost.Floor);
	TArray<FGhostNavPoint> Path;
	const bool bFound = FindGhostPath(From, Goal, Context, bExact, Path);
	Ghost.bHasGoal = true;
	Ghost.GoalX = Goal.X;
	Ghost.GoalZ = Goal.Z;
	Ghost.Path = Path;
	Ghost.RepathT = 0.4;
	return bFound;
}

bool StepAlong(
	FGhostState& Ghost,
	const FDayState& Day,
	const double Speed,
	const double Dt, const FCollisionBoxes* Dressing)
{
	const double Reach = std::max(0.3, Speed * Dt);
	while (Ghost.Path.Num() > 0
		&& std::hypot(Ghost.Path[0].X - Ghost.X, Ghost.Path[0].Z - Ghost.Z) < Reach)
	{
		Ghost.Path.RemoveAt(0);
	}
	if (Ghost.Path.Num() == 0)
	{
		return true;
	}

	const FGhostNavPoint Target = Ghost.Path[0];
	const double D = std::hypot(Target.X - Ghost.X, Target.Z - Ghost.Z) > 0.0
		? std::hypot(Target.X - Ghost.X, Target.Z - Ghost.Z)
		: 1e-4;
	const double BeforeX = Ghost.X;
	const double BeforeZ = Ghost.Z;
	const FCollisionBoxes Boxes = GhostSolids(Day.Doors,Ghost.Y,Dressing);
	MoveCircle(
		Ghost.X,
		Ghost.Z,
		((Target.X - Ghost.X) / D) * Speed * Dt,
		((Target.Z - Ghost.Z) / D) * Speed * Dt,
		GhostData::GhostConfigData.Radius,
		Boxes,
		CylindersAt(Ghost.Y));

	const TOptional<FSupport> Support = SupportY(Ghost.X, Ghost.Z, Ghost.Y);
	if (Support.IsSet())
	{
		Ghost.Y = Support.GetValue().Y;
		Ghost.Floor = Support.GetValue().Floor;
	}
	FaceTo(Ghost, Target.X, Target.Z, Dt);
	const double Moved = std::hypot(Ghost.X - BeforeX, Ghost.Z - BeforeZ);
	Ghost.StuckT = Moved < Speed * Dt * 0.25 ? Ghost.StuckT + Dt : 0.0;
	if (Ghost.StuckT > 2.0)
	{
		Ghost.StuckT = 0.0;
		Ghost.Path.Reset();
		Ghost.RepathT = 0.0;
	}
	return false;
}

void KeepOutOfLight(
	FGhostState& Ghost,
	const TArray<FGhostLightZone>& Lit,
	const FDayState& Day, const FCollisionBoxes* Dressing)
{
	if (Ghost.Mode == EGhostMode::Flee)
	{
		return;
	}
	for (const FGhostLightZone& Zone : Lit)
	{
		if (!GhostInLightZone(Zone, Ghost.X, Ghost.Z, 0.0, true, Ghost.Floor))
		{
			continue;
		}
		const double DX = Ghost.X - Zone.X;
		const double DZ = Ghost.Z - Zone.Z;
		const double D = std::hypot(DX, DZ);
		if (D < 1e-3)
		{
			continue;
		}
		const double NX = Zone.X + (DX / D) * Zone.Radius;
		const double NZ = Zone.Z + (DZ / D) * Zone.Radius;
		if (NX < Zone.X0 + GhostData::GhostConfigData.Radius || NX > Zone.X1 - GhostData::GhostConfigData.Radius
			|| NZ < Zone.Z0 + GhostData::GhostConfigData.Radius || NZ > Zone.Z1 - GhostData::GhostConfigData.Radius)
		{
			continue;
		}
		Ghost.X = NX;
		Ghost.Z = NZ;
		const FCollisionBoxes Boxes = GhostSolids(Day.Doors,Ghost.Y,Dressing);
		MoveCircle(Ghost.X, Ghost.Z, 0.0, 0.0, GhostData::GhostConfigData.Radius, Boxes, CylindersAt(Ghost.Y));
	}
}

void Spot(FGhostWorld& World, FDayState& Day, FGhostState& Ghost, const TCHAR* Text)
{
	SetMode(Ghost, EGhostMode::Alert);
	EmitSfx(World, Ghost.Kind == EGhostKind::Grey ? TEXT("greyAlert") : TEXT("wraithAlert"), Ghost);
	EmitSubtitle(World, Text, Ghost);
	if (!Day.RaiseHint)
	{
		Day.RaiseHint = true;
		World.Events.Add(MakeToast(*FString::Printf(
			TEXT("它们怕光：按住右键举灯，照它约 %.0f 秒它就会退走（举灯耗油更快）"),
			GhostData::GhostConfigData.GiveUpAfter)));
	}
}

bool NextPatrol(FGhostState& Ghost, const FGhostNavContext& Context)
{
	const FGhostPatrolDef Patrol = PatrolFor(Ghost.Kind);
	if (Patrol.Count <= 0)
	{
		Ghost.Path.Reset();
		return false;
	}
	for (int32 Attempt = 0; Attempt < Patrol.Count; ++Attempt)
	{
		const int32 NodeIndex = Patrol.Nodes[Ghost.PatrolIdx % Patrol.Count];
		const FGhostNavNode& Node = GetGhostNavNodes()[NodeIndex];
		if (SetGoal(Ghost, Context, FGhostNavPoint::At(Node.X, Node.Y, Node.Z, Node.Floor)) && Ghost.Path.Num() > 0)
		{
			return true;
		}
		Ghost.PatrolIdx = (Ghost.PatrolIdx + 1) % Patrol.Count;
	}
	Ghost.Path.Reset();
	return false;
}

bool NoiseReach(
	const FGhostState& Ghost,
	const FGhostNoise& Noise,
	const double Radius,
	const FGhostNavContext& Context)
{
	if (Noise.Floor == Ghost.Floor)
	{
		return (Noise.X - Ghost.X) * (Noise.X - Ghost.X) + (Noise.Z - Ghost.Z) * (Noise.Z - Ghost.Z) <= Radius * Radius;
	}
	const FGhostNavPoint From = FGhostNavPoint::At(Noise.X, Noise.Y, Noise.Z, Noise.Floor);
	const FGhostNavPoint To = FGhostNavPoint::At(Ghost.X, Ghost.Y, Ghost.Z, Ghost.Floor);
	TArray<FGhostNavPoint> Path;
	if (!FindGhostPath(From, To, Context, false, Path))
	{
		return false;
	}
	return GhostPathLength(Path, From) <= Radius;
}

void Hear(
	FGhostWorld& World,
	FGhostState& Ghost,
	const TArray<FGhostNoise>& Noises,
	const FGhostNavContext& Context)
{
	if (Ghost.Mode != EGhostMode::Patrol && Ghost.Mode != EGhostMode::Investigate)
	{
		return;
	}
	for (const FGhostNoise& Noise : Noises)
	{
		const double Radius = Ghost.Kind == EGhostKind::Wraith && Noise.Kind != EGhostNoiseKind::Chest
			? Noise.Radius * 0.5
			: Noise.Radius;
		if (!NoiseReach(Ghost, Noise, Radius, Context))
		{
			continue;
		}
		const FGhostNavPoint Goal = FGhostNavPoint::At(Noise.X, Noise.Y, Noise.Z, Noise.Floor);
		if (!SetGoal(Ghost, Context, Goal) && Ghost.Path.Num() == 0)
		{
			continue;
		}
		if (Ghost.Mode != EGhostMode::Investigate)
		{
			EmitSubtitle(World, *FString::Printf(TEXT("【%s】被响动引了过去"), GhostName(Ghost.Kind)), Ghost);
		}
		SetMode(Ghost, EGhostMode::Investigate);
		return;
	}
}

bool TryAttack(FGhostWorld& World, FDayState& Day, FGhostState& Ghost)
{
	if (World.Attack.bHasHolder)
	{
		return false;
	}
	if (Day.NightT - World.Attack.LastRelease < GhostData::GhostConfigData.SharedAttackGap)
	{
		return false;
	}
	if (World.Attack.bHasLast && World.Attack.Last == Ghost.Kind)
	{
		for (const FGhostState& Other : World.Ghosts)
		{
			if (&Other != &Ghost && Other.Mode == EGhostMode::Chase && Other.bWaiting)
			{
				return false;
			}
		}
	}
	World.Attack.bHasHolder = true;
	World.Attack.Holder = Ghost.Kind;
	World.Attack.bHasLast = true;
	World.Attack.Last = Ghost.Kind;
	SetMode(Ghost, EGhostMode::Windup);
	EmitSfx(World, Ghost.Kind == EGhostKind::Grey ? TEXT("greyWindup") : TEXT("wraithWindup"), Ghost);
	EmitSubtitle(World,
		Ghost.Kind == EGhostKind::Grey
			? TEXT("【灰影】扬臂前扑——快退开或举灯！")
			: TEXT("【黑影】扬起披布，一声干涩的拖擦——要扑了！"),
		Ghost);
	return true;
}

void UpdateGhost(
	FGhostWorld& World,
	FDayState& Day,
	const FWalker& Player,
	FGhostState& Ghost,
	const double Dt,
	const TArray<FGhostNoise>& Noises,
	const TArray<FGhostLightZone>& Lit,
	const FGhostNavContext& Context,
	const bool bPlayerSprinting, const FCollisionBoxes* Dressing)
{
	if (Ghost.Mode == EGhostMode::Gone)
	{
		return;
	}

	Ghost.T += Dt;
	if (Ghost.Mode == EGhostMode::Dissolve)
	{
		if (Ghost.T >= GhostData::GhostConfigData.DissolveSecs)
		{
			SetMode(Ghost, EGhostMode::Gone);
		}
		return;
	}

	const FGhostKindConfig& Config = ConfigFor(Ghost.Kind);
	Ghost.RepelCd = std::max(0.0, Ghost.RepelCd - Dt);
	Ghost.Cowed = std::max(0.0, Ghost.Cowed - Dt);
	Ghost.RepathT -= Dt;
	Ghost.SenseT -= Dt;
	if (Ghost.SenseT <= 0.0)
	{
		Ghost.SenseT = 1.0 / GhostData::GhostConfigData.PerceiveHz;
		Sense(Ghost, Day, Player, Lit, bPlayerSprinting, Dressing);
	}
	if (!Ghost.bCanSee)
	{
		Ghost.LoseT += Dt;
	}
	const double Dist = Dist3(Ghost, Player);

	if (Ghost.Mode != EGhostMode::Flee
		&& GhostInAnyLightZone(Lit, Ghost.X, Ghost.Z, -0.05, true, Ghost.Floor))
	{
		ReleasePermit(World, Ghost, Day);
		int32 Dark = NearestGhostNavNode(Ghost.X, Ghost.Z, Ghost.Floor, Ghost.Y, Context, true);
		if (Dark == INDEX_NONE)
		{
			Dark = NearestGhostNavNode(Ghost.X, Ghost.Z, Ghost.Floor, Ghost.Y, Context, false);
		}
		Ghost.Path.Reset();
		if (Dark != INDEX_NONE)
		{
			const FGhostNavNode& Node = GetGhostNavNodes()[Dark];
			Ghost.Path.Add(FGhostNavPoint::At(Node.X, Node.Y, Node.Z, Node.Floor));
		}
		SetMode(Ghost, EGhostMode::Flee);
		EmitSubtitle(World, *FString::Printf(TEXT("【%s】被灯光逼出了亮处"), GhostName(Ghost.Kind)), Ghost);
	}

	const bool bRaised = Day.LanternRaised && Day.LanternOn && Day.LanternOil > 0.0;
	const bool bRepelled = bRaised && Dist < Config.RepelRange && HasLineOfSightToPlayer(Day, Ghost, Player, Dressing);
	const bool bRepellable = Ghost.Mode == EGhostMode::Chase
		|| Ghost.Mode == EGhostMode::Windup
		|| Ghost.Mode == EGhostMode::Alert
		|| Ghost.Mode == EGhostMode::Investigate
		|| Ghost.Mode == EGhostMode::Recover;
	if (bRepelled && bRepellable)
	{
		ReleasePermit(World, Ghost, Day);
		SetMode(Ghost, EGhostMode::Recoil);
		if (Ghost.RepelCd <= 0.0)
		{
			Ghost.RepelCd = GhostData::GhostConfigData.RepelCueGap;
			EmitSfx(World, TEXT("recoil"), Ghost);
			EmitSubtitle(World,
				Ghost.Kind == EGhostKind::Grey ? TEXT("【灰影】被灯光逼退") : TEXT("【黑影】畏光，退向墙边"),
				Ghost);
		}
	}

	switch (Ghost.Mode)
	{
	case EGhostMode::Patrol:
	{
		if (Ghost.bCanSee)
		{
			Spot(World, Day, Ghost,
				Ghost.Kind == EGhostKind::Grey
					? TEXT("【灰影】短促的吸气声——它察觉到你了")
					: TEXT("【黑影】布料拖擦，它抬起了身子"));
			break;
		}
		Hear(World, Ghost, Noises, Context);
		if (Ghost.Mode != EGhostMode::Patrol)
		{
			break;
		}
		if (Ghost.RepathT <= 0.0 || Ghost.Path.Num() == 0)
		{
			if (!NextPatrol(Ghost, Context))
			{
				break;
			}
			Ghost.RepathT = 1.0;
		}
		if (StepAlong(Ghost, Day, Config.PatrolSpeed, Dt, Dressing))
		{
			const FGhostPatrolDef Patrol = PatrolFor(Ghost.Kind);
			Ghost.PatrolIdx = (Ghost.PatrolIdx + 1) % Patrol.Count;
			Ghost.Path.Reset();
		}
		break;
	}
	case EGhostMode::Investigate:
	{
		if (Ghost.bCanSee)
		{
			Spot(World, Day, Ghost, *FString::Printf(TEXT("【%s】发现了你"), GhostName(Ghost.Kind)));
			break;
		}
		Hear(World, Ghost, Noises, Context);
		if (Ghost.RepathT <= 0.0 && Ghost.bHasGoal)
		{
			const FGhostNavPoint Goal = FGhostNavPoint::XZ(Ghost.GoalX, Ghost.GoalZ);
			SetGoal(Ghost, Context, Goal);
			Ghost.RepathT = 1.0;
		}
		const bool bArrived = StepAlong(Ghost, Day, Config.PatrolSpeed * 1.35, Dt, Dressing);
		if (!bArrived)
		{
			Ghost.T = 0.0;
		}
		else if (Ghost.T > 2.5)
		{
			SetMode(Ghost, EGhostMode::Patrol);
		}
		break;
	}
	case EGhostMode::Alert:
		FaceTo(Ghost, Player.X, Player.Z, Dt, 5.0);
		if (Ghost.T >= GhostData::GhostConfigData.AlertPause)
		{
			SetMode(Ghost, (Ghost.bCanSee || Ghost.bHasLastKnown) ? EGhostMode::Chase : EGhostMode::Patrol);
		}
		break;
	case EGhostMode::Chase:
	{
		const bool bInGatehouse = Player.Floor == EFloor::F1 && RegionAt(Player.X, Player.Z) == ERegion::Gatehouse;
		const bool bLastKnownInGatehouse = Ghost.bHasLastKnown
			&& Ghost.LastKnownZ < 0.6 && std::abs(Ghost.LastKnownX) < 3.5;
		const bool bLastKnownNearDoor = Ghost.bHasLastKnown
			&& std::hypot(Ghost.LastKnownX - DoorFrontX, Ghost.LastKnownZ - DoorFrontZ) < 6.0;
		if (Ghost.Kind == EGhostKind::Grey && Ghost.Floor == EFloor::F1 && !Day.Doors.Gatehouse
			&& (bLastKnownInGatehouse || (bInGatehouse && bLastKnownNearDoor)) && Ghost.Z > 0.5)
		{
			Ghost.LoseT = 0.0;
			if (std::hypot(Ghost.X - DoorFrontX, Ghost.Z - DoorFrontZ) < 0.7)
			{
				Ghost.bBangOpens = !Day.Bolted;
				SetMode(Ghost, EGhostMode::Bang);
				EmitSfx(World, TEXT("bang"), Ghost);
				EmitSubtitle(World, TEXT("【灰影】开始拍门——加闩，或者准备举灯"), Ghost);
				break;
			}
			if (Ghost.RepathT <= 0.0 || Ghost.Path.Num() == 0)
			{
				SetGoal(Ghost, Context, FGhostNavPoint::XZ(DoorFrontX, DoorFrontZ));
			}
			StepAlong(Ghost, Day, Config.ChaseSpeed, Dt, Dressing);
			break;
		}

		if (Ghost.LoseT > GhostData::GhostConfigData.LoseSightAfter)
		{
			Ghost.bSawSprint = false;
			if (Ghost.bHasLastKnown
				&& SetGoal(Ghost, Context, FGhostNavPoint::XZ(Ghost.LastKnownX, Ghost.LastKnownZ)))
			{
				SetMode(Ghost, EGhostMode::Investigate);
			}
			else
			{
				SetMode(Ghost, EGhostMode::Patrol);
			}
			break;
		}

		if (Ghost.bCanSee && Dist <= Config.AttackRange)
		{
			FaceTo(Ghost, Player.X, Player.Z, Dt, 8.0);
			if (!TryAttack(World, Day, Ghost))
			{
				Ghost.bWaiting = true;
			}
			break;
		}

		Ghost.bWaiting = false;
		if (World.Attack.bHasHolder && World.Attack.Holder != Ghost.Kind && Ghost.bCanSee && Dist < 3.2)
		{
			Ghost.bWaiting = true;
			FaceTo(Ghost, Player.X, Player.Z, Dt, 5.0);
			break;
		}

		if (Ghost.RepathT <= 0.0 || Ghost.Path.Num() == 0)
		{
			FGhostNavPoint Target;
			bool bHasTarget = false;
			if (Ghost.bCanSee)
			{
				Target = FGhostNavPoint::At(Player.X, Player.Y, Player.Z, Player.Floor);
				bHasTarget = true;
			}
			else if (Ghost.bHasLastKnown)
			{
				Target = FGhostNavPoint::XZ(Ghost.LastKnownX, Ghost.LastKnownZ);
				bHasTarget = true;
			}

			if (bHasTarget && Ghost.Kind == EGhostKind::Wraith && Ghost.bSawSprint && Ghost.bCanSee && Dist > 3.2)
			{
				const double NX = -(Player.Z - Ghost.Z) / Dist;
				const double NZ = (Player.X - Ghost.X) / Dist;
				const double Offset = Config.FlankOffset * Ghost.FlankSide;
				const double FX = Player.X + NX * Offset;
				const double FZ = Player.Z + NZ * Offset;
				if (HasLineOfSight(
					FX, Ghost.Y + EyeHeight, FZ,
					Player.X, Player.Y + EyeHeight, Player.Z,
					Day.Doors))
				{
					Target = FGhostNavPoint::At(FX, Player.Y, FZ, Player.Floor);
				}
				else
				{
					Ghost.FlankSide = -Ghost.FlankSide;
				}
			}

			if (!bHasTarget || !SetGoal(Ghost, Context, Target))
			{
				if (Ghost.Path.Num() == 0)
				{
					Ghost.LoseT += 0.4;
				}
			}
		}
		StepAlong(Ghost, Day, Config.ChaseSpeed, Dt, Dressing);
		break;
	}
	case EGhostMode::Windup:
		FaceTo(Ghost, Player.X, Player.Z, Dt, 3.0);
		if (Ghost.T >= Config.Windup * WatchRules(Day.Difficulty).StrikeWarning)
		{
			const bool bHit = Dist <= GhostData::GhostConfigData.HitRange && HasLineOfSightToPlayer(Day, Ghost, Player, Dressing);
			EmitSfx(World, Ghost.Kind == EGhostKind::Grey ? TEXT("greyStrike") : TEXT("wraithStrike"), Ghost);
			if (bHit)
			{
				Day.Health = std::max(0.0, Day.Health - Config.Damage);
				Day.HurtFlash = GhostHitFlashSeconds;
				FGhostEvent Hurt;
				Hurt.Kind = EGhostEventKind::Hurt;
				Hurt.Text = FString::Printf(TEXT("被%s击中 −%.0f"), GhostName(Ghost.Kind), Config.Damage);
				Hurt.Value = Config.Damage;
				Hurt.X = Ghost.X;
				Hurt.Y = Ghost.Y;
				Hurt.Z = Ghost.Z;
				World.Events.Add(Hurt);
				if (Day.Health <= 0.0)
				{
					Day.FailReason = FString::Printf(TEXT("你倒在了%s的扑击下"), GhostName(Ghost.Kind));
				}
			}
			else
			{
				EmitSubtitle(World, *FString::Printf(TEXT("【%s】扑空了"), GhostName(Ghost.Kind)), Ghost);
			}
			ReleasePermit(World, Ghost, Day);
			SetMode(Ghost, EGhostMode::Recover);
		}
		break;
	case EGhostMode::Recover:
		RecoverFooting(Ghost, Player, Day, Lit, Config, Dt, Dressing);
		if (Ghost.T >= Config.Recover)
		{
			SetMode(Ghost, Ghost.bCanSee ? EGhostMode::Chase : EGhostMode::Patrol);
		}
		break;
	case EGhostMode::Recoil:
	{
		const bool bHeld = bRepelled
			|| (bRaised && Dist < Config.RepelRange + GhostData::GhostConfigData.RepelHoldMargin
				&& HasLineOfSightToPlayer(Day, Ghost, Player, Dressing));
		if (bHeld)
		{
			Ghost.T = 0.0;
			Ghost.LightT += Dt;
			if (Ghost.LightT >= GhostData::GhostConfigData.GiveUpAfter)
			{
				Ghost.Cowed = GhostData::GhostConfigData.CowedSecs;
				Ghost.bCanSee = false;
				Ghost.bHasLastKnown = false;
				Ghost.bSawSprint = false;
				Ghost.Path.Reset();
				SetMode(Ghost, EGhostMode::Patrol);
				EmitSubtitle(World, *FString::Printf(TEXT("【%s】受不了灯光，退走了"), GhostName(Ghost.Kind)), Ghost);
				break;
			}
		}
		const double D = std::max(Dist, 1e-3);
		const double Speed = Config.ChaseSpeed * 0.8;
		if (Dist < Config.RepelRange)
		{
			const FCollisionBoxes Boxes = GhostSolids(Day.Doors,Ghost.Y,Dressing);
			MoveCircle(
				Ghost.X,
				Ghost.Z,
				((Ghost.X - Player.X) / D) * Speed * Dt,
				((Ghost.Z - Player.Z) / D) * Speed * Dt,
				GhostData::GhostConfigData.Radius,
				Boxes,
				CylindersAt(Ghost.Y));
			const TOptional<FSupport> Support = SupportY(Ghost.X, Ghost.Z, Ghost.Y);
			if (Support.IsSet())
			{
				Ghost.Y = Support.GetValue().Y;
				Ghost.Floor = Support.GetValue().Floor;
			}
		}
		FaceTo(Ghost, Player.X, Player.Z, Dt, 4.0);
		if (Ghost.T >= GhostData::GhostConfigData.RepelDuration)
		{
			Ghost.Path.Reset();
			SetMode(Ghost, Ghost.bCanSee ? EGhostMode::Chase : EGhostMode::Patrol);
		}
		break;
	}
	case EGhostMode::Flee:
	{
		const bool bDone = StepAlong(Ghost, Day, Config.ChaseSpeed, Dt, Dressing);
		if (!GhostInAnyLightZone(Lit, Ghost.X, Ghost.Z, 0.3, true, Ghost.Floor) || bDone)
		{
			Ghost.Path.Reset();
			SetMode(Ghost, EGhostMode::Patrol);
		}
		break;
	}
	case EGhostMode::Bang:
	{
		if (Day.Doors.Gatehouse)
		{
			SetMode(Ghost, EGhostMode::Chase);
			break;
		}
		if (Day.Bolted && Ghost.bBangOpens)
		{
			Ghost.bBangOpens = false;
			Ghost.T = std::max(Ghost.T, GhostData::GhostConfigData.Grey.DoorBangSecs - 1.2);
		}
		if (std::floor(Ghost.T / 0.7) != std::floor((Ghost.T - Dt) / 0.7))
		{
			EmitSfx(World, TEXT("bang"), Ghost);
		}
		const double Need = Ghost.bBangOpens
			? GhostData::GhostConfigData.Grey.DoorBangSecs
			: std::min(GhostData::GhostConfigData.Grey.DoorBangSecs, 1.8);
		if (Ghost.T >= Need)
		{
			if (Ghost.bBangOpens)
			{
				Day.Doors.Gatehouse = true;
				EmitSfx(World, TEXT("doorBurst"), Ghost);
				EmitSubtitle(World, TEXT("【灰影】撞开了门房门——撤出去，或者举灯"), Ghost);
				Ghost.bHasLastKnown = true;
				Ghost.LastKnownX = Player.X;
				Ghost.LastKnownZ = Player.Z;
				Ghost.LoseT = 0.0;
				SetMode(Ghost, EGhostMode::Alert);
			}
			else
			{
				EmitSubtitle(World, TEXT("【灰影】拍不开加闩的门，转身离去"), Ghost);
				Ghost.bHasLastKnown = false;
				Ghost.bSawSprint = false;
				Ghost.Path.Reset();
				SetMode(Ghost, EGhostMode::Patrol);
			}
		}
		break;
	}
	case EGhostMode::Dissolve:
	case EGhostMode::Gone:
		break;
	}

	KeepOutOfLight(Ghost, Lit, Day, Dressing);
}

} // namespace

bool PlayerStandsInLight(const FDayState& Day, const FWalker& Walker)
{
	TArray<FGhostLightZone> Lit;
	BuildGhostLightZones(Day.LampBurn, Day.Braziers.Chapel, Day.Braziers.Side, Lit);
	return PlayerIsLit(Day, Walker, Lit);
}

const FGhostConfig& GetGhostConfig()
{
	return GhostData::GhostConfigData;
}

double GhostNoiseRadius(const EGhostNoiseKind Kind)
{
	const FGhostNoiseConfig& Noise = GhostData::GhostConfigData.Noise;
	switch (Kind)
	{
	case EGhostNoiseKind::Sprint:
		return Noise.Sprint;
	case EGhostNoiseKind::Gate:
		return Noise.Gate;
	case EGhostNoiseKind::Chest:
		return Noise.Chest;
	case EGhostNoiseKind::Door:
	default:
		return Noise.Door;
	}
}

FGhostState CreateGhostState(const EGhostKind Kind)
{
	FGhostState Ghost;
	Ghost.Kind = Kind;
	for (const GhostData::FGhostSpawnDef& Spawn : GhostData::GhostSpawns)
	{
		if (Spawn.Kind == Kind)
		{
			Ghost.X = Spawn.X;
			Ghost.Y = Spawn.Y;
			Ghost.Z = Spawn.Z;
			Ghost.Yaw = Spawn.Yaw;
			Ghost.Floor = Spawn.Floor;
			break;
		}
	}
	Ghost.Mode = EGhostMode::Patrol;
	Ghost.T = 0.0;
	Ghost.PatrolIdx = 0;
	Ghost.Path.Reset();
	Ghost.bHasGoal = false;
	Ghost.bHasLastKnown = false;
	Ghost.bCanSee = false;
	Ghost.LoseT = 0.0;
	Ghost.SenseT = Kind == EGhostKind::Grey ? 0.0 : 0.06;
	Ghost.RepathT = 0.0;
	Ghost.StuckT = 0.0;
	Ghost.RepelCd = 0.0;
	Ghost.LightT = 0.0;
	Ghost.Cowed = 0.0;
	Ghost.bSawSprint = false;
	Ghost.FlankSide = 1.0;
	Ghost.bBangOpens = false;
	Ghost.bWaiting = false;
	return Ghost;
}

namespace
{
/**
 * The only door on 2F is the stair gate, so a 2F door noise is the repaired gate
 * being slammed shut. Iron ringing that close breaks a hunt: nearby shades lose
 * the warden and drift back to patrol, and the slam no longer lures them in.
 */
void RepelFromSlammedGate(FGhostWorld& World, const FDayState& Day, TArray<FGhostNoise>& Noises)
{
	for (int32 I = Noises.Num() - 1; I >= 0; --I)
	{
		const FGhostNoise& Noise = Noises[I];
		if (Noise.Kind != EGhostNoiseKind::Door || Noise.Floor != EFloor::F2)
		{
			continue;
		}
		bool bRepelled = false;
		for (FGhostState& Ghost : World.Ghosts)
		{
			const bool bHunting = GhostThreatens(Ghost)
				|| Ghost.Mode == EGhostMode::Investigate
				|| Ghost.Mode == EGhostMode::Recover;
			if (!bHunting || Ghost.Mode == EGhostMode::Bang || Ghost.Floor != EFloor::F2
				|| std::hypot(Ghost.X - Noise.X, Ghost.Z - Noise.Z) > GateSlamRepelRadius)
			{
				continue;
			}
			ReleasePermit(World, Ghost, Day);
			Ghost.Cowed = GhostData::GhostConfigData.CowedSecs;
			Ghost.bCanSee = false;
			Ghost.bHasLastKnown = false;
			Ghost.bSawSprint = false;
			Ghost.Path.Reset();
			SetMode(Ghost, EGhostMode::Patrol);
			EmitSfx(World, TEXT("recoil"), Ghost);
			EmitSubtitle(World, *FString::Printf(TEXT("【%s】被铁栅的震响逼退，丢了你的踪迹"), GhostName(Ghost.Kind)), Ghost);
			bRepelled = true;
		}
		if (bRepelled)
		{
			Noises.RemoveAt(I);
		}
	}
}
} // namespace

void ResetGhosts(FGhostWorld& World)
{
	World.Ghosts.Reset();
	World.Ghosts.Add(CreateGhostState(EGhostKind::Grey));
	World.Ghosts.Add(CreateGhostState(EGhostKind::Wraith));
	World.Attack = FGhostAttackPermit();
	World.Noises.Reset();
	World.Events.Reset();
	World.bInvalidatePathsRequested = false;
	World.LastNavRevision = 0;
}

void UpdateGhosts(
	FGhostWorld& World,
	FDayState& Day,
	const FWalker& Walker,
	const double Dt, const FCollisionBoxes* Dressing)
{
	// NightT/SafeT, HurtFlash decay and the Failed commit are owned by
	// BeginDayStep/TickNightSurvival/EndDayStep. Ghost writes only strike effects.
	if (Day.Phase == EDayPhase::Ended || Day.Phase == EDayPhase::Failed)
	{
		World.Noises.Reset();
		Day.PendingNoises.Reset();
		return;
	}

	if (World.bInvalidatePathsRequested || World.LastNavRevision != static_cast<uint32>(Day.GhostNavRevision))
	{
		for (FGhostState& Ghost : World.Ghosts)
		{
			Ghost.RepathT = 0.0;
		}
		World.bInvalidatePathsRequested = false;
		World.LastNavRevision = Day.GhostNavRevision;
	}

	const bool bNight = Day.Phase == EDayPhase::Night;
	TArray<FGhostNoise> Noises;
	if (bNight)
	{
		Noises = World.Noises;
		for (const FNightNoise& DayNoise : Day.PendingNoises)
		{
			FGhostNoise Noise;
			Noise.X = DayNoise.X;
			Noise.Y = DayNoise.Y;
			Noise.Z = DayNoise.Z;
			Noise.Floor = DayNoise.Floor;
			Noise.Radius = DayNoise.Radius;
			Noise.Kind = static_cast<EGhostNoiseKind>(DayNoise.Kind);
			Noises.Add(Noise);
		}
	}
	bool bSprinting = false;
	for (const FGhostNoise& Noise : Noises)
	{
		if (Noise.Kind == EGhostNoiseKind::Sprint)
		{
			bSprinting = true;
			break;
		}
	}

	if (bNight && Day.Repairs.Gate)
	{
		RepelFromSlammedGate(World, Day, Noises);
	}

	TArray<FGhostLightZone> Lit;
	BuildGhostLightZones(Day.LampBurn, Day.Braziers.Chapel, Day.Braziers.Side, Lit);
	FGhostNavContext Context;
	BuildContext(Day, Context);

	for (FGhostState& Ghost : World.Ghosts)
	{
		UpdateGhost(World, Day, Walker, Ghost, Dt, Noises, Lit, Context, bSprinting, Dressing);
	}

	if (World.Attack.bHasHolder)
	{
		const FGhostState* Holder = FindGhostState(World, World.Attack.Holder);
		if (Holder == nullptr || Holder->Mode != EGhostMode::Windup)
		{
			World.Attack.bHasHolder = false;
			World.Attack.LastRelease = Day.NightT;
		}
	}

	World.Noises.Reset();
	Day.PendingNoises.Reset();

}

void DissolveGhosts(FGhostWorld& World)
{
	World.Attack.bHasHolder = false;
	for (FGhostState& Ghost : World.Ghosts)
	{
		if (Ghost.Mode != EGhostMode::Gone && Ghost.Mode != EGhostMode::Dissolve)
		{
			SetMode(Ghost, EGhostMode::Dissolve);
		}
	}
}

bool GhostThreatens(const FGhostState& Ghost)
{
	return Ghost.Mode == EGhostMode::Chase
		|| Ghost.Mode == EGhostMode::Windup
		|| Ghost.Mode == EGhostMode::Alert
		|| Ghost.Mode == EGhostMode::Bang;
}

void InvalidateGhostPaths(FGhostWorld& World)
{
	World.bInvalidatePathsRequested = true;
	for (FGhostState& Ghost : World.Ghosts)
	{
		Ghost.RepathT = 0.0;
	}
}

void QueueGhostNoise(FGhostWorld& World, const FGhostNoise& Noise)
{
	FGhostNoise Copy = Noise;
	if (Copy.Radius <= 0.0)
	{
		Copy.Radius = GhostNoiseRadius(Copy.Kind);
	}
	World.Noises.Add(Copy);
}

void ClearGhostNoises(FGhostWorld& World)
{
	World.Noises.Reset();
}

void ConsumeGhostEvents(FGhostWorld& World, TArray<FGhostEvent>& OutEvents)
{
	OutEvents = MoveTemp(World.Events);
	World.Events.Reset();
}

FGhostState* FindGhostState(FGhostWorld& World, const EGhostKind Kind)
{
	for (FGhostState& Ghost : World.Ghosts)
	{
		if (Ghost.Kind == Kind)
		{
			return &Ghost;
		}
	}
	return nullptr;
}

const FGhostState* FindGhostState(const FGhostWorld& World, const EGhostKind Kind)
{
	for (const FGhostState& Ghost : World.Ghosts)
	{
		if (Ghost.Kind == Kind)
		{
			return &Ghost;
		}
	}
	return nullptr;
}

double GhostDissolveAlpha(const FGhostState& Ghost)
{
	if (Ghost.Mode == EGhostMode::Gone)
	{
		return 0.0;
	}
	if (Ghost.Mode != EGhostMode::Dissolve)
	{
		return 1.0;
	}
	return std::max(0.0, 1.0 - Ghost.T / GhostData::GhostConfigData.DissolveSecs);
}

FNightGhostState MakeNightGhostState(const FGhostWorld& World)
{
	FNightGhostState State;
	for (const FGhostState& Ghost : World.Ghosts)
	{
		if (Ghost.Mode == EGhostMode::Gone || Ghost.Mode == EGhostMode::Dissolve)
		{
			continue;
		}
		State.bThreatens = State.bThreatens || GhostThreatens(Ghost);
		State.bInGatehouse = State.bInGatehouse
			|| (Ghost.Floor == EFloor::F1 && RegionAt(Ghost.X, Ghost.Z) == ERegion::Gatehouse);
	}
	return State;
}

void SyncGhostDoorBlockMask(FDayState& Day, const FGhostWorld& World)
{
	const EDoorId Doors[] = {EDoorId::Gatehouse, EDoorId::Gate, EDoorId::ChapelFront};
	for (const EDoorId Door : Doors)
	{
		FCollisionBox Box;
		if (!TryGetDoorBox(Door, Box))
		{
			continue;
		}
		bool bBlocked = false;
		for (const FGhostState& Ghost : World.Ghosts)
		{
			if (Ghost.Mode == EGhostMode::Gone)
			{
				continue;
			}
			if (BodyOverlapsBox(Ghost.X, Ghost.Y, Ghost.Z, GhostData::GhostConfigData.Radius, Box))
			{
				bBlocked = true;
				break;
			}
		}
		SetGhostDoorBlocked(Day, Door, bBlocked);
	}
}

bool WindChainEngaged(const FGhostWorld& World)
{
	if (World.Attack.bHasHolder)
	{
		return true;
	}
	for (const FGhostState& Ghost : World.Ghosts)
	{
		if (GhostThreatens(Ghost) || Ghost.Mode == EGhostMode::Recover)
		{
			return true;
		}
	}
	return false;
}

bool WindChainUnderThreat(
	const FGhostWorld& World,
	const FDayState& Day,
	const FWalker& Walker)
{
	if (WindChainEngaged(World))
	{
		return true;
	}

	TArray<FGhostLightZone> Lit;
	BuildGhostLightZones(Day.LampBurn, Day.Braziers.Chapel, Day.Braziers.Side, Lit);
	for (const FGhostState& Ghost : World.Ghosts)
	{
		if (Ghost.Mode != EGhostMode::Patrol && Ghost.Mode != EGhostMode::Investigate)
		{
			continue;
		}
		if (Ghost.bCanSee || SeesPlayer(Day, Walker, Ghost, Lit))
		{
			return true;
		}
	}
	return false;
}

void InvestigateWindChain(FGhostWorld& World, const FDayState& Day)
{
	FGhostState* Grey = nullptr;
	for (FGhostState& Ghost : World.Ghosts)
	{
		if (Ghost.Kind == EGhostKind::Grey && Ghost.Mode == EGhostMode::Patrol)
		{
			Grey = &Ghost;
			break;
		}
	}
	if (Grey == nullptr || Grey->Cowed > 0.0)
	{
		return;
	}
	if (!WindChainCanHear(Day.Doors, Grey->X, Grey->Y, Grey->Z, Grey->Floor, WindChainHearRange))
	{
		return;
	}

	FGhostNavContext Context;
	BuildContext(Day, Context);
	const FGhostNavPoint Stand = FGhostNavPoint::At(WindStandX, 0.0, WindStandZ, EFloor::F1);
	const FGhostNavPoint From = FGhostNavPoint::At(Grey->X, Grey->Y, Grey->Z, Grey->Floor);
	TArray<FGhostNavPoint> Path;
	if (!FindGhostPath(From, Stand, Context, true, Path) || Path.Num() == 0)
	{
		return;
	}
	const FGhostNavPoint& End = Path[Path.Num() - 1];
	if (End.X != Stand.X || End.Z != Stand.Z || End.Floor != Stand.Floor)
	{
		return;
	}
	Grey->Path = MoveTemp(Path);
	Grey->bHasGoal = true;
	Grey->GoalX = Stand.X;
	Grey->GoalZ = Stand.Z;
	Grey->RepathT = 0.4;
	SetMode(*Grey, EGhostMode::Investigate);
}

} // namespace Ashen
