#include "JumpAroundMode.h"

#include "macros.h"
#include "Natives/natives2.h"
#include "Scripting/World.h"
#include "Scripting/GTAped.h"
#include "Scripting/GTAvehicle.h"
#include "Scripting/GameplayCamera.h"
#include "Util/GTAmath.h"

namespace _JumpAroundMode_
{
	bool bEnabled = false;

	void BgMusic(bool enable)
	{
		(void)enable;
	}

	void StartJumping(bool enable)
	{
		bEnabled = enable;
		BgMusic(enable);
	}

	void Tick()
	{
		if (!bEnabled) return;

		Vector3 camPos = GameplayCamera::Position_get();
		DRAW_LIGHT_WITH_RANGE(camPos.x, camPos.y, camPos.z + 4.0f, GET_RANDOM_INT_IN_RANGE(0, 255), GET_RANDOM_INT_IN_RANGE(0, 255), GET_RANDOM_INT_IN_RANGE(0, 255), 50.0f, 3.0f);

		for (GTAvehicle vehicle : _worldVehicles)
		{
			if (vehicle.RequestControlOnce() && vehicle.IsOnAllWheels())
			{
				vehicle.ApplyForce(Vector3(0, 0, 1.0f));
			}
		}
		for (GTAped ped : _worldPeds)
		{
			if (!ped.IsInVehicle() && ped.RequestControlOnce() && !ped.IsInAir())
			{
				ped.ApplyForce(Vector3(0, 0, 0.4f));
			}
		}
	}
}
