#include "pch.h"
#include "CAN2RL.h"
#include <chrono>


BAKKESMOD_PLUGIN(CAN2RL, "Transform boost to CAN frame", plugin_version, PLUGINTYPE_FREEPLAY)

std::shared_ptr<CVarManagerWrapper> _globalCvarManager;

void CAN2RL::onLoad()
{
	_globalCvarManager = cvarManager;
	LOG("Plugin loaded!");

	if (canInterface.open())
	{
		LOG("USB interface initialized!");
		canInterface.inspectDevice();
	}
	else
	{
		LOG("USB interface initialization failed!");
	}

	gameWrapper->HookEvent(
		"Function TAGame.Car_TA.SetVehicleInput",
		[this](std::string eventName)
		{
			static auto lastSend = std::chrono::steady_clock::now();
			auto now = std::chrono::steady_clock::now();

			// Execute the task each 20ms
			if (now - lastSend < std::chrono::milliseconds(20))
				return;

			lastSend = now;

			// Update the car object properties regarding RL inputs (speed, boost)
			updateCarData();

			// Data are valid, (object are still existing...)
			if (myCarData.getValid())
			{
				// Set CAN message and send it
				sendDashboardFrames();
			}
		}
	);
}

void CAN2RL::onUnload()
{
	canInterface.close();
	LOG("ADIOS");
}


void CAN2RL::updateCarData()
{
	// Leave freeplay, not valid anymore...
	if (!gameWrapper->IsInFreeplay()) {
		myCarData.setValid(false);
		return;
	}

	// Car object for accessing boost
	CarWrapper car = gameWrapper->GetLocalCar();
	if (car.IsNull())
	{
		myCarData.setValid(false);
		return;
	}

	// Boost object
	BoostWrapper boost = car.GetBoostComponent();
	if (boost.IsNull())
	{
		myCarData.setValid(false);
		return;
	}

	// Transform RAW speed and set it
	myCarData.setSpeed(car.GetForwardSpeed());

	// Set RAW and scaled boost value
	myCarData.setRawBoostAmount(boost.GetCurrentBoostAmount());
	myCarData.setScaledBoostAmount(boost.GetCurrentBoostAmount());
	
	// No problem, validate the data
	myCarData.setValid(true);
}

void CAN2RL::sendDashboardFrames()
{
	// Construction of the CAN frame to send
	// with the speed value and boost value of CarData object
	CANFrame boostFrame = 
		DashboardFrame::makeSpeedAndRpmFrame(myCarData.getSpeed(),myCarData.getScaledBoostAmount());

	LOG(myCarData.toString());

	// Send the CAN frame previously built
	sendCANFrame(boostFrame);
}

void CAN2RL::sendCANFrame(const CANFrame& frame)
{
	if (!canInterface.sendFrame(frame))
	{
		LOG("Failed to send CAN frame!");
	}
}