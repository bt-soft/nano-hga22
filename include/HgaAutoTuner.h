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
    HgaAutoTuner() {}

    uint16_t lowFrequency() const { return lowFrequency_; }
    bool attempted() const { return attempted_; }
    bool confirmed() const { return confirmed_; }
    bool searching(uint32_t now, bool haveTime, uint32_t lastFrameMs) const {
        return !calibrationLocked_ &&
               !(haveTime && static_cast<uint32_t>(now - lastFrameMs) < 30000UL) &&
               !(!haveTime && now < 12000UL) &&
               !(attempted_ && static_cast<uint32_t>(now - lastAttemptMs_) < 15000UL);
    }

    void loadCalibration(uint16_t lowFrequency) {
        lowFrequency_ = lowFrequency;
        lastConfirmedFrequency_ = lowFrequency;
        hasConfirmedFrequency_ = true;
        confirmed_ = true;
        calibrationLocked_ = true;
        resetScan();
    }

    /**
     * @brief Megerősíti az aktuális hangolást
     */
    void confirm() {
        lastConfirmedFrequency_ = lowFrequency_;
        hasConfirmedFrequency_ = true;
        confirmed_ = true;
        calibrationLocked_ = true;
        resetScan();
    }

    /**
     * @brief Visszaállítja a keresési állapotot és az aktuális legjobb frekvenciát
     */
    void resetScan() {
        tick_ = 0;
        index_ = 0;
        sweep_ = 0;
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

        // A kipróbált pár csak akkor maradjon aktív, ha 30 másodpercen belül igazolódik.
        if (!confirmed_ && attempted_ && lowFrequency_ != lastConfirmedFrequency_ &&
            static_cast<uint32_t>(now - lastAttemptMs_) >= trialTimeoutMs) {
            lowFrequency_ = lastConfirmedFrequency_;
            confirmed_ = hasConfirmedFrequency_;
            lastAttemptMs_ = now;
            resetScan();
            return true;
        }

        // Ellenőrizzük, hogy az automatikus hangolás keresési állapotban van-e
        if (!searching(now, haveTime, lastFrameMs)) {
            return false;
        }

        // Ritkább pásztázással a mintavételi feldolgozásnak maradjon elég ideje.
        if (++tick_ < 33) {
            return false;
        }
        tick_ = 0;

        // A bin pontszáma: a hang részaránya az ablak teljes váltakozó energiájában
        uint16_t score = 0;
        uint32_t ac;
        if (coefficientIndex_ != index_) {
            coefficientIndex_ = index_;
            probeCoefficient_ = HgaGoertzel::coefficient(minFrequency + index_ * frequencyStep);
        }
        int32_t energy = goertzel.probe(probeCoefficient_);
        if (goertzel.acEnergy(ac) && energy >= 200 && ac > 0) {
            uint32_t value = static_cast<uint32_t>(energy) / ((ac >> 7) + 1U);
            score = value > 65535UL ? 65535 : static_cast<uint16_t>(value);
        }

        // A binenkénti minimumot tartjuk meg: csak a folyamatosan jelen lévő (nyugalmi) hang marad magas,
        // a csak időnként megszólaló felső hang minimuma alacsony lesz.
        if (sweep_ == 0 || score < minScore_[index_]) {
            minScore_[index_] = score;
        }

        // Ellenőrizzük, hogy az összes bin feldolgozása megtörtént-e
        if (++index_ < binCount) {
            return false;
        }
        index_ = 0;
        if (++sweep_ < sweepCount) {
            return false;
        }
        sweep_ = 0;

        // A legstabilabb csúcs megkeresése
        uint8_t peak = 0;
        for (uint8_t i = 1; i < binCount; ++i) {
            if (minScore_[i] > minScore_[peak]) {
                peak = i;
            }
        }
        if (minScore_[peak] < HGA_AUTO_TUNE_SCORE_THRESHOLD) {
            return false;
        }

        // Parabolikus interpoláció a két szomszédos bin alapján (csak belső csúcsnál)
        int16_t offset = 0;
        if (peak > 0 && peak + 1 < binCount) {
            int32_t left = minScore_[peak - 1];
            int32_t center = minScore_[peak];
            int32_t right = minScore_[peak + 1];
            int32_t denominator = left - 2 * center + right;
            if (denominator < 0) {
                offset = static_cast<int16_t>(25 * (left - right) / denominator);
                if (offset > 25) {
                    offset = 25;
                } else if (offset < -25) {
                    offset = -25;
                }
            }
        }

        // A nyugalmi hang az alsó frekvencia, a felső hang ebből adódik (alsó + 340 Hz)
        uint16_t newLow = minFrequency + peak * frequencyStep + offset;
        lastAttemptMs_ = now;
        attempted_ = true;

        // Ha a hangolás alig változna, nem állítjuk újra a szűrőket
        if (distance(newLow, lowFrequency_) <= 10) {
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
    static const uint8_t sweepCount = 4; // Ennyi teljes pásztázás minimumát vesszük
    static const uint32_t trialTimeoutMs = 30000UL;
    uint16_t minScore_[binCount] = {};
    uint32_t lastAttemptMs_ = 0;
    int16_t probeCoefficient_ = 0;
    uint16_t lowFrequency_ = 1900;
    uint16_t lastConfirmedFrequency_ = 1900;
    uint8_t tick_ = 0;
    uint8_t index_ = 0;
    uint8_t coefficientIndex_ = 255;
    uint8_t sweep_ = 0;
    bool attempted_ = false;
    bool hasConfirmedFrequency_ = false;
    bool confirmed_ = false;
    bool calibrationLocked_ = false;
};
