#include "sim/sim_clock.h"

#include <algorithm>

void SimClock::reset() {
	day = 1;
	month = 1;
	year = 1;
	totalMonths = 1;
	paused = false;
	speed = SimSpeed::Normal;
	dayAccumulator = 0.0f;
}

float SimClock::speedMultiplier() const {
	if (paused)
		return 0.0f;
	switch (speed) {
		case SimSpeed::Normal:
			return 1.0f;
		case SimSpeed::Fast:
			return 2.0f;
		case SimSpeed::VeryFast:
			return 4.0f;
	}
	return 1.0f;
}

const char *SimClock::speedLabel() const {
	if (paused)
		return "PAUSED";
	switch (speed) {
		case SimSpeed::Normal:
			return "1x";
		case SimSpeed::Fast:
			return "2x";
		case SimSpeed::VeryFast:
			return "4x";
	}
	return "1x";
}

void SimClock::togglePause() {
	paused = !paused;
}

void SimClock::setPaused(bool state) {
	paused = state;
}

void SimClock::speedUp() {
	if (paused) {
		paused = false;
		return;
	}
	if (speed == SimSpeed::Normal)
		speed = SimSpeed::Fast;
	else if (speed == SimSpeed::Fast)
		speed = SimSpeed::VeryFast;
}

void SimClock::speedDown() {
	if (speed == SimSpeed::VeryFast)
		speed = SimSpeed::Fast;
	else if (speed == SimSpeed::Fast)
		speed = SimSpeed::Normal;
	else
		paused = true;
}

ClockTickResult SimClock::advance(float dtSeconds) {
	ClockTickResult result;
	if (paused || dtSeconds <= 0.0f)
		return result;

	float clampedDt = std::min(dtSeconds, kMaxFrameDtSec);
	dayAccumulator += clampedDt * baseDaysPerSecond * speedMultiplier();

	while (dayAccumulator >= 1.0f) {
		dayAccumulator -= 1.0f;
		day++;
		result.daysAdvanced++;
		if (day > kDaysPerMonth) {
			day = 1;
			month++;
			totalMonths++;
			result.monthsAdvanced++;
			if (month > kMonthsPerYear) {
				month = 1;
				year++;
			}
		}
	}

	return result;
}

ClockTickResult SimClock::skipMonth() {
	ClockTickResult result;
	day = 1;
	month++;
	totalMonths++;
	dayAccumulator = 0.0f;
	result.daysAdvanced = 1;
	result.monthsAdvanced = 1;
	if (month > kMonthsPerYear) {
		month = 1;
		year++;
	}
	return result;
}
