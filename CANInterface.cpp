#include "pch.h"
#include "CANInterface.h"
#include <array>
#include <string>
#include <iostream>
#include <sstream>
#include <iomanip>



bool CANInterface::setCANMode(uint32_t mode)
{
    if (!m_handle || !m_interfaceClaimed)
    {
        LOG("USB interface is not ready!");
        return false;
    }

    constexpr uint8_t GS_USB_BREQ_MODE = 2;

    // gs_device_mode:
    // uint32_t mode
    // uint32_t flags

    unsigned char buffer[8] = {};

    auto writeLE32 = [](unsigned char* data, uint32_t value)
        {
            data[0] = static_cast<unsigned char>(value);
            data[1] = static_cast<unsigned char>(value >> 8);
            data[2] = static_cast<unsigned char>(value >> 16);
            data[3] = static_cast<unsigned char>(value >> 24);
        };

    writeLE32(&buffer[0], mode);

    // Flags = 0 : mode normal, sans option supplémentaire
    writeLE32(&buffer[4], 0);

    int result = libusb_control_transfer(
        m_handle,
        LIBUSB_ENDPOINT_OUT |
        LIBUSB_REQUEST_TYPE_VENDOR |
        LIBUSB_RECIPIENT_INTERFACE,
        GS_USB_BREQ_MODE,
        m_channel,
        0,
        buffer,
        sizeof(buffer),
        1000
    );

    if (result != sizeof(buffer))
    {
        LOG("GS_USB MODE failed: " +
            std::to_string(result) + " (" +
            libusb_error_name(result) + ")");
        return false;
    }

    return true;
}



bool CANInterface::startCAN()
{
    constexpr uint32_t GS_CAN_MODE_START = 1;

    if (!setCANMode(GS_CAN_MODE_START))
    {
        LOG("Failed to start CAN controller!");
        return false;
    }

    m_canStarted = true;

    LOG("CAN controller started!");
    LOG("CAN bus mode: NORMAL");

    return true;
}

 
bool CANInterface::open()
{
    // Init libusb dll
    int result = libusb_init(&m_context);

    if (result != LIBUSB_SUCCESS)
    {
        LOG("libusb_init failed: " + std::to_string(result));
        return false;
    }

    // Looking for the USB device
    m_handle = libusb_open_device_with_vid_pid(
        m_context,
        VID,
        PID
    );

    if (!m_handle)
    {
        LOG("USB device not found!");
        close();
        return false;
    }

    LOG("Jhoinrch USB-to-CAN detected!");

    // Detect interface annd endpoints
    if (!inspectDevice())
    {
        LOG("USB descriptor inspection failed!");
        close();
        return false;
    }

    // Reserve USB interface
    result = libusb_claim_interface(m_handle, m_interface);

    if (result != LIBUSB_SUCCESS)
    {
        LOG("Failed to claim USB interface: " +
            std::to_string(result) + " (" +
            libusb_error_name(result) + ")");

        close();
        return false;
    }

    m_interfaceClaimed = true;

    LOG("USB interface successfully claimed!");
   
    if (!initializeGSUSB())
    {
        LOG("GS_USB initialization failed!");
        close();
        return false;
    }

    LOG("GS_USB initialized successfully!");

    if (!readBitTimingConstants())
    {
        LOG("Failed to read CAN timing constants!");
        close();
        return false;
    }

    LOG("CAN timing constants successfully retrieved!");

    if (!configureBitTiming())
    {
        LOG("Failed to configure CAN bitrate!");
        close();
        return false;
    }

    if (!startCAN())
    {
        LOG("Failed to start CAN!");
        close();
        return false;
    }

    m_connected = true;
    m_rxRunning = true;
    m_rxThread = std::thread(&CANInterface::receiveLoop, this);

    LOG("GS_USB RX thread launched!");
    return true;
}



