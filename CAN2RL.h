#pragma once

#include "GuiBase.h"
#include "bakkesmod/plugin/bakkesmodplugin.h"
#include "bakkesmod/plugin/pluginwindow.h"
#include "bakkesmod/plugin/PluginSettingsWindow.h"

#include "CANFrame.h"
#include "CarData.h"
#include "DashboardFrame.h"
#include "CANInterface.h"
#include <thread>
#include <atomic>

#include "version.h"
constexpr auto plugin_version = stringify(VERSION_MAJOR) "." stringify(VERSION_MINOR) "." stringify(VERSION_PATCH) "." stringify(VERSION_BUILD);


class CAN2RL: public BakkesMod::Plugin::BakkesModPlugin
{

public:

	void onLoad() override;
	void onUnload() override;

private:

	// Object to store raw/transformedd input from rocket league 
	// like boost, car speed and maybe more

	// boostMin,speedMax, boostMax
	// Used to clamp the value and use the following range of value on Instrument Cluster
	CarData myCarData{ 0,220,6000 };

	// Update CarData object with Rocket League values
	void updateCarData();

	//CAN communication
	void sendDashboardFrames();
	void sendCANFrame(const CANFrame &frame);

	CANInterface canInterface;

};
