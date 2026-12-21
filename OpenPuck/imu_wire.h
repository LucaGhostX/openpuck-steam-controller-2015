#pragma once
#include "triton.h"

// PuckInput motion units: 16384 counts/g, 32768 counts/2000 deg/s.
// A saturating sign change also handles the asymmetric int16 endpoint.
inline int16_t imuNegate(int16_t v)
{
	return v == INT16_MIN ? INT16_MAX : static_cast<int16_t>(-v);
}

inline int16_t imuScale(int16_t v, int32_t num, int32_t den)
{
	const int32_t n = int32_t(v) * num;
	const int32_t rounded = (n + (n < 0 ? -den / 2 : den / 2)) / den;
	return static_cast<int16_t>(rounded > INT16_MAX ? INT16_MAX :
				   rounded < INT16_MIN ? INT16_MIN : rounded);
}

// Sony USB motion: 16 counts/(deg/s), 8192 counts/g.
inline int16_t sonyGyro(int16_t v) { return imuScale(v, 125, 128); }
inline int16_t sonyAccel(int16_t v) { return imuScale(v, 1, 2); }

// Match the existing Switch factory calibration: 13371 counts/936 deg/s.
inline int16_t switchGyro(int16_t v) { return imuScale(v, 872, 1000); }
inline int16_t switchAccel(int16_t v) { return imuScale(v, 1, 4); }

// DS4 sensor ticks are 16/3 microseconds; low 16 bits wrap naturally.
inline uint16_t ds4SensorTicks(uint32_t us)
{
	return uint16_t((uint64_t(us) * 3u) / 16u);
}

// Sixaxis native wire words: unsigned 10-bit, most significant byte first.
inline void ds3MotionWord(uint8_t *out, int32_t delta)
{
	int32_t v = 512 + delta;
	if (v < 0) v = 0;
	if (v > 1023) v = 1023;
	out[0] = uint8_t(v >> 8);
	out[1] = uint8_t(v);
}

inline void ds3Motion(uint8_t *out, const PuckInput &in)
{
	// DS3 lateral polarity follows the in-game tilt direction.
	// Preserve X/Y polarity and direct axis order; test Z polarity.
	ds3MotionWord(out, imuScale(in.ax, 113, 16384));
	ds3MotionWord(out + 2, imuScale(in.ay, 113, 16384));
	ds3MotionWord(out + 4, imuScale(imuNegate(in.az), 113, 16384));
	// One yaw sensor, nominal 123 counts/90 deg/s, not a 3-axis gyro.
	ds3MotionWord(out + 6, imuScale(imuNegate(in.gz), 1025, 12288));
}