void CANInterface::close()
{
    m_rxRunning = false;

    if (m_rxThread.joinable())
    {
        m_rxThread.join();
    }
    if (m_handle)
    {
        if (m_canStarted)
        {
            if (setCANMode(0))
                LOG("CAN controller stopped!");

            m_canStarted = false;
        }

        if (m_interfaceClaimed)
        {
            libusb_release_interface(m_handle, m_interface);
            m_interfaceClaimed = false;
        }

        libusb_close(m_handle);
        m_handle = nullptr;
    }

    if (m_context)
    {
        libusb_exit(m_context);
        m_context = nullptr;
    }

    m_interface = -1;
    m_endpointIn = 0;
    m_endpointOut = 0;
    m_connected = false;

}


bool CANInterface::initializeGSUSB()
{
    if (!m_handle || !m_interfaceClaimed)
    {
        LOG("USB interface is not ready!");
        return false;
    }

    // GS_USB control requests
    constexpr uint8_t GS_USB_BREQ_HOST_FORMAT = 0;
    constexpr uint8_t GS_USB_BREQ_DEVICE_CONFIG = 5;

    // 1. Configure host byte order
    // 0x0000BEEF encoded in little-endian
    unsigned char hostFormat[4] = {
        0xEF, 0xBE, 0x00, 0x00
    };

    int result = libusb_control_transfer(
        m_handle,
        LIBUSB_ENDPOINT_OUT |
        LIBUSB_REQUEST_TYPE_VENDOR |
        LIBUSB_RECIPIENT_INTERFACE,
        GS_USB_BREQ_HOST_FORMAT,
        1,
        static_cast<uint16_t>(m_interface),
        hostFormat,
        sizeof(hostFormat),
        1000
    );

    if (result != sizeof(hostFormat))
    {
        LOG("GS_USB HOST_FORMAT failed: " +
            std::to_string(result));
        return false;
    }

    LOG("GS_USB host format configured!");

    // 2. Read device configuration
    unsigned char deviceConfig[12] = {};

    result = libusb_control_transfer(
        m_handle,
        LIBUSB_ENDPOINT_IN |
        LIBUSB_REQUEST_TYPE_VENDOR |
        LIBUSB_RECIPIENT_INTERFACE,
        GS_USB_BREQ_DEVICE_CONFIG,
        1,
        static_cast<uint16_t>(m_interface),
        deviceConfig,
        sizeof(deviceConfig),
        1000
    );

    if (result != sizeof(deviceConfig))
    {
        LOG("GS_USB DEVICE_CONFIG failed: " +
            std::to_string(result));
        return false;
    }

    // 3. Extract device information
    uint8_t interfaceCount = deviceConfig[3];

    auto readLE32 = [](const unsigned char* data) -> uint32_t
        {
            return static_cast<uint32_t>(data[0]) |
                (static_cast<uint32_t>(data[1]) << 8) |
                (static_cast<uint32_t>(data[2]) << 16) |
                (static_cast<uint32_t>(data[3]) << 24);
        };

    uint32_t softwareVersion = readLE32(&deviceConfig[4]);
    uint32_t hardwareVersion = readLE32(&deviceConfig[8]);

    m_channelCount = interfaceCount + 1;

    LOG("GS_USB device configuration received!");

    LOG("CAN channels: " +
        std::to_string(m_channelCount));

    LOG("Firmware version: " +
        std::to_string(softwareVersion));

    LOG("Hardware version: " +
        std::to_string(hardwareVersion));

    return true;
}


