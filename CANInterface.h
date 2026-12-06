#pragma once

#include "CANFrame.h"
#include "libusb.h"
#include <thread>
#include <atomic>
#include <mutex>

/*
* MAIN PROBLEM (SOLVED):
* - Dashboard needle briefly moved to the expected value, then immediately returned to zero.
*
* ROOT CAUSE:
* - echo_id was always set to 0.
* - USB responses from the IN endpoint (0x81) were never read.
* - No proper echo ID management or transmission confirmation handling.
*
* INVESTIGATION:
* - Compared implementation with the official Linux gs_usb driver.
* - Found that it uses 10 echo IDs (0-9) to track pending CAN transmissions.
* - It continuously reads USB responses from the IN endpoint to retrieve transmission echoes.
*
* SOLUTION:
* - Implemented an echo ID allocation system (0-9).
* - Added a dedicated receive thread to read from endpoint 0x81.
* - Released each echo ID when its corresponding transmission confirmation was received.
*
* RESULT:
* - CAN communication became stable.
* - Dashboard needle now remains at the expected value.
*/

class CANInterface
{
private:
    std::thread m_rxThread;
    std::atomic<bool> m_rxRunning{ false };

    std::mutex m_echoMutex;
    std::array<bool, 10> m_echoInUse{};

    void receiveLoop();
    int allocateEchoId();
    void releaseEchoId(uint32_t echoId);

    // Grabbed by doing Periph -> Details -> ID number
    // USB\VID_1D50&PID_606F&REV_0000&MI_00
    // USB\VID_1D50& PID_606F& MI_00
    static constexpr uint16_t VID = 0x1D50;
    static constexpr uint16_t PID = 0x606F;

    static constexpr uint32_t CAN_BITRATE = 500000;

    libusb_context* m_context = nullptr;
    libusb_device_handle* m_handle = nullptr;

    int m_interface = -1;

    unsigned char m_endpointIn = 0;
    unsigned char m_endpointOut = 0;

    bool m_connected = false;
    bool m_interfaceClaimed = false;

    uint8_t m_channelCount = 0;
    uint8_t m_channel = 0;

    uint32_t m_canClockHz = 0;
    uint32_t m_tseg1Min = 0;
    uint32_t m_tseg1Max = 0;
    uint32_t m_tseg2Min = 0;
    uint32_t m_tseg2Max = 0;
    uint32_t m_sjwMax = 0;
    uint32_t m_brpMin = 0;
    uint32_t m_brpMax = 0;
    uint32_t m_brpInc = 0;
    uint32_t m_features = 0;

    bool m_canStarted = false;

    bool setCANMode(uint32_t mode);

public:
    bool startCAN();
    bool open();
    void close();
    bool initializeGSUSB();
    bool inspectDevice();
    bool sendFrame(const CANFrame& frame);
    bool readBitTimingConstants();
    bool configureBitTiming();
};