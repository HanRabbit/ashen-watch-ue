#pragma once
class UWorld;
class AActor;
class UMaterialInstanceDynamic;
// Local DBuffer deposits are independent of whether the fires are currently lit.
void AshMountInteriorHistory(UWorld& World);
UMaterialInstanceDynamic* AshBindFuelBed(AActor* HearthCoals);

void AshBindShelteredStone(UWorld& World);
