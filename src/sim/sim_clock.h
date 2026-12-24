#pragma once

#include <cstdint>

enum class SimSpeed : uint8_t {
	Normal = 0,  // 1x (1 day / sec)
	Fast = 1,    // 2x (2 days / sec)
	VeryFast = 2 // 4x (4 days / sec)
};

struct ClockTickResult {
	int daysAdvanced = 0;
	int monthsAdvanced = 0;
	bool dayChanged() const { return daysAdvanced > 0; }
	bool monthChanged() const { return monthsAdvanced > 0; }
};

struct SimClock {
	static constexpr int kDaysPerMonth = 30;
	static constexpr int kMonthsPerYear = 12;
	static constexpr float kMaxFrameDtSec = 0.25f;

	int day = 1;
	int month = 1;
	int year = 1;
	int totalMonths = 1;

	bool paused = false;
	SimSpeed speed = SimSpeed::Normal;
	float baseDaysPerSecond = 1.0f;
	float dayAccumulator = 0.0f;

	void reset();
	float speedMultiplier() const;
	const char *speedLabel() const;

	void togglePause();
	void setPaused(bool state);
	void speedUp();
	void speedDown();

	// Advance simulation clock using real elapsed frame time (seconds)
	ClockTickResult advance(float dtSeconds);

	// Jump directly to day 1 of the next month (e.g. 'k' hotkey)
	ClockTickResult skipMonth();
};