bool CANInterface::inspectDevice()
{
    if (!m_handle)
    {
        LOG("USB device is not opened!");
        return false;
    }

    libusb_device* device = libusb_get_device(m_handle);

    libusb_config_descriptor* config = nullptr;

    int result = libusb_get_active_config_descriptor(
        device,
        &config
    );

    if (result != LIBUSB_SUCCESS)
    {
        LOG("Cannot get USB configuration: " +
            std::to_string(result));
        return false;
    }

    bool foundEndpoints = false;

    for (int i = 0; i < config->bNumInterfaces; i++)
    {
        const libusb_interface& interface = config->interface[i];

        for (int j = 0; j < interface.num_altsetting; j++)
        {
            const libusb_interface_descriptor& desc =
                interface.altsetting[j];

            LOG("Interface: " +
                std::to_string(desc.bInterfaceNumber));

            LOG("Alternate setting: " +
                std::to_string(desc.bAlternateSetting));

            unsigned char endpointIn = 0;
            unsigned char endpointOut = 0;

            for (int k = 0; k < desc.bNumEndpoints; k++)
            {
                const libusb_endpoint_descriptor& endpoint =
                    desc.endpoint[k];

                bool isBulk =
                    (endpoint.bmAttributes & LIBUSB_TRANSFER_TYPE_MASK)
                    == LIBUSB_TRANSFER_TYPE_BULK;

                bool isIn =
                    (endpoint.bEndpointAddress & LIBUSB_ENDPOINT_DIR_MASK)
                    == LIBUSB_ENDPOINT_IN;

                LOG("Endpoint: " +
                    std::to_string(endpoint.bEndpointAddress) +
                    " | Attributes: " +
                    std::to_string(endpoint.bmAttributes) +
                    " | Max packet: " +
                    std::to_string(endpoint.wMaxPacketSize));

                if (!isBulk)
                    continue;

                if (isIn)
                    endpointIn = endpoint.bEndpointAddress;
                else
                    endpointOut = endpoint.bEndpointAddress;
            }

            // Looking for interface with Bulk IN endpoint and Bulk OUT endpoint
            if (endpointIn != 0 && endpointOut != 0)
            {
                m_interface = desc.bInterfaceNumber;
                m_endpointIn = endpointIn;
                m_endpointOut = endpointOut;

                foundEndpoints = true;

                LOG("USB interface selected: " +
                    std::to_string(m_interface));

                LOG("USB IN endpoint: " +
                    std::to_string(m_endpointIn));

                LOG("USB OUT endpoint: " +
                    std::to_string(m_endpointOut));

                break;
            }
        }

        if (foundEndpoints)
            break;
    }

    libusb_free_config_descriptor(config);

    if (!foundEndpoints)
    {
        LOG("No interface with Bulk IN and Bulk OUT found!");
        return false;
    }

    return true;
}




bool CANInterface::sendFrame(const CANFrame& frame)
{
    if (!m_handle || !m_connected || !m_canStarted)
    {
        LOG("CAN interface is not ready!");
        return false;
    }

    const uint32_t canID = frame.getID();
    const uint8_t dlc = frame.getDLC();

    if (canID > 0x7FF || dlc > 8)
    {
        LOG("Invalid CAN frame!");
        return false;
    }

    // Reserve an echo ID
    int echoId = allocateEchoId();

    if (echoId < 0)
    {
        LOG("No available GS_USB echo ID!");
        return false;
    }

    std::array<unsigned char, 20> buffer{};

    auto writeLE32 = [](unsigned char* data, uint32_t value)
        {
            data[0] = static_cast<unsigned char>(value);
            data[1] = static_cast<unsigned char>(value >> 8);
            data[2] = static_cast<unsigned char>(value >> 16);
            data[3] = static_cast<unsigned char>(value >> 24);
        };

    writeLE32(&buffer[0], static_cast<uint32_t>(echoId));
    writeLE32(&buffer[4], canID);

    buffer[8] = dlc;
    buffer[9] = m_channel;
    buffer[10] = 0;
    buffer[11] = 0;

    const auto& data = frame.getData();

    for (uint8_t i = 0; i < dlc; ++i)
        buffer[12 + i] = data[i];

    std::stringstream ss;

    ss << "CAN TX | ID: 0x"
        << std::hex << std::uppercase << canID
        << " | Echo: " << std::dec << echoId
        << " | DLC: " << static_cast<int>(dlc)
        << " | DATA: ";

    for (uint8_t i = 0; i < dlc; ++i)
    {
        ss << std::hex << std::uppercase
            << std::setw(2) << std::setfill('0')
            << static_cast<int>(data[i]) << " ";
    }

    LOG(ss.str());

    int transferred = 0;

    int result = libusb_bulk_transfer(
        m_handle,
        m_endpointOut,
        buffer.data(),
        static_cast<int>(buffer.size()),
        &transferred,
        1000
    );

    if (result != LIBUSB_SUCCESS ||
        transferred != static_cast<int>(buffer.size()))
    {
        releaseEchoId(static_cast<uint32_t>(echoId));

        LOG("USB CAN transmission failed: " +
            std::string(libusb_error_name(result)));

        return false;
    }

    LOG("CAN frame submitted to USB!");

    return true;
}




