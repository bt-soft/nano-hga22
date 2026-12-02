/**
 * @file HgaReceiver.cpp
 * @brief A vevő és az EFR idő dekóderek kezelése.
 * (IEC 60870-5-1 FT1.2 időjel dekódolás)
 * https://infosys.beckhoff.com/english.php?content=../content/1033/ts650x_tcplc_iec60870-5-10x/11700014987.html&id=
 * https://k183.bake-neko.net/ji3bnb/pdf/teleswitch_document_004.pdf
 */
#include <Arduino.h>
#include <math.h>

#include "HgaDiagnostics.h"
#include "HgaReceiver.h"
#include "defines.h"

/**
 * @brief Visszaadja a jel erősségét (a térerőség kijelzésére).
 *
 * @return A jel erőssége 0 és 100 között.
 */
uint8_t HgaReceiver::signalStrength() const {
    if (signalEnergy_ < HGA_DECODER_ENERGY_THRESHOLD) {
        return 0;
    }

    // A Goertzel-energia a jelszint négyzetével arányos; a gyök ezért lineárisabb skálát ad.
    float strength = sqrtf(static_cast<float>(signalEnergy_)) * 0.1f;
    return strength >= 100.0f ? 100 : static_cast<uint8_t>(strength + 0.5f);
}

/**
 * @brief Visszaadja a lekevert jel becsült jel-zaj viszonyát.
 *
 * @return A becsült SNR dB-ben, -20 és +20 dB közé korlátozva.
 */
int8_t HgaReceiver::snrDb() const {
    if (!snrAvailable_ || snrSignalPower_ == 0) {
        return -20;
    }

    uint32_t noisePower = snrNoisePower_ == 0 ? 1 : snrNoisePower_;
    float ratio = static_cast<float>(snrSignalPower_) / static_cast<float>(noisePower);
    float value = 10.0f * log10f(ratio);

    if (value <= -20.0f) {
        return -20;
    }
    if (value >= 20.0f) {
        return 20;
    }
    return static_cast<int8_t>(value >= 0.0f ? value + 0.5f : value - 0.5f);
}

/**
 * @brief A célhang teljesítményét és a fennmaradó váltakozó energiát becsli.
 *
 * @param low Az alacsonyabb frekvencia Goertzel-energiája.
 * @param high A magasabb frekvencia Goertzel-energiája.
 * @param acEnergy A teljes ablak váltakozó energiája.
 */
void HgaReceiver::updateSnr(int32_t low, int32_t high, uint32_t acEnergy) {
    if (acEnergy == 0) {
        snrSignalPower_ = 0;
        snrNoisePower_ = 0;
        snrAvailable_ = false;
        return;
    }

    int32_t peak = low > high ? low : high;
    uint32_t tonePower = peak > 0 ? (static_cast<uint32_t>(peak) + 10U) / 20U : 0;
    if (tonePower > acEnergy) {
        tonePower = acEnergy;
    }
    uint32_t noisePower = acEnergy - tonePower;

    if (!snrAvailable_) {
        snrSignalPower_ = tonePower;
        snrNoisePower_ = noisePower;
        snrAvailable_ = true;
        return;
    }

    // Az új mérések súlyozott átlagolása a jel és zaj teljesítményére.
    snrSignalPower_ = (snrSignalPower_ * 31U + tonePower) / 32U;
    snrNoisePower_ = (snrNoisePower_ * 31U + noisePower) / 32U;
}

/**
 * @brief A dekóder által szolgáltatott idő eltárolása.
 *
 * @param received A kapott idő.
 * @param now Az aktuális idő milliszekundumban.
 */
void HgaReceiver::acceptTime(const HgaTime &received, uint32_t now) {
    clockTime_ = received;
    clockBaseMs_ = now - received.millisecond;
    lastFrameMs_ = now;
    haveTime_ = true;
    streamHealthy_ = true;

#if HGA_AUTO_TUNE
    // A hangolás megerősítése: mivel értelmeztünk egy időt,
    // így a hangolás is helyesnek tekinthető, megtaláltuk a megfelelő frekvenciákat.
    autoTuner_.confirm();
#endif
}

/**
 * @brief A EFR időjel dekóder meghajtása.
 *
 * @param decoder A dekódoló példánya.
 * @param bit A feldolgozandó bit.
 * @param now Az aktuális idő milliszekundumban.
 */
void HgaReceiver::feedDecoder(HgaDecoder &decoder, bool bit, uint32_t now) {

    HgaTime received;

    // A dekóder feldolgozása a kapott bit alapján.
    HgaDecodeResult result = decoder.push(bit, received, now);

#ifdef __DEBUG__
    if (result != HgaDecodeResult::NONE) {
        HgaDiagnostics::decoded(decoder.kind(), result);
    }
#endif

    // Ha a dekóder új időt talált, azt elfogadjuk és eltároljuk.
    if (result == HgaDecodeResult::TIME) {
        acceptTime(received, now);
    }
}

/**
 * @brief  Goertzel energia feldolgozása.
 *
 * @param low Az alacsony frekvenciájú komponens energiája.
 * @param high A magas frekvenciájú komponens energiája.
 * @param now Az aktuális idő milliszekundumban.
 */
