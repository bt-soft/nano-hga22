#pragma once
/**
 * @file HgaAutoTuner.h
 * @brief Az automatikus Goertzel hangolás kezelése
 */

#include <stdint.h>

#include "HgaGoertzel.h"
#include "defines.h"

#define HGA_TUNER_MIN_FREQUENCY (static_cast<uint16_t>(1200))
#define HGA_TUNER_FREQUENCY_STEP (static_cast<uint16_t>(50))
#define HGA_TUNER_BIN_COUNT (static_cast<uint8_t>(37))
#define HGA_TUNER_SWEEP_COUNT (static_cast<uint8_t>(4)) // Ennyi teljes pásztázás minimumát vesszük
#define HGA_TUNER_TRIAL_TIMEOUT_MS 30000UL

class HgaAutoTuner {
  public:
    /**
     * @brief Konstruktor
     */
    HgaAutoTuner() {}

    /** @brief Visszaadja az aktuális alsó frekvenciát Hz-ben. */
    uint16_t lowFrequency() const { return lowFrequency_; }
    /** @brief Jelzi, hogy történt-e már hangolási kísérlet. */
    bool attempted() const { return attempted_; }
    /** @brief Jelzi, hogy az aktuális hangolás igazolt-e. */
    bool confirmed() const { return confirmed_; }

    /**
     * @brief Jelzi, hogy a hangoló jelenleg kereshet-e.
     * @param now Az aktuális idő milliszekundumban.
     * @param haveTime Van-e érvényes időadat.
     * @param lastFrameMs Az utolsó időtávirat időpontja milliszekundumban.
     * @return Igaz, ha a keresés engedélyezett.
     */
    bool searching(uint32_t now, bool haveTime, uint32_t lastFrameMs) const;

    /**
     * @brief Betölti és rögzíti a korábban igazolt hangolást.
     * @param lowFrequency Az alsó frekvencia Hz-ben.
     */
    void loadCalibration(uint16_t lowFrequency);

    /**
     * @brief Megerősíti az aktuális hangolást
     */
    void confirm();

    /**
     * @brief Visszaállítja a keresési állapotot és az aktuális legjobb frekvenciát
     */
    void resetScan();

    /**
     * @brief Feldolgozza a Goertzel eredményét és frissíti az automatikus hangolás állapotát
     * @param goertzel A Goertzel objektum, amely az aktuális frekvencia komponenseket tartalmazza
     * @param now Az aktuális idő milliszekundumban
     * @param haveTime Jelzi, hogy van-e rendelkezésre álló idő
     * @param lastFrameMs Az utolsó keret ideje milliszekundumban
     * @return Igaz, ha az automatikus hangolás állapota megváltozott, hamis egyébként
     */
    bool push(const HgaGoertzel &goertzel, uint32_t now, bool haveTime, uint32_t lastFrameMs);

  private:
    /**
     * @brief Kiszámítja két frekvencia közötti távolságot
     * @param a Az első frekvencia
     * @param b A második frekvencia
     * @return A két frekvencia közötti abszolút különbség
     */
    static uint16_t distance(uint16_t a, uint16_t b) { return a > b ? a - b : b - a; }

    uint16_t minScore_[HGA_TUNER_BIN_COUNT] = {};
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
