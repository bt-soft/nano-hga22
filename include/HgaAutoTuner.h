#pragma once
/**
 * @file HgaAutoTuner.h
 * @brief Az automatikus Goertzel hangolás kezelése
 */

#include <stdint.h>

#include "HgaGoertzel.h"

class HgaAutoTuner {
  public:
    HgaAutoTuner() {
        for (uint8_t i = 0; i < binCount; ++i) {
            coefficients_[i] = HgaGoertzel::coefficient(minFrequency + i * frequencyStep);
        }
    }

    uint16_t lowFrequency() const { return lowFrequency_; }
    bool attempted() const { return attempted_; }
    bool confirmed() const { return confirmed_; }
    bool searching(uint32_t now, bool haveTime, uint32_t lastFrameMs) const {
        return !(haveTime && static_cast<uint32_t>(now - lastFrameMs) < 30000UL) && !(!haveTime && now < 12000UL) && !(attempted_ && static_cast<uint32_t>(now - lastAttemptMs_) < 15000UL);
    }

    void confirm() {
        confirmed_ = true;
        resetScan();
    }

    void resetScan() {
        tick_ = 0;
        index_ = 0;
        bestScore_ = 0;
        bestFrequency_ = 0;
        previousFrequency_ = 0;
    }

    bool push(const HgaGoertzel &goertzel, uint32_t now, bool haveTime, uint32_t lastFrameMs) {
        if (!searching(now, haveTime, lastFrameMs)) {
            return false;
        }
        if (++tick_ < 33) {
            return false;
        }
        tick_ = 0;

        uint32_t ac;
        int32_t energy = goertzel.probe(coefficients_[index_]);
        if (goertzel.acEnergy(ac) && energy >= 200 && ac > 0) {
            uint32_t score = static_cast<uint32_t>(energy) / ((ac >> 7) + 1U);
            if (score > bestScore_) {
                bestScore_ = score;
                bestFrequency_ = minFrequency + index_ * frequencyStep;
            }
        }
        if (++index_ < binCount) {
            return false;
        }

        uint16_t peak = bestScore_ >= 1024 ? bestFrequency_ : 0;
        index_ = 0;
        bestScore_ = 0;
        bestFrequency_ = 0;
        if (peak == 0) {
            previousFrequency_ = 0;
            return false;
        }
        if (previousFrequency_ == 0 || distance(peak, previousFrequency_) > 100) {
            previousFrequency_ = peak;
            return false;
        }

        uint16_t anchor = (peak + previousFrequency_) / 2;
        previousFrequency_ = 0;
        if (lastAnchor_ != 0 && distance(anchor, lastAnchor_) <= 100) {
            tryIdleHigh_ = !tryIdleHigh_;
        } else {
            tryIdleHigh_ = false;
        }
        lastAnchor_ = anchor;
        lastAttemptMs_ = now;
        attempted_ = true;
        uint16_t newLow = tryIdleHigh_ ? anchor - 340 : anchor;
        if (distance(newLow, lowFrequency_) <= 25) {
            return false;
        }
        lowFrequency_ = newLow;
        confirmed_ = false;
        return true;
    }

  private:
    static uint16_t distance(uint16_t a, uint16_t b) { return a > b ? a - b : b - a; }

    static const uint16_t minFrequency = 1200;
    static const uint16_t frequencyStep = 50;
    static const uint8_t binCount = 37;
    int16_t coefficients_[binCount] = {};
    uint32_t bestScore_ = 0;
    uint32_t lastAttemptMs_ = 0;
    uint16_t bestFrequency_ = 0;
    uint16_t previousFrequency_ = 0;
    uint16_t lastAnchor_ = 0;
    uint16_t lowFrequency_ = 1900;
    uint8_t tick_ = 0;
    uint8_t index_ = 0;
    bool attempted_ = false;
    bool tryIdleHigh_ = false;
    bool confirmed_ = false;
};
