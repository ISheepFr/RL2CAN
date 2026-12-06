#pragma once

#include <cstdint>
#include <array>

class CANFrame
{
private:
    uint32_t m_id;
    uint8_t m_dlc;
    std::array<uint8_t, 8> m_data{};

public:
    CANFrame(uint32_t id, uint8_t dlc);

    // Data
    void setByte(uint8_t index, uint8_t value);
    uint8_t getByte(uint8_t index) const;

    // Frame info
    uint32_t getID() const;
    uint8_t getDLC() const;

    const std::array<uint8_t, 8>& getData() const;
};
