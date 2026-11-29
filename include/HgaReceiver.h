#pragma once

#include "HgaCarrierDetector.h"
#include "HgaDecoder.h"
#include "HgaGoertzel.h"
#include "defines.h"
#if HGA_AUTO_TUNE
#include "HgaAutoTuner.h"
#endif

/**
 * @brief A mintákból párhuzamos dekódolással időt előállító vevő.
 */
class HgaReceiver {

  public:
    /**
     * @brief Feldolgoz egy mintát a vevő számára.
     * @param sample A feldolgozandó minta.
     */
    void processSample(uint8_t sample);
    /**
     * @brief Visszaállítja a vevőt az alapállapotba.
     * @param invalidateSynchronization Igaz, ha a szinkronizációt is érvényteleníteni kell.
     */
    void reset(bool invalidateSynchronization = true);
    /**
     * @brief Előre lépteti a vevő belső óráját.
     * @param now Az aktuális idő milliszekundumban.
     */
    void advanceClock(uint32_t now);

    /**
     * @brief Visszaadja a vevő aktuális idejét.
     * @return A vevő aktuális ideje.
     */
    const HgaTime &time() const { return clockTime_; }

    /**
     * @brief Ellenőrzi, hogy a vevő rendelkezik-e érvényes idővel.
     * @return Igaz, ha a vevő rendelkezik érvényes idővel, hamis egyébként.
     */
    bool hasTime() const { return haveTime_; }

    /**
     * @brief Ellenőrzi, hogy van-e jelenleg hordozójel a vevőben.
     * @return Igaz, ha van hordozójel, hamis egyébként.
     */
    bool carrierPresent() const { return receptionPresent_; }

    uint16_t lowFrequency() const {
#if HGA_AUTO_TUNE
        return autoTuner_.lowFrequency();
#else
        return 1900;
#endif
    }

    bool tuningAttempted() const {
#if HGA_AUTO_TUNE
        return autoTuner_.attempted();
#else
        return false;
#endif
    }

    bool tuningConfirmed(uint32_t now) const {
#if HGA_AUTO_TUNE
        return autoTuner_.confirmed() && haveTime_ && static_cast<uint32_t>(now - lastFrameMs_) < 30000UL;
#else
        (void)now;
        return false;
#endif
    }

    bool tuningSearching(uint32_t now) const {
#if HGA_AUTO_TUNE
        return autoTuner_.searching(now, haveTime_, lastFrameMs_);
#else
        (void)now;
        return false;
#endif
    }

    /**
     * @brief Ellenőrzi, hogy a vevő szinkronban van-e az aktuális idővel.
     * @param now Az aktuális idő milliszekundumban.
     * @return Igaz, ha a vevő szinkronban van, hamis egyébként.
     */
    bool synced(uint32_t now) const;

  private:
    /**
     * @brief Feldolgozza az energiát a vevő számára.
     * @param low Az alacsony frekvenciájú komponens energiája.
     * @param high A magas frekvenciájú komponens energiája.
     * @param now Az aktuális idő milliszekundumban.
     */
    void processEnergy(int32_t low, int32_t high, uint32_t now);

    /**
     * @brief A dekóder táplálása a vevő számára.
     *
     * @param decoder A dekódoló példánya.
     * @param bit A feldolgozandó bit.
     * @param now Az aktuális idő milliszekundumban.
     */
    void feedDecoder(HgaDecoder &decoder, bool bit, uint32_t now);

    /**
     * @brief A vevő által kapott idő eltárolása.
     *
     * @param received A kapott idő.
     * @param now Az aktuális idő milliszekundumban.
     */
    void acceptTime(const HgaTime &received, uint32_t now);

    /**
     * @brief A vevő dekódolói.
     */
    HgaDecoder normal_{HgaDecoderKind::NORMAL};
    HgaDecoder inverted_{HgaDecoderKind::INVERTED};
    HgaDecoder compensated_{HgaDecoderKind::COMPENSATED};
    HgaDecoder early_{HgaDecoderKind::EARLY};

    // Goertzel algoritmus
    HgaGoertzel goertzel_;

#if HGA_AUTO_TUNE
    HgaAutoTuner autoTuner_;
#endif

    // Hordozójel detektor
    HgaCarrierDetector carrierDetector_;

    // Utolsó jel időbélyege
    uint32_t lastSignalMs_ = 0;

    // Utolsó keret időbélyege
    uint32_t lastFrameMs_ = 0;

    // Óra alap időbélyege
    uint32_t clockBaseMs_ = 0;

    // Óra aktuális ideje
    HgaTime clockTime_ = {};

    // Van érvényes idő
    bool haveTime_ = false;

    // Jel jelenléte
    bool signalPresent_ = false;

    // Gyenge futás számláló
    uint8_t weakRun_ = 0;

    // Hordozójel jelenléte
    bool receptionPresent_ = false;

    // Hordozójel számláló
    uint8_t carrierTick_ = 0;

    // Stream állapota
    bool streamHealthy_ = true;

    // Utolsó döntés
    bool lastDecision_ = false;

    // Utolsó kompenzált döntés
    bool lastCompensatedDecision_ = false;
};
