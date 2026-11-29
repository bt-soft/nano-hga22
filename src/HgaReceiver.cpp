#include <Arduino.h>

#include "HgaDiagnostics.h"
#include "HgaReceiver.h"
#include "defines.h"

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
    autoTuner_.confirm();
#endif
}

/**
 * @brief A dekódoló meghajtása a vevő számára.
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

    // Compensated Dekóder meghajtása
    feedDecoder(compensated_, !compensatedDecision, now);

    // Early Dekóder meghajtása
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

    // Ha a Goertzel algoritmus nem tudott új értéket szolgáltatni, kilépünk.
    if (!goertzel_.push(sample, low, high)) {
        return;
    }

    uint32_t now = millis();

#if HGA_AUTO_TUNE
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
 * @brief A vevő órájának előrehaladása.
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
