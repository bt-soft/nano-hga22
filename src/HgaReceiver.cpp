#include <Arduino.h>

#include "HgaDiagnostics.h"
#include "HgaReceiver.h"
#include "defines.h"

/**
 * @brief A vevő által kapott idő eltárolása.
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
}

/**
 * @brief A dekódoló meghajtása a vevő számára.
 *
 * @param decoder A dekódoló példánya.
 * @param kind A dekódoló típusa.
 * @param bit A feldolgozandó bit.
 * @param now Az aktuális idő milliszekundumban.
 */
void HgaReceiver::feedDecoder(HgaDecoder &decoder, HgaDecoderKind kind, bool bit, uint32_t now) {
    HgaTime received;
    HgaDecodeResult result = decoder.push(bit, received, now);

#ifdef __DEBUG__
    if (result != HgaDecodeResult::NONE) {
        HgaDiagnostics::decoded(kind, result);
    }
#else
    (void)kind;
#endif

    // Ha a dekóder új időt talált, azt elfogadjuk és eltároljuk.
    if (result == HgaDecodeResult::TIME) {
        acceptTime(received, now);
    }
}

/**
 * @brief Feldolgozza a Goertzel energiát.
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
        if (!signalPresent_)
            return;
        if (++weakRun_ > 2) {
            normal_.reset();
            inverted_.reset();
            compensated_.reset();
            early_.reset();
            signalPresent_ = false;
            return;
        }
        highDecision = lastDecision_;
        compensatedDecision = lastCompensatedDecision_;
    } else {
        // Ha a jel erős, a döntéseket az aktuális energiák alapján hozzuk meg.

        weakRun_ = 0;
        signalPresent_ = true;
        lastSignalMs_ = now;
        highDecision = high > low;
        lastDecision_ = highDecision;
        compensatedDecision = high > low - low / 3;
        lastCompensatedDecision_ = compensatedDecision;
    }

    // Normal Dekóder meghajtása
    feedDecoder(normal_, HgaDecoderKind::NORMAL, highDecision, now);

    // Inverted Dekóder meghajtása
    feedDecoder(inverted_, HgaDecoderKind::INVERTED, !highDecision, now);

    // Compensated Dekóder meghajtása
    feedDecoder(compensated_, HgaDecoderKind::COMPENSATED, !compensatedDecision, now);

    // Early Dekóder meghajtása
    feedDecoder(early_, HgaDecoderKind::EARLY, !compensatedDecision, now);
}

void HgaReceiver::processSample(uint8_t sample) {
#ifdef __DEBUG__
    HgaDiagnostics::sample(sample);
#endif
    int32_t low, high;
    if (!goertzel_.push(sample, low, high))
        return;
    uint32_t now = millis();
    if (++carrierTick_ == 8) {
        carrierTick_ = 0;
        uint32_t acEnergy;
        if (goertzel_.acEnergy(acEnergy)) {
            receptionPresent_ = carrierDetector_.push(low, high, acEnergy);
#ifdef __DEBUG__
            HgaDiagnostics::acEnergy(acEnergy);
#endif
        }
    }
    processEnergy(low, high, now);
}

/**
 * @brief A vevő állapotának alaphelyzetbe állítása.
 * @param invalidateSynchronization Ha true, a szinkronizáció érvénytelenítése is megtörténik.
 */
void HgaReceiver::reset(bool invalidateSynchronization) {
    goertzel_.reset();
    signalPresent_ = false;
    weakRun_ = 0;
    carrierDetector_.reset();
    carrierTick_ = 0;
    receptionPresent_ = false;
    if (invalidateSynchronization)
        streamHealthy_ = false;
    normal_.reset();
    inverted_.reset();
    compensated_.reset();
    early_.reset();
}

/**
 * @brief A vevő órájának előrehaladása.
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
