#pragma once
class CarData
{
private:
	// Raw Boost
	float m_rawBoostAmount = 0.0f;
	float m_rawMaxBoost = 1.0f;

	// Scaled Boost
	float m_scaledBoostAmount = 0.0;

	// Scaled speed
	float m_speed;

	bool m_jump = false;
	bool m_handbrake = false;

	bool m_valid = false;

	// Scaling config - INTEGER

	// Range that will be used on the dashboard for the boost
	// (RPM gauge)
	int m_boostMin;
	int m_boostMax;

	// Range that will be used on the dashboard for the speed
	// (SPEED gauge)

	int m_speedMax;

	// Here we can add speed throttle, steer, pitch, yaw, roll etc...

public:

	CarData(int boostMin, int speedMax, int boostMax);

    std::string toString() const;

	float getRawBoostAmount();
	void setRawBoostAmount(float boost);

	float getScaledBoostAmount();
	void setScaledBoostAmount(float boost);

	void setJump(bool jump) ;
	bool getJump();

	bool getValid();
	void setValid(bool valid);    

	float getSpeed();
	void setSpeed(float speed);
};

