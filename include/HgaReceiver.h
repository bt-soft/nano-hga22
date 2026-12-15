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
#if HGA_AUTO_TUNE_ENABLED
#include "HgaAutoTuner.h"
#endif

#define HGA_RECEIVER_IDLE_TONE_CONFIRM_TICKS 8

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

    /** @brief Jelzi, hogy mindhárom dekóder vételi szünetben van-e. */
    bool canMeasureVcc(uint32_t now) const {
        return adaptiveEarly_.idle(now) && compensated_.idle(now) && early_.idle(now);
    }

    /**
     * @brief Feldolgoz egy mintát a vevő számára.
     * @param sample A feldolgozandó minta.
     */
    void processSample(uint8_t sample);

    /**
     * @brief Visszaállítja a vevőt az alapállapotba.
     * @param invalidateSynchronization Igaz, ha a szinkronizációt is érvényteleníteni kell.
     * @param resetTuningScan Igaz, ha a hangolási keresés állapotát is vissza kell állítani.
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
     * @brief Visszaadja az aktuális AGC-erősítési fokozatot.
     * @return Az erősítési fokozat (0–7); kikapcsolt AGC-nél a rögzített maximum.
     */
    uint8_t agcGainIndex() const;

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
    uint16_t lowFrequency() const;

    /**
     * @brief Ellenőrzi, hogy a hangolás megkísérelt-e.
     * @return Igaz, ha a hangolás megkísérelt, hamis egyébként.
     */
    bool tuningAttempted() const;

    /**
     * @brief Ellenőrzi, hogy a hangolás megerősített-e.
     * @param now Az aktuális idő milliszekundumban.
     * @return Igaz, ha a hangolás megerősített, hamis egyébként.
     */
    bool tuningConfirmed(uint32_t now) const;

    /**
     * @brief Ellenőrzi, hogy a hangolás keresés alatt van-e.
     * @param now Az aktuális idő milliszekundumban.
     * @return Igaz, ha a hangolás keresés alatt van, hamis egyébként.
     */
    bool tuningSearching(uint32_t now) const;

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
    // Adaptív döntés korai mintavételezéssel.
    HgaDecoder adaptiveEarly_{HgaDecoderKind::ADAPTIVE_EARLY};
    // Adaptív döntés szokásos mintavételezéssel.
    HgaDecoder compensated_{HgaDecoderKind::COMPENSATED};
    // Rögzített kompenzált döntés korai mintavételezéssel.
    HgaDecoder early_{HgaDecoderKind::EARLY};

    // Goertzel algoritmus
    HgaGoertzel goertzel_;
    uint16_t lowFrequency_ = HGA_LOW_FREQUENCY_DEFAULT;

#if HGA_AUTO_TUNE_ENABLED
    HgaAutoTuner autoTuner_;
#endif
#if HGA_AUTO_TUNE_ENABLED && HGA_TUNING_EEPROM_ENABLED
    bool calibrationSavePending_ = false;
#endif
#if HGA_TUNING_EEPROM_ENABLED
    bool calibrationLoaded_ = false;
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

    // Simított jel- és maradékzaj-energia az SNR becsléséhez
    uint32_t snrSignalPower_ = 0;
    uint32_t snrNoisePower_ = 0;
    bool snrAvailable_ = false;

    // Az alacsonyabb frekvenciájú, táviratok közötti sípolás felismerése.
    uint8_t idleToneTicks_ = 0;
    bool idleWhistlePresent_ = false;

    // Gyenge futás számláló
    uint8_t weakRun_ = 0;

    // Hordozójel jelenléte
    bool receptionPresent_ = false;

    // Hordozójel számláló
    uint8_t carrierTick_ = 0;

#ifdef __DEBUG__
    uint8_t diagnosticsTick_ = 0;
#endif

    // Stream állapota
    bool streamHealthy_ = true;

    // Utolsó kompenzált döntés
    bool lastCompensatedDecision_ = false;

    // Az alsó és a felső hang lassan csökkenő csúcsenergiája az adaptív döntéshez
    uint32_t lowReference_ = 0;
    uint32_t highReference_ = 0;
    uint8_t referenceTick_ = 0;

    // Utolsó adaptív döntés
    bool lastAdaptiveDecision_ = false;
};
