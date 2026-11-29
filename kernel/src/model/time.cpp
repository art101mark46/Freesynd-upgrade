/*
 *  FreeSynd - a remake of the classic Bullfrog game "Syndicate".
 *
 *   Copyright (C) 2010, 2024-2025  Benoit Blancard <benblan@users.sourceforge.net>
 *   Copyright (C) 2011  Joey Parrish  <joey.parrish@gmail.com>
 *
 *   This program is free software: you can redistribute it and/or
 *  modify it under the terms of the GNU General Public License as 
 *  published by the Free Software Foundation, either version 3 of the
 *  License, or (at your option) any later version.
 *
 *   This program is distributed in the hope that it will be useful,
 *  but WITHOUT ANY WARRANTY; without even the implied warranty of 
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 *  See the GNU General Public License for more details.
 *
 *   You should have received a copy of the GNU General Public License
 *  along with this program. If not, see <https://www.gnu.org/licenses/>. 
 * 
 */

#include "fs-kernel/model/time.h"

#include <format>

namespace fs_knl {

const int GameTime::kDefaultHourDurationInMs = 4000;
const int GameTime::kNbHourInDay = 24;
const int GameTime::kNbDaysInYear = 365;

GameTime::GameTime() : hourDurationInMs_(kDefaultHourDurationInMs) {
    reset();
}

/*!
 * @brief 
 * @param year 
 * * @param day Must be less than 365
 * @param hour Must be less than 24
 */
void GameTime::setTime(uint32_t year, uint32_t day, uint32_t hour) {
    if (hour >= kNbHourInDay || day > kNbDaysInYear) {
        return;
    }
    currentHour_ = hour;
    currentDay_ = day ? day : 1;
    currentYear_ = year;
}

void GameTime::reset() {
    currentHour_ = 0;
    currentDay_ = 1;
    currentYear_ = 85;
    timeElapsed_ = 0;
}

/*!
 * Update the current time (hours, day, year) and return
 * the number of hours corresponding to the elapsed time in parameter
 * @param elapsed 
 * @return Elapsed time in millisecond since last call
 */
uint32_t GameTime::updateTime(uint32_t elapsed) {
    const uint64_t totalTime = uint64_t{timeElapsed_} + elapsed;
    const auto hoursInElapsed = static_cast<uint32_t>(totalTime / hourDurationInMs_);
    timeElapsed_ = static_cast<uint32_t>(totalTime % hourDurationInMs_);

    const uint32_t hours = currentHour_ + hoursInElapsed;
    currentHour_ = hours % kNbHourInDay;
    // The calendar displays days 1–365. Use a zero-based day for rollover.
    const uint32_t days = currentDay_ - 1 + hours / kNbHourInDay;
    currentDay_ = days % kNbDaysInYear + 1;
    currentYear_ += days / kNbDaysInYear;
    return hoursInElapsed;
}

void GameTime::getTimeAsStr(std::string &timeStr) {
    timeStr = std::format("{:02d}:{}:{}NC", currentHour_, currentDay_, currentYear_);
}

/*!
 * Returns the number of hours and days for the given period
 * in millisecond.
 * \param elapsed
 * \param days
 * \param hours
 */
void GameTime::getDayHourFromPeriod(uint32_t elapsed, uint32_t & days, uint32_t & hours) {
    // Total number of hours in the period
    uint32_t hour_elapsed = elapsed / hourDurationInMs_;

    days = hour_elapsed / 24;
    hours = hour_elapsed % 24;
}

/*!
 * Return the difference in number of days.
 * @param previousTime 
 * @return 0 if times are the same or if previous time is smaller
 */
uint32_t GameTime::diffInDays(const GameTime &previousTime) {
    const uint64_t current = uint64_t{currentYear_} * kNbDaysInYear + currentDay_;
    const uint64_t previous = uint64_t{previousTime.currentYear_} * kNbDaysInYear + previousTime.currentDay_;
    if (current <= previous) return 0;
    const auto days = current - previous;
    return days > UINT32_MAX ? UINT32_MAX : static_cast<uint32_t>(days);
}

};
