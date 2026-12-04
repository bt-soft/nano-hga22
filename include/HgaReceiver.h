
/**
 * @file HgaReceiver.h
 * @brief A mintákból párhuzamos dekódolással időt előállító vevő.
 */
#pragma once

#include "HgaAgc.h"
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
     * @brief Betölti az EEPROM-ban tárolt hangolási kalibrációt, ha érvényes.
     */
    void begin();

    /**
     * @brief A sikeres időtávirat után függő EEPROM-mentést végez.
     */
    void servicePendingCalibrationSave();

    /**
     * @brief Feldolgoz egy mintát a vevő számára.
     * @param sample A feldolgozandó minta.
     */
    void processSample(uint8_t sample);

    /**
     * @brief Visszaállítja a vevőt az alapállapotba.
     * @param invalidateSynchronization Igaz, ha a szinkronizációt is érvényteleníteni kell.
     */
    void reset(bool invalidateSynchronization = true, bool resetTuningScan = true);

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

    /**
     * @brief Visszaadja a vett jel relatív erősségét 0–100-as skálán.
     * @return A jel erőssége, ahol 0 a nem érzékelhető jel, 100 pedig a skála teteje.
     */
    uint8_t signalStrength() const;

    /**
     * @brief Visszaadja az aktuális AGC-erősítési fokozatot.
     * @return Az erősítési fokozat (0–7); kikapcsolt AGC-nél a rögzített maximum.
     */
    uint8_t agcGainIndex() const {
#if HGA_AGC
        return agc_.gainIndex();
#else
        return HgaAgc::MAX_GAIN_INDEX;
#endif
    }

    /**
     * @brief Jel-zaj viszony becslése a lekevert jel energiája alapján.
     * @return A becsült SNR dB-ben, -20 és +20 dB közé korlátozva.
     */
    int8_t snrDb() const;

    /**
     * @brief Ellenőrzi, hogy rendelkezésre áll-e SNR-becslés.
     * @return Igaz, ha már van mérhető váltakozó energia.
     */
    bool hasSnrEstimate() const { return snrAvailable_; }

    /**
     * @brief Ellenőrzi, hogy táviratok közötti folyamatos sípolás hallható-e.
     * @return Igaz, ha legalább 80 ms-ig az alacsonyabb frekvencia dominált.
     */
    bool idleWhistlePresent() const { return idleWhistlePresent_; }

    /**
     * @brief Visszaadja az alacsony frekvenciájú komponens frekvenciáját.
     * @return Az alacsony frekvenciájú komponens frekvenciája.
     */
    uint16_t lowFrequency() const {
#if HGA_AUTO_TUNE
        return autoTuner_.lowFrequency();
#else
        return 1900;
#endif
    }

    /**
     * @brief Ellenőrzi, hogy a hangolás megkísérelt-e.
     * @return Igaz, ha a hangolás megkísérelt, hamis egyébként.
     */
    bool tuningAttempted() const {
#if HGA_AUTO_TUNE
        return autoTuner_.attempted();
#else
        return false;
#endif
    }

    /**
     * @brief Ellenőrzi, hogy a hangolás megerősített-e.
     * @param now Az aktuális idő milliszekundumban.
     * @return Igaz, ha a hangolás megerősített, hamis egyébként.
     */
    bool tuningConfirmed(uint32_t now) const {
#if HGA_AUTO_TUNE
        return autoTuner_.confirmed() && haveTime_ && static_cast<uint32_t>(now - lastFrameMs_) < 30000UL;
#else
        (void)now;
        return false;
#endif
    }

    /**
     * @brief Ellenőrzi, hogy a hangolás keresés alatt van-e.
     * @param now Az aktuális idő milliszekundumban.
     * @return Igaz, ha a hangolás keresés alatt van, hamis egyébként.
     */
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
     * @brief Frissíti a lekevert jel SNR-becslését.
     * @param low Az alacsonyabb frekvencia Goertzel-energiája.
     * @param high A magasabb frekvencia Goertzel-energiája.
     * @param acEnergy A teljes ablak váltakozó energiája.
     */
    void updateSnr(int32_t low, int32_t high, uint32_t acEnergy);

    /**
     * @brief Frissíti az alsó és a felső hang csúcsenergiáját az adaptív döntéshez.
     * @param low Az alacsony frekvenciájú komponens energiája.
     * @param high A magas frekvenciájú komponens energiája.
     */
    void updateReferences(int32_t low, int32_t high);

    /**
     * @brief Adaptív döntés: a két hang energiáját a saját csúcsszintjéhez viszonyítja.
     * @param low Az alacsony frekvenciájú komponens energiája.
     * @param high A magas frekvenciájú komponens energiája.
     * @return Igaz, ha a felső hang relatíve erősebb.
     */
    bool adaptiveDecision(int32_t low, int32_t high) const;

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
     * @brief A vevő EFR időjel dekódolói.
     */
    // A fordított dekóder eltérően rendeli a 0 és 1 értéket a két frekvenciához.
    HgaDecoder inverted_{HgaDecoderKind::INVERTED};
    // kompenzált: figyelembe próbálja venni, ha az egyik frekvencia gyengébb;
    HgaDecoder compensated_{HgaDecoderKind::COMPENSATED};
    // korai: a kompenzálthoz hasonló, de korábban mintavételezi a biteket.
    HgaDecoder early_{HgaDecoderKind::EARLY};

    // Goertzel algoritmus
    HgaGoertzel goertzel_;

#if HGA_AUTO_TUNE
    HgaAutoTuner autoTuner_;
    bool calibrationSavePending_ = false;
#endif

    // Hordozójel detektor
    HgaCarrierDetector carrierDetector_;

#if HGA_AGC
    // Lépcsős automatikus erősítésszabályozás
    HgaAgc agc_;
#endif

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

    // A legutóbb mért frekvenciakomponens-energia
    uint32_t signalEnergy_ = 0;

    // Simított jel- és maradékzaj-energia az SNR becsléséhez
    uint32_t snrSignalPower_ = 0;
    uint32_t snrNoisePower_ = 0;
    bool snrAvailable_ = false;

    // Az alacsonyabb frekvenciájú, táviratok közötti sípolás felismerése.
    uint8_t idleToneTicks_ = 0;
    bool idleWhistlePresent_ = false;
    static constexpr uint8_t IDLE_TONE_CONFIRM_TICKS = 8;
    
    // Stabil SNR érték (kevesebb frissítéshez)
    int8_t lastStableSnrDb_ = -20;
    uint8_t snrStabilityCounter_ = 0;
    static constexpr uint8_t SNR_STABILITY_THRESHOLD = 8;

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

    // Az alsó és a felső hang lassan csökkenő csúcsenergiája az adaptív döntéshez
    uint32_t lowReference_ = 0;
    uint32_t highReference_ = 0;
    uint8_t referenceTick_ = 0;

    // Utolsó adaptív döntés
    bool lastAdaptiveDecision_ = false;
};