void HgaReceiver::processEnergy(int32_t low, int32_t high, uint32_t now) {

    // A jel szintjének meghatározása a két frekvencia energiájából.
    int32_t level = low > high ? low : high;
    signalEnergy_ = level > 0 ? static_cast<uint32_t>(level) : 0;

#ifdef __DEBUG__
    HgaDiagnostics::energy(low, high);
#endif

    bool highDecision, compensatedDecision;

    // Ha a jel gyenge, a döntéseket az előző értékek alapján hozzuk meg.
    if (level < HGA_DECODER_ENERGY_THRESHOLD) {

        // Ha nincs jel jelen, nem kell további feldolgozás.
        if (!signalPresent_) {
            return;
        }

        // Ha a jel gyenge, növeljük a gyenge futás számlálót.
        if (++weakRun_ > 2) {

            // A gyenge jel miatt minden dekódert alaphelyzetbe állítunk.
            normal_.reset();
            inverted_.reset();
            compensated_.reset();
            early_.reset();
            signalPresent_ = false;

            // Nem is megyünk tovább
            return;
        }

        // A döntéseket az előző értékek alapján hozzuk meg.
        highDecision = lastDecision_;
        // A kompenzált döntést az előző érték alapján hozzuk meg.
        compensatedDecision = lastCompensatedDecision_;

    } else {
        // Ha a jel erős, a döntéseket az aktuális energiák alapján hozzuk meg.

        weakRun_ = 0;
        signalPresent_ = true;
        lastSignalMs_ = now;

        // A magas frekvencia döntése
        highDecision = high > low;
        lastDecision_ = highDecision; // Mentjük az utolsó döntést

        // A kompenzált döntés
        compensatedDecision = high > low - low / 3;
        lastCompensatedDecision_ = compensatedDecision; // Mentjük az utolsó kompenzált döntést
    }

    // Normal Dekóder meghajtása
    feedDecoder(normal_, highDecision, now);

    // Inverted Dekóder meghajtása
    feedDecoder(inverted_, !highDecision, now);

    // Kompenzált Dekóder meghajtása
    feedDecoder(compensated_, !compensatedDecision, now);

    // Korai Dekóder meghajtása
    feedDecoder(early_, !compensatedDecision, now);
}

/**
 * @brief Feldolgozza az érkező mintát.
 *
 * @param sample A feldolgozandó minta.
 */
void HgaReceiver::processSample(uint8_t sample) {

#ifdef __DEBUG__
    HgaDiagnostics::sample(sample);
#endif

    int32_t low, high;

    // Ha a Goertzel algoritmus nem tudott új értéket szolgáltatni, akkor kilépünk.
    if (!goertzel_.push(sample, low, high)) {
        return;
    }

    uint32_t now = millis();

#if HGA_AUTO_TUNE
    // Automatikus hangolás: ha az autoTuner új frekvenciát talált, frissítjük a Goertzel algoritmust.
    if (autoTuner_.push(goertzel_, now, haveTime_, lastFrameMs_)) {
        goertzel_.setLowFrequency(autoTuner_.lowFrequency());
        reset(false);
        return;
    }
#endif

    // Carrier detektor frissítése minden 8. mintánál
    if (++carrierTick_ == 8) {
        carrierTick_ = 0;
        uint32_t acEnergy;

        // AC energia lekérdezése
        if (goertzel_.acEnergy(acEnergy)) {
            bool idleToneDetected = low > high && low >= 200 && static_cast<uint32_t>(low) * 5UL >= acEnergy * 40UL;
            if (idleToneDetected) {
                if (idleToneTicks_ < IDLE_TONE_CONFIRM_TICKS) {
                    ++idleToneTicks_;
                }
                idleWhistlePresent_ = idleToneTicks_ >= IDLE_TONE_CONFIRM_TICKS;
            } else {
                idleToneTicks_ = 0;
                idleWhistlePresent_ = false;
            }

            if (idleWhistlePresent_) {
                updateSnr(low, high, acEnergy);
            }
            receptionPresent_ = carrierDetector_.push(low, high, acEnergy);

#ifdef __DEBUG__
            HgaDiagnostics::acEnergy(acEnergy);
#endif
        }
    }

    // Goetzel energia feldolgozása
    processEnergy(low, high, now);
}

/**
 * @brief A vevő állapotának alaphelyzetbe állítása.
 *
 * @param invalidateSynchronization Ha true, a szinkronizáció érvénytelenítése is megtörténik.
 */
void HgaReceiver::reset(bool invalidateSynchronization) {
    goertzel_.reset();
#if HGA_AUTO_TUNE
    autoTuner_.resetScan();
#endif
    signalEnergy_ = 0;
    snrSignalPower_ = 0;
    snrNoisePower_ = 0;
    snrAvailable_ = false;
    idleToneTicks_ = 0;
    idleWhistlePresent_ = false;
    signalPresent_ = false;
    weakRun_ = 0;
    carrierDetector_.reset();
    carrierTick_ = 0;
    receptionPresent_ = false;
    if (invalidateSynchronization) {
        streamHealthy_ = false;
    }

    // Reseteljük a dekódereket
    normal_.reset();
    inverted_.reset();
    compensated_.reset();
    early_.reset();
}

/**
 * @brief A vevő órájának továbbléptetése.
 *
 * @param now Az aktuális idő milliszekundumban.
 */
void HgaReceiver::advanceClock(uint32_t now) {
    while (haveTime_ && static_cast<uint32_t>(now - clockBaseMs_) >= 1000) {
        clockBaseMs_ += 1000;
        hgaAdvanceSecond(clockTime_);
    }
}

/**
 * @brief Ellenőrzi, hogy a vevő szinkronizált-e.
 * @param now Az aktuális idő milliszekundumban.
 * @return true, ha a vevő szinkronizált, különben false.
 */
bool HgaReceiver::synced(uint32_t now) const { return haveTime_ && streamHealthy_ && static_cast<uint32_t>(now - lastFrameMs_) < 30000UL && static_cast<uint32_t>(now - lastSignalMs_) < 1000UL; }
