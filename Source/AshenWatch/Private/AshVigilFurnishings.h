#pragma once
#include "AshCollision.h"
class UWorld;
// Append only after a mesh is actually seated; boxes are map-local, not save data.
void AshSeatVigilFurnishings(UWorld& World, Ashen::FCollisionBoxes& Boxes);
