/**
 * @file HgaAgc.h
 * @brief Lépcsős automatikus erősítésszabályozás (AGC) az U1D fokozaton.
 *
 * Az U1D neminvertáló erősítő negatív bemenetét C13-on át három ellenállás köti
 * a D2 (R14 = 47 kΩ), D3 (R15 = 22 kΩ) és D8 (R18 = 10 kΩ) lábra. Egy láb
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

/**
 * @brief Lépcsős AGC: az ADC-szint alapján választ erősítési fokozatot.
 *
 * A fokozat bitjei: 0 = D2 (47 kΩ), 1 = D3 (22 kΩ), 2 = D8 (10 kΩ).
 * A nagyobb index nagyobb erősítést jelent (0 = egységnyi erősítés).
 */
class HgaAgc {
  public:
    // A legnagyobb erősítést adó fokozat (mindhárom ág bekapcsolva).
    static constexpr uint8_t MAX_GAIN_INDEX = 7;

    /**
     * @brief Beállítja a hardveres erősítési fokozatot.
     * @param index Az erősítési fokozat (0–7).
     */
    static void applyGain(uint8_t index) {
        const uint8_t portDMask = _BV(PD2) | _BV(PD3);
        const uint8_t portBMask = _BV(PB0);

        // A kimeneti latch mindig alacsony marad, a ki- és bekapcsolást csak az irányregiszter végzi.
        PORTD &= static_cast<uint8_t>(~portDMask);
        PORTB &= static_cast<uint8_t>(~portBMask);

        uint8_t outputsD = 0;
        if (index & 1) {
            outputsD |= _BV(PD2);
        }
        if (index & 2) {
            outputsD |= _BV(PD3);
        }
        uint8_t outputsB = (index & 4) ? _BV(PB0) : 0;

        ATOMIC_BLOCK(ATOMIC_RESTORESTATE) {
            DDRD = static_cast<uint8_t>((DDRD & ~portDMask) | outputsD);
            DDRB = static_cast<uint8_t>((DDRB & ~portBMask) | outputsB);
        }
    }

    /**
     * @brief Nyilvántartja a kivezérelt (szélső értékű) ADC-mintákat.
     * @param sample Az ADC 8 bites mintája.
     */
    void noteSample(uint8_t sample) {
        if ((sample <= CLIP_LOW || sample >= CLIP_HIGH) && clipCount_ < 255) {
            ++clipCount_;
        }
    }

    /**
     * @brief Jelzi, hogy a dekóder érvényes időtáviratot fogadott.
     * @param now A rendszeridő milliszekundumban.
     */
    void noteValidFrame(uint32_t now) {
        if (hasValidFrame_ && static_cast<uint32_t>(now - lastValidFrameMs_) < FRAME_DEDUPE_MS) {
            return;
        }
        hasValidFrame_ = true;
        lastValidFrameMs_ = now;

        if (trialActive_) {
            if (++trialValidFrames_ >= TRIAL_VALID_FRAMES) {
                trialActive_ = false;
                knownGoodGain_ = index_;
                stableValidFrames_ = 0;
                probeCooldown_ = false;
            }
            return;
        }

        if (!knownGoodValid_ || knownGoodGain_ != index_) {
            knownGoodGain_ = index_;
            knownGoodValid_ = true;
            stableValidFrames_ = 0;
        }
        if (stableValidFrames_ < TRIAL_VALID_FRAMES) {
            ++stableValidFrames_;
        }
        if (stableValidFrames_ >= TRIAL_VALID_FRAMES && index_ > 0 && (!probeCooldown_ ||
                           static_cast<uint32_t>(now - probeFailedMs_) >= PROBE_RETRY_MS)) {
            probeRequested_ = true;
        }
    }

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
    bool update(uint32_t tonePower, uint32_t now) {
        uint8_t clips = clipCount_;
        clipCount_ = 0;

        if (trialActive_ && static_cast<uint32_t>(now - trialStartedMs_) >= TRIAL_TIMEOUT_MS &&
            clips < CLIP_LIMIT) {
            trialActive_ = false;
            probeRequested_ = false;
            probeCooldown_ = true;
            probeFailedMs_ = now;
            stableValidFrames_ = 0;
            lastValidFrameMs_ = now;
            return restoreKnownGoodGain();
        }

        // Váltás után kivárjuk a tranziens lecsengését; közben a mérések érvénytelenek.
        if (holdoff_ > 0) {
            --holdoff_;
            return false;
        }

        if (probeRequested_ && !trialActive_ && index_ > 0) {
            probeRequested_ = false;
            return decreaseGain(now);
        }

        // Az első érvényes mérés beállítja az átlagot, utána exponenciális átlagolás következik.
        if (!averageValid_) {
            average_ = static_cast<int32_t>(tonePower);
            averageValid_ = true;
        } else {
            average_ += (static_cast<int32_t>(tonePower) - average_) / AVERAGE_DIVISOR;
        }

        // Gyors támadás: túlvezérlés esetén azonnal csökkentjük az erősítést.
        if (clips >= CLIP_LIMIT) {
            loudTicks_ = 0;
            quietTicks_ = 0;
            return decreaseGain(now);
        }

        if (average_ > HGA_AGC_HIGH_ENERGY) {
            ++loudTicks_;
            quietTicks_ = 0;
        } else if (average_ < HGA_AGC_LOW_ENERGY && !knownGoodValid_) {
            ++quietTicks_;
            loudTicks_ = 0;
        } else {
            loudTicks_ = 0;
            quietTicks_ = 0;
        }

        // A csökkentés gyorsabb (0,6 s), a növelés lassabb (2 s).
        if (loudTicks_ >= LOUD_TICKS && index_ > 0) {
            return decreaseGain(now);
        }
        if (quietTicks_ >= QUIET_TICKS && index_ < MAX_GAIN_INDEX) {
            if (knownGoodValid_) {
                quietTicks_ = 0;
                return false;
            }
            return step(+1);
        }

        if (knownGoodValid_ && !trialActive_ &&
            static_cast<uint32_t>(now - lastValidFrameMs_) >= FRAME_LOSS_TIMEOUT_MS) {
            lastValidFrameMs_ = now;
            stableValidFrames_ = 0;
            if (index_ < MAX_GAIN_INDEX) {
                knownGoodGain_ = static_cast<uint8_t>(index_ + 1);
                return step(+1);
            }
        }
        return false;
    }