bool CANInterface::readBitTimingConstants()
{
    if (!m_handle || !m_interfaceClaimed)
    {
        LOG("USB interface is not ready!");
        return false;
    }

    constexpr uint8_t GS_USB_BREQ_BT_CONST = 4;

    unsigned char buffer[40] = {};

    int result = libusb_control_transfer(
        m_handle,
        LIBUSB_ENDPOINT_IN |
        LIBUSB_REQUEST_TYPE_VENDOR |
        LIBUSB_RECIPIENT_INTERFACE,
        GS_USB_BREQ_BT_CONST,
        0,
        static_cast<uint16_t>(m_interface),
        buffer,
        sizeof(buffer),
        1000
    );

    if (result != sizeof(buffer))
    {
        LOG("BT_CONST request failed: " +
            std::to_string(result) + " (" +
            libusb_error_name(result) + ")");
        return false;
    }

    auto readLE32 = [](const unsigned char* data) -> uint32_t
        {
            return static_cast<uint32_t>(data[0]) |
                (static_cast<uint32_t>(data[1]) << 8) |
                (static_cast<uint32_t>(data[2]) << 16) |
                (static_cast<uint32_t>(data[3]) << 24);
        };

    m_features = readLE32(&buffer[0]);
    m_canClockHz = readLE32(&buffer[4]);
    m_tseg1Min = readLE32(&buffer[8]);
    m_tseg1Max = readLE32(&buffer[12]);
    m_tseg2Min = readLE32(&buffer[16]);
    m_tseg2Max = readLE32(&buffer[20]);
    m_sjwMax = readLE32(&buffer[24]);
    m_brpMin = readLE32(&buffer[28]);
    m_brpMax = readLE32(&buffer[32]);
    m_brpInc = readLE32(&buffer[36]);

    LOG("CAN timing constants received!");

    LOG("CAN clock: " +
        std::to_string(m_canClockHz) + " Hz");

    LOG("TSEG1: " +
        std::to_string(m_tseg1Min) + " - " +
        std::to_string(m_tseg1Max));

    LOG("TSEG2: " +
        std::to_string(m_tseg2Min) + " - " +
        std::to_string(m_tseg2Max));

    LOG("SJW max: " + std::to_string(m_sjwMax));

    LOG("BRP: " +
        std::to_string(m_brpMin) + " - " +
        std::to_string(m_brpMax) +
        " | increment: " + std::to_string(m_brpInc));

    LOG("Features: " + std::to_string(m_features));

    return true;
}

int CANInterface::allocateEchoId()
{
    std::lock_guard<std::mutex> lock(m_echoMutex);

    for (int i = 0; i < 10; ++i)
    {
        if (!m_echoInUse[i])
        {
            m_echoInUse[i] = true;
            return i;
        }
    }

    return -1;
}

void CANInterface::releaseEchoId(uint32_t echoId)
{
    if (echoId >= 10)
        return;

    std::lock_guard<std::mutex> lock(m_echoMutex);
    m_echoInUse[echoId] = false;
}

