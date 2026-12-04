#pragma once
/**
 * @file HgaAutoTuner.h
 * @brief Az automatikus Goertzel hangolás kezelése
 */

#include <stdint.h>

#include "HgaGoertzel.h"
#include "defines.h"

class HgaAutoTuner {
  public:
    /**
     * @brief Konstruktor
     */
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

    /**
     * @brief Megerősíti az aktuális hangolást
     */
    void confirm() {
        confirmed_ = true;
        resetScan();
    }

    /**
     * @brief Visszaállítja a keresési állapotot és az aktuális legjobb frekvenciát
     */
    void resetScan() {
        tick_ = 0;
        index_ = 0;
        bestScore_ = 0;
        bestFrequency_ = 0;
        previousFrequency_ = 0;
    }

    /**
     * @brief Feldolgozza a Goertzel eredményét és frissíti az automatikus hangolás állapotát
     * @param goertzel A Goertzel objektum, amely az aktuális frekvencia komponenseket tartalmazza
     * @param now Az aktuális idő milliszekundumban
     * @param haveTime Jelzi, hogy van-e rendelkezésre álló idő
     * @param lastFrameMs Az utolsó keret ideje milliszekundumban
     * @return Igaz, ha az automatikus hangolás állapota megváltozott, hamis egyébként
     */
    bool push(const HgaGoertzel &goertzel, uint32_t now, bool haveTime, uint32_t lastFrameMs) {

        // Ellenőrizzük, hogy az automatikus hangolás keresési állapotban van-e
        if (!searching(now, haveTime, lastFrameMs)) {
            return false;
        }

        // Ellenőrizzük, hogy elég tick telt-e el a következő méréshez
        if (++tick_ < 33) {
            return false;
        }
        tick_ = 0;

        uint32_t ac;
        // Számoljuk az aktuális frekvencia energiáját és az AC komponenst
        int32_t energy = goertzel.probe(coefficients_[index_]);

        // Ellenőrizzük, hogy van-e AC energia és az energia elég nagy
        if (goertzel.acEnergy(ac) && energy >= 200 && ac > 0) {
            uint32_t score = static_cast<uint32_t>(energy) / ((ac >> 7) + 1U);
            if (score > bestScore_) {
                bestScore_ = score;
                bestFrequency_ = minFrequency + index_ * frequencyStep;
            }
        }
        // Ellenőrizzük, hogy az összes bin feldolgozása megtörtént-e
        if (++index_ < binCount) {
            return false;
        }

        // Feldolgoztuk az összes bin-t, most meghatározzuk a csúcsot és frissítjük az állapotot
        uint16_t peak = bestScore_ >= HGA_AUTO_TUNE_SCORE_THRESHOLD ? bestFrequency_ : 0;
        index_ = 0;
        bestScore_ = 0;
        bestFrequency_ = 0;

        // Ha nincs csúcs, nem tudunk továbblépni
        if (peak == 0) {
            previousFrequency_ = 0;
            return false;
        }

        // Ellenőrizzük, hogy az előző frekvencia érvényes-e és a csúcs túl messze van-e az előzőtől
        if (previousFrequency_ == 0 || distance(peak, previousFrequency_) > 100) {
            previousFrequency_ = peak;
            return false;
        }

        uint16_t anchor = (peak + previousFrequency_) / 2;
        previousFrequency_ = 0;
        // Ellenőrizzük, hogy az új horgony túl közel van-e az előzőhöz
        if (lastAnchor_ != 0 && distance(anchor, lastAnchor_) <= 100) {
            tryIdleHigh_ = !tryIdleHigh_;
        } else {
            tryIdleHigh_ = false;
        }
        lastAnchor_ = anchor;
        lastAttemptMs_ = now;
        attempted_ = true;
        // Számoljuk ki az új alacsony frekvenciát az aktuális horgony alapján
        uint16_t newLow = tryIdleHigh_ ? anchor - 340 : anchor;
        // Ellenőrizzük, hogy az új alacsony frekvencia túl közel van-e a jelenlegihez
        if (distance(newLow, lowFrequency_) <= 25) {
            return false;
        }
        lowFrequency_ = newLow;
        confirmed_ = false;
        return true;
    }

  private:
    /**
     * @brief Kiszámítja két frekvencia közötti távolságot
     * @param a Az első frekvencia
     * @param b A második frekvencia
     * @return A két frekvencia közötti abszolút különbség
     */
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
