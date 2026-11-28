#include "AshCharactersTypes.h"

FAshCharactersDayObservation AshCharactersDayFromState(const Ashen::FDayState& Day)
{
    FAshCharactersDayObservation Out;
    Out.Phase = static_cast<uint8>(Day.Phase);
    Out.bUiPaused = Day.IsUiPaused();
    Out.bHasLantern = Day.HasLantern;
    Out.bLanternOn = Day.LanternOn;
    Out.bLanternRaised = Day.LanternRaised;
    Out.LanternOil = static_cast<float>(Day.LanternOil);
    Out.Health = static_cast<float>(Day.Health);
    Out.Cold = static_cast<float>(Day.Cold);
    Out.bGatehouseDoorOpen = Day.Doors.Gatehouse;
    Out.bGateDoorOpen = Day.Doors.Gate;
    Out.bChapelFrontDoorOpen = Day.Doors.ChapelFront;
    return Out;
}
