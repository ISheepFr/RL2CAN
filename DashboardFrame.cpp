#include "pch.h"
#include "DashboardFrame.h"

CANFrame DashboardFrame::makeSpeedAndRpmFrame(int speed, int rpm)
{
    // Factor calculated to fit dashboard metrics
    speed = speed * 96;
   
    // All the logic for speed
    // frame ID harcoded, catch by reverse engineering it
    CANFrame frame(0x201, 8);
    LOG("DashboardFrame ID: " + std::to_string(frame.getID()));

    // Boost: bytes 0-1
    frame.setByte(0, (rpm >> 8) & 0xFF);
    frame.setByte(1, rpm & 0xFF);

    // Speed: bytes 4-5
    frame.setByte(4, (speed >> 8) & 0xFF);
    frame.setByte(5, speed & 0xFF);

    return frame;
}
