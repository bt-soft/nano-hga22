/**
 * @file HgaAgc.cpp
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

#include "HgaAgc.h"

/**
 * @brief Beállítja a hardveres erősítési fokozatot.
 * @param index Az erősítési fokozat (0–7).
 */
void HgaAgc::applyGain(uint8_t index) {

    // Az erősítési fokozat kimeneteinek előkészítése a DDR regiszterben.
    uint8_t outputsD = 0;
    if (index & 1) {
        outputsD |= _BV(HGA_AGC_GAIN_BIT_0); // A 0. erősítési bit kimenetének engedélyezése
    }
    if (index & 2) {
        outputsD |= _BV(HGA_AGC_GAIN_BIT_1); // Az 1. erősítési bit kimenetének engedélyezése
    }
    if (index & 4) {
        outputsD |= _BV(HGA_AGC_GAIN_BIT_2); // A 2. erősítési bit kimenetének engedélyezése
    }

    // A kimeneti latch mindig alacsony marad, a ki- és bekapcsolást csak az irányregiszter végzi.
    // A portregiszterek frissítése atomi blokkon belül történik, hogy elkerüljük a versenyhelyzeteket.
    ATOMIC_BLOCK(ATOMIC_RESTORESTATE) {
        PORTD &= ~HGA_AGC_PORT_D_MASK;                  // Kimeneti latch alacsony
        DDRD = (DDRD & ~HGA_AGC_PORT_D_MASK) | outputsD; // Frissítjük a DDRD regisztert az új kimenetekkel
    }
}

/**
 * @brief Jelzi, hogy a dekóder érvényes időtáviratot fogadott.
 * @param now A rendszeridő milliszekundumban.
 */
void HgaAgc::noteValidFrame(uint32_t now) {
    if (hasValidFrame_ && now - lastValidFrameMs_ < HGA_AGC_FRAME_DEDUPE_MS) {
        return;
    }
    hasValidFrame_ = true;
    lastValidFrameMs_ = now;

    // Ha van érvényes keret, növeljük az érvényes keretek számlálóját.
    if (trialActive_) {
        if (++trialValidFrames_ >= HGA_AGC_TRIAL_VALID_FRAMES) {
            trialActive_ = false;
            knownGoodGain_ = index_;
            stableValidFrames_ = 0;
            probeCooldown_ = false;
        }
        return;
    }

    // Ha nincs ismert jó erősítés, akkor az aktuális fokozatot tekintjük ismert jónak.
    if (!knownGoodValid_ || knownGoodGain_ != index_) {
        knownGoodGain_ = index_;
        knownGoodValid_ = true;
        stableValidFrames_ = 0;
    }

    // Ha az ismert jó erősítés már stabil, akkor nem kell növelni a próbafokozatot.
    if (stableValidFrames_ < HGA_AGC_TRIAL_VALID_FRAMES) {
        ++stableValidFrames_;
    }

    // Próba kérése esetén ellenőrizzük, hogy a próbafokozat indítható-e.
    if (stableValidFrames_ >= HGA_AGC_TRIAL_VALID_FRAMES && index_ > 0 && (!probeCooldown_ || now - probeFailedMs_ >= HGA_AGC_PROBE_RETRY_MS)) {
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
bool HgaAgc::update(uint32_t tonePower, uint32_t now) {
    uint8_t clips = clipCount_;
    clipCount_ = 0;

    // Próbafokozat időtúllépésének kezelése: ha a próbafokozat túl sokáig aktív volt és nem volt túlvezérlés, visszaállítjuk a korábban ismert jó erősítést.
    if (trialActive_ && now - trialStartedMs_ >= HGA_AGC_TRIAL_TIMEOUT_MS && clips < HGA_AGC_CLIP_LIMIT) {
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

    // Próba kérése esetén indítjuk a próbafokozatot.
    if (probeRequested_ && !trialActive_ && index_ > 0) {
        probeRequested_ = false;
        return decreaseGain(now);
    }

    // Az első érvényes mérés beállítja az átlagot, utána exponenciális átlagolás következik.
    if (!averageValid_) {
        average_ = tonePower;
        averageValid_ = true;
    } else {
        average_ += (static_cast<int32_t>(tonePower) - average_) / HGA_AGC_AVERAGE_DIVISOR;
    }

    // Gyors reakció: túlvezérlés esetén azonnal csökkentjük az erősítést.
    // Ha egy kb. 10 ms-os időszakban legalább kettő van, az AGC lehetőség szerint csökkenti az erősítést.
    if (clips >= HGA_AGC_CLIP_LIMIT) {
        loudTicks_ = 0;
        quietTicks_ = 0;
        return decreaseGain(now);
    }

    // A célhang teljesítményének figyelése: hangos és csendes minták számlálása.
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
    if (loudTicks_ >= HGA_AGC_LOUD_TICKS && index_ > 0) {
        return decreaseGain(now);
    }

    // A csendes minták esetén növelhetjük az erősítést, ha nincs ismert jó fokozat.
    if (quietTicks_ >= HGA_AGC_QUIET_TICKS && index_ < HGA_AGC_MAX_GAIN_INDEX) {
        if (knownGoodValid_) {
            quietTicks_ = 0;
            return false;
        }
        return step(+1);
    }

    // Ha az ismert jó erősítés elveszett, és a keretvesztés időtúllépés történt, próbáljuk növelni az erősítést.
    if (knownGoodValid_ && !trialActive_ && now - lastValidFrameMs_ >= HGA_AGC_FRAME_LOSS_TIMEOUT_MS) {
        lastValidFrameMs_ = now;
        stableValidFrames_ = 0;

        if (index_ < HGA_AGC_MAX_GAIN_INDEX) {
            knownGoodGain_ = index_ + 1;
            return step(+1);
        }
    }
    return false;
}

/**
 * @brief Egy fokozatnyit változtat az erősítésen.
 * @param delta +1 vagy -1.
 * @return Mindig igaz.
 */
bool HgaAgc::step(int8_t delta) {
    index_ = index_ + delta;
    applyGain(index_);
    holdoff_ = HGA_AGC_HOLDOFF_TICKS;
    loudTicks_ = 0;
    quietTicks_ = 0;
    averageValid_ = false;
    return true;
}

/**
 * @brief Csökkenti az erősítést, ha szükséges.
 * @param now Az aktuális idő milliszekundumban.
 * @return Igaz, ha az erősítés csökkentve lett, hamis egyébként.
 */
bool HgaAgc::decreaseGain(uint32_t now) {
    if (index_ == 0 || !step(-1)) {
        return false;
    }

    // Ha a próbafokozat aktív volt, de nem sikerült, akkor leállítjuk a próbát.
    if (knownGoodValid_ && index_ < knownGoodGain_) {
        trialActive_ = true;
        trialStartedMs_ = now;
        trialValidFrames_ = 0;
        stableValidFrames_ = 0;
    }
    return true;
}

/**
 * @brief Visszaállítja a korábban ismert jó erősítést.
 * @return Igaz, ha az erősítés vissza lett állítva, hamis egyébként.
 */
bool HgaAgc::restoreKnownGoodGain() {

    // Ha nincs ismert jó erősítés, vagy már a kívánt fokozat van beállítva, nem kell visszaállítani.
    if (!knownGoodValid_ || index_ == knownGoodGain_) {
        return false;
    }

    index_ = knownGoodGain_;
    applyGain(index_);
    holdoff_ = HGA_AGC_HOLDOFF_TICKS;
    loudTicks_ = 0;
    quietTicks_ = 0;
    averageValid_ = false;
    return true;
}