    /** @brief Az aktuális erősítési fokozat (0–7). */
    uint8_t gainIndex() const { return index_; }

    /** @brief A simított AC-energia a diagnosztikához. */
    uint32_t averageEnergy() const { return average_ > 0 ? static_cast<uint32_t>(average_) : 0; }

  private:
    /**
     * @brief Egy fokozatnyit változtat az erősítésen.
     * @param delta +1 vagy -1.
     * @return Mindig igaz.
     */
    bool step(int8_t delta) {
        index_ = static_cast<uint8_t>(index_ + delta);
        applyGain(index_);
        holdoff_ = HOLDOFF_TICKS;
        loudTicks_ = 0;
        quietTicks_ = 0;
        averageValid_ = false;
        return true;
    }

    bool decreaseGain(uint32_t now) {
        if (index_ == 0 || !step(-1)) {
            return false;
        }
        if (knownGoodValid_ && index_ < knownGoodGain_) {
            trialActive_ = true;
            trialStartedMs_ = now;
            trialValidFrames_ = 0;
            stableValidFrames_ = 0;
        }
        return true;
    }

    bool restoreKnownGoodGain() {
        if (!knownGoodValid_ || index_ == knownGoodGain_) {
            return false;
        }
        index_ = knownGoodGain_;
        applyGain(index_);
        holdoff_ = HOLDOFF_TICKS;
        loudTicks_ = 0;
        quietTicks_ = 0;
        averageValid_ = false;
        return true;
    }

    // Az ADC közepe kb. 123 (Vref ≈ 2,4 V), ezért a szélső mintákat így értelmezzük kivezérlésnek.
    static constexpr uint8_t CLIP_LOW = 3;
    static constexpr uint8_t CLIP_HIGH = 252;
    // Ennyi szélső minta egy 10 ms-os időközben már túlvezérlés.
    static constexpr uint8_t CLIP_LIMIT = 2;
    // Váltás utáni várakozás 10 ms-os lépésekben (240 ms).
    static constexpr uint8_t HOLDOFF_TICKS = 24;
    // A csökkentéshez (0,6 s), illetve a növeléshez (2 s) szükséges egymás utáni mérések száma.
    static constexpr uint8_t LOUD_TICKS = 60;
    static constexpr uint8_t QUIET_TICKS = 200;
    // Az exponenciális átlagolás osztója (kb. 0,3 s időállandó).
    static constexpr int8_t AVERAGE_DIVISOR = 32;
    static constexpr uint8_t TRIAL_VALID_FRAMES = 2;
    static constexpr uint16_t FRAME_DEDUPE_MS = 500;
    static constexpr uint32_t TRIAL_TIMEOUT_MS = 30000UL;
    static constexpr uint32_t FRAME_LOSS_TIMEOUT_MS = 30000UL;
    static constexpr uint32_t PROBE_RETRY_MS = 300000UL;

    uint8_t index_ = MAX_GAIN_INDEX; // Induláskor a maximális erősítés van beállítva.
    uint8_t clipCount_ = 0;
    uint8_t holdoff_ = 0;
    uint8_t loudTicks_ = 0;
    uint8_t quietTicks_ = 0;
    bool averageValid_ = false;
    int32_t average_ = 0;
    bool hasValidFrame_ = false;
    bool knownGoodValid_ = false;
    bool trialActive_ = false;
    bool probeRequested_ = false;
    bool probeCooldown_ = false;
    uint8_t knownGoodGain_ = MAX_GAIN_INDEX;
    uint8_t trialValidFrames_ = 0;
    uint8_t stableValidFrames_ = 0;
    uint32_t lastValidFrameMs_ = 0;
    uint32_t trialStartedMs_ = 0;
    uint32_t probeFailedMs_ = 0;
};