void CANInterface::receiveLoop()
{
    LOG("GS_USB RX thread started!");

    std::array<unsigned char, 64> buffer{};

    while (m_rxRunning)
    {
        int transferred = 0;

        int result = libusb_bulk_transfer(
            m_handle,
            m_endpointIn,
            buffer.data(),
            static_cast<int>(buffer.size()),
            &transferred,
            100
        );

        if (!m_rxRunning)
            break;

        if (result == LIBUSB_ERROR_TIMEOUT)
            continue;

        if (result != LIBUSB_SUCCESS)
        {
            LOG("USB RX error: " +
                std::string(libusb_error_name(result)));
            continue;
        }

        if (transferred < 12)
        {
            LOG("Invalid GS_USB RX packet!");
            continue;
        }

        auto readLE32 = [](const unsigned char* data) -> uint32_t
            {
                return static_cast<uint32_t>(data[0]) |
                    (static_cast<uint32_t>(data[1]) << 8) |
                    (static_cast<uint32_t>(data[2]) << 16) |
                    (static_cast<uint32_t>(data[3]) << 24);
            };

        uint32_t echoId = readLE32(&buffer[0]);
        uint32_t canId = readLE32(&buffer[4]);

        uint8_t dlc = buffer[8];
        uint8_t channel = buffer[9];

        if (channel != m_channel)
            continue;

        // Frame sended confirmation
        if (echoId != 0xFFFFFFFF)
        {
            releaseEchoId(echoId);

            LOG("CAN TX ECHO received | Echo ID: " +
                std::to_string(echoId));

            continue;
        }

        // Frame received on CAN bus
        if (dlc > 8 || transferred < 12 + dlc)
            continue;

        std::stringstream ss;

        ss << "CAN RX | ID: 0x"
            << std::hex << std::uppercase << canId
            << " | DLC: " << std::dec << static_cast<int>(dlc)
            << " | DATA: ";

        for (uint8_t i = 0; i < dlc; ++i)
        {
            ss << std::hex << std::uppercase
                << std::setw(2) << std::setfill('0')
                << static_cast<int>(buffer[12 + i]) << " ";
        }

        //LOG(ss.str());
    }

    LOG("GS_USB RX thread stopped!");
}

bool CANInterface::configureBitTiming()
{
    if (!m_handle || !m_interfaceClaimed)
    {
        LOG("USB interface is not ready!");
        return false;
    }

    constexpr uint8_t GS_USB_BREQ_BITTIMING = 1;

    // Timing for 500 kbit/s
    constexpr uint32_t propSeg = 6;
    constexpr uint32_t phaseSeg1 = 7;
    constexpr uint32_t phaseSeg2 = 2;
    constexpr uint32_t sjw = 2;
    constexpr uint32_t brp = 6;

    // gs_usb expects 5 x uint32_t in little-endian
    unsigned char buffer[20] = {};

    auto writeLE32 = [](unsigned char* data, uint32_t value)
        {
            data[0] = static_cast<unsigned char>(value);
            data[1] = static_cast<unsigned char>(value >> 8);
            data[2] = static_cast<unsigned char>(value >> 16);
            data[3] = static_cast<unsigned char>(value >> 24);
        };

    writeLE32(&buffer[0], propSeg);
    writeLE32(&buffer[4], phaseSeg1);
    writeLE32(&buffer[8], phaseSeg2);
    writeLE32(&buffer[12], sjw);
    writeLE32(&buffer[16], brp);

    int result = libusb_control_transfer(
        m_handle,
        LIBUSB_ENDPOINT_OUT |
        LIBUSB_REQUEST_TYPE_VENDOR |
        LIBUSB_RECIPIENT_INTERFACE,
        GS_USB_BREQ_BITTIMING,
        m_channel,
        0,
        buffer,
        sizeof(buffer),
        1000
    );

    if (result != sizeof(buffer))
    {
        LOG("GS_USB BITTIMING failed: " +
            std::to_string(result) + " (" +
            libusb_error_name(result) + ")");
        return false;
    }

    LOG("CAN bitrate configured: 500000 bit/s");
    LOG("BRP: 6 | Prop: 6 | Phase1: 7 | Phase2: 2 | SJW: 2");

    return true;
}


