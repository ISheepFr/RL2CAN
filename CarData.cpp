#include "pch.h"
#include "CarData.h"

float CarData::getRawBoostAmount()
{
	return m_rawBoostAmount;
}

void CarData::setRawBoostAmount(float boost)
{
	m_rawBoostAmount = boost;
}

CarData::CarData(int boostMin, int speedMax, int boostMax):m_boostMin{boostMin}, m_speedMax{speedMax}, m_boostMax{boostMax}
{

}

std::string CarData::toString() const
{
	return "Raw Boost: " + std::to_string(m_rawBoostAmount)
		+ " | Scaled Boost: " + std::to_string(m_scaledBoostAmount)
		+ " | Scaled speed: " + std::to_string(m_speed)
		+ " | Jump active: " + std::to_string(m_jump)
		+ " | Valid: " + std::string(m_valid ? "true" : "false");
}

float CarData::getScaledBoostAmount()
{
	return m_scaledBoostAmount;
}


void CarData::setScaledBoostAmount(float boost)
{
	// Clamping just in case...u know...
	if (boost < 0.0f) boost = 0.0f;
	if (boost > 1.0f) boost = 1.0f;

	// Classic linear interpolation
	m_scaledBoostAmount = m_boostMin + boost * (m_boostMax - m_boostMin);
}

void CarData::setJump(bool jump)
{
	m_jump = jump;
}

bool CarData::getJump()
{
	return m_jump;
}

bool CarData::getValid()
{
	return m_valid;
}

void CarData::setValid(bool valid)
{
	m_valid = valid;
}

float CarData::getSpeed()
{
	return m_speed;
}

void CarData::setSpeed(float speed)
{
	// Found by measuring the max speed value return by Rocket League
	float max = 2299.8869f;

	// Interestingly, speed can be negative when driving backward
	// taking the absolute value so it's only positive
	float absSpeed = std::abs(speed);

	// Clamping just in case...u know...
	if (absSpeed > max) absSpeed = max;

	// Classical linear interpolation
	m_speed = 0.0f + (absSpeed / max) * (m_speedMax - 0.0f);

}
