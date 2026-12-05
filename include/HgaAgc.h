/**
 * @file HgaAgc.h
 * @brief Lépcsős automatikus erősítésszabályozás (AGC) az U1D fokozaton.
 *
 * Az U1D neminvertáló erősítő negatív bemenetét C11-en át három ellenállás köti
 * a D2 (47 kΩ), D3 (22 kΩ) és D4 (10 kΩ) lábra. Egy láb
 * OUTPUT LOW állásban a földre húzza az ágat (erősítés nő), INPUT állásban
 * (nagy impedancia) lekapcsolja azt. A lábat soha nem hajtjuk HIGH szintre.
 *
 * A szabályozás az érvényes időtáviratokat is figyeli: stabil vétel után
 * fokozatonként kisebb erősítést próbál, és sikertelen próbánál visszaáll
 * az utolsó igazolt fokozatra.
 */
#pragma once

#include <Arduino.h>
#include <stdint.h>
#include <util/atomic.h>

#include "defines.h"

// Az AGC lábai a Nano PORTD regiszterének bitjei; más PORT használatához a portkezelést is módosítani kell.
#define HGA_AGC_GAIN_BIT_0 PD2 // A fokozat 0. bitje: D2, 47 kΩ
#define HGA_AGC_GAIN_BIT_1 PD3 // A fokozat 1. bitje: D3, 22 kΩ
#define HGA_AGC_GAIN_BIT_2 PD4 // A fokozat 2. bitje: D4, 10 kΩ
#define HGA_AGC_PORT_D_MASK (_BV(HGA_AGC_GAIN_BIT_0) | _BV(HGA_AGC_GAIN_BIT_1) | _BV(HGA_AGC_GAIN_BIT_2))

// A legnagyobb erősítést adó fokozat (mindhárom ág bekapcsolva).
#define HGA_AGC_MAX_GAIN_INDEX 7
// Az ADC közepe kb. 123 (Vref ≈ 2,4 V), ezért a szélső mintákat így értelmezzük kivezérlésnek.
#define HGA_AGC_CLIP_LOW 3
#define HGA_AGC_CLIP_HIGH 252
// Ennyi szélső minta egy 10 ms-os időközben már túlvezérlés.
#define HGA_AGC_CLIP_LIMIT 2
// Váltás utáni várakozás 10 ms-os lépésekben (240 ms).
#define HGA_AGC_HOLDOFF_TICKS 24
// A csökkentéshez (0,6 s), illetve a növeléshez (2 s) szükséges egymás utáni mérések száma.
#define HGA_AGC_LOUD_TICKS 60
#define HGA_AGC_QUIET_TICKS 200
// Az exponenciális átlagolás osztója (kb. 0,3 s időállandó).
#define HGA_AGC_AVERAGE_DIVISOR 32
#define HGA_AGC_TRIAL_VALID_FRAMES 2
#define HGA_AGC_FRAME_DEDUPE_MS 500U
#define HGA_AGC_TRIAL_TIMEOUT_MS 30000UL
#define HGA_AGC_FRAME_LOSS_TIMEOUT_MS 30000UL
#define HGA_AGC_PROBE_RETRY_MS 300000UL
/**
 * @brief Lépcsős AGC: az ADC-szint alapján választ erősítési fokozatot.
 *
 * A fokozat bitjei: 0 = D2 (47 kΩ), 1 = D3 (22 kΩ), 2 = D4 (10 kΩ).
 * A nagyobb index nagyobb erősítést jelent (0 = mindhárom ág kikapcsolva).
 */
class HgaAgc {

  public:
    /**
     * @brief Beállítja a hardveres erősítési fokozatot.
     * @param index Az erősítési fokozat (0–7).
     */
    static void applyGain(uint8_t index);

    /**
     * @brief Nyilvántartja a kivezérelt (szélső értékű) ADC-mintákat.
     * @param sample Az ADC 8 bites mintája.
     */
    void noteSample(uint8_t sample) {
        if ((sample <= HGA_AGC_CLIP_LOW || sample >= HGA_AGC_CLIP_HIGH) && clipCount_ < 255) {
            ++clipCount_;
        }
    }

    /**
     * @brief Jelzi, hogy a dekóder érvényes időtáviratot fogadott.
     * @param now A rendszeridő milliszekundumban.
     */
    void noteValidFrame(uint32_t now);

    /**
     * @brief Az AGC léptetése egy 10 ms-os mérés alapján.
     *
     * A szabályozott mennyiség a célhang (a két FSK-frekvencia közül az erősebb)
     * teljesítménye, nem a teljes váltakozó energia: a mért zajszint nagyrészt
     * nem függ az U1D erősítésétől, ezért a teljes energia nem követi a jelet.
     *
     * @param tonePower A célhang teljesítménye a 40 mintás ablak négyzetösszegének egységében.
     * @param now A rendszeridő milliszekundumban.
     * @return Igaz, ha az erősítési fokozat megváltozott.
     */
    bool update(uint32_t tonePower, uint32_t now);

    /**
     * @brief Az aktuális erősítési fokozat (0–7).
     */
    uint8_t gainIndex() const { return index_; }

    /**
     * @brief A simított AC-energia a diagnosztikához.
     */
    uint32_t averageEnergy() const { return average_ > 0 ? average_ : 0; }

  private:
    /**
     * @brief Egy fokozatnyit változtat az erősítésen.
     * @param delta +1 vagy -1.
     * @return Mindig igaz.
     */
    bool step(int8_t delta);

    /**
     * @brief Csökkenti az erősítést, ha szükséges.
     * @param now Az aktuális idő milliszekundumban.
     * @return Igaz, ha az erősítés csökkentve lett, hamis egyébként.
     */
    bool decreaseGain(uint32_t now);

    /**
     * @brief Visszaállítja a korábban ismert jó erősítést.
     * @return Igaz, ha az erősítés vissza lett állítva, hamis egyébként.
     */
    bool restoreKnownGoodGain();

    uint8_t index_ = HGA_AGC_MAX_GAIN_INDEX;         // Induláskor a maximális erősítés van beállítva.
    uint8_t clipCount_ = 0;                          // A klippek (túlvezérlések) számlálója.
    uint8_t holdoff_ = 0;                            // A holdoff idő számlálója.
    uint8_t loudTicks_ = 0;                          // A hangos minták számlálója.
    uint8_t quietTicks_ = 0;                         // A csendes minták számlálója.
    bool averageValid_ = false;                      // Az átlag érvényességét jelző flag.
    int32_t average_ = 0;                            // A simított AC-energia.
    bool hasValidFrame_ = false;                     // Van érvényes keret.
    bool knownGoodValid_ = false;                    // A korábban ismert jó erősítés érvényessége.
    bool trialActive_ = false;                       // Próbafokozat aktív.
    bool probeRequested_ = false;                    // Próba kérése.
    bool probeCooldown_ = false;                     // Próba hűtési idő.
    uint8_t knownGoodGain_ = HGA_AGC_MAX_GAIN_INDEX; // A korábban ismert jó erősítés.
    uint8_t trialValidFrames_ = 0;                   // A próbafokozat érvényes kereteinek száma.
    uint8_t stableValidFrames_ = 0;                  // A stabil érvényes keretek száma.
    uint32_t lastValidFrameMs_ = 0;                  // Az utolsó érvényes keret ideje milliszekundumban.
    uint32_t trialStartedMs_ = 0;                    // A próbafokozat kezdete milliszekundumban.
    uint32_t probeFailedMs_ = 0;                     // Az utolsó sikertelen próba ideje milliszekundumban.
};
