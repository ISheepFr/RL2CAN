#include "pch.h"
#include "CANFrame.h"

#include <stdexcept>

CANFrame::CANFrame(uint32_t id, uint8_t dlc)
    : m_id(id), m_dlc(dlc)
{
    if (dlc > 8)
        throw std::invalid_argument("Invalid CAN DLC");
}

void CANFrame::setByte(uint8_t index, uint8_t value)
{
    if (index >= m_dlc)
        throw std::out_of_range("Invalid CAN data index");

    m_data[index] = value;
}

uint8_t CANFrame::getByte(uint8_t index) const
{
    if (index >= m_dlc)
        throw std::out_of_range("Invalid CAN data index");

    return m_data[index];
}

uint32_t CANFrame::getID() const
{
    return m_id;
}

uint8_t CANFrame::getDLC() const
{
    return m_dlc;
}

const std::array<uint8_t, 8>& CANFrame::getData() const
{
    return m_data;
}
