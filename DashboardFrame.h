#pragma once
#include "CANFrame.h"

class DashboardFrame
{
private:

public:

	// TODO : remove hardcoded value (frame ID)
	// and add possibility to fill the frame ID and schematics of the frame
	// GOAL -> generalize to every Instrument Cluster (virtual class/ override)
	static CANFrame makeSpeedAndRpmFrame(int speed, int rpm);
};

