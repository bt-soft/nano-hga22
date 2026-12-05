/**
 * @file HgaReceiver.cpp
 * @brief A vevő és az EFR idő dekóderek kezelése.
 *
 * (IEC 60870-5-1 FT1.2 időjel dekódolás)
 * https://infosys.beckhoff.com/english.php?content=../content/1033/ts650x_tcplc_iec60870-5-10x/11700014987.html&id=
 * https://k183.bake-neko.net/ji3bnb/pdf/teleswitch_document_004.pdf
 */
#include "defines.h"
#include <Arduino.h>
#include <math.h>

#if HGA_AUTO_TUNE
#include <EEPROM.h>
#endif

#include "HgaDiagnostics.h"
#include "HgaReceiver.h"

#define HGA_RECEIVER_MIN_REFERENCE 1000UL

#if HGA_AUTO_TUNE
namespace {

// EEPROM cím, ahol a tuning kalibráció tárolva van.
#define HGA_TUNING_EEPROM_ADDRESS 0

// Magic bytes az EEPROM aláírásához.
#define HGA_TUNING_MAGIC_0 'H'
#define HGA_TUNING_MAGIC_1 'G'
#define HGA_TUNING_RECORD_VERSION 1

/**
 * @brief Kiszámítja a tuning kalibráció ellenőrző összegét.
 * @param lowFrequency Az alacsony frekvencia értéke.
 * @return Az ellenőrző összeg.
 */
uint8_t tuningChecksum(uint16_t lowFrequency) { return 0xA5U ^ HGA_TUNING_RECORD_VERSION ^ lowFrequency ^ (lowFrequency >> 8); }

/**
 * @brief Beolvassa a tuning kalibrációt az EEPROM-ból.
 * @param lowFrequency Az alacsony frekvencia tárolására szolgáló változó.
 * @return Igaz, ha a beolvasás sikeres volt, hamis egyébként.
 */
bool readTuningCalibration(uint16_t &lowFrequency) {

    // Ellenőrizzük az EEPROM aláírását és verzióját.
    if (EEPROM.read(HGA_TUNING_EEPROM_ADDRESS) != HGA_TUNING_MAGIC_0 || EEPROM.read(HGA_TUNING_EEPROM_ADDRESS + 1) != HGA_TUNING_MAGIC_1 || EEPROM.read(HGA_TUNING_EEPROM_ADDRESS + 2) != HGA_TUNING_RECORD_VERSION) {
        return false;
    }

    // Beolvassuk az EEPROM-ból az alacsony frekvencia értékét.
    uint16_t storedFrequency = EEPROM.read(HGA_TUNING_EEPROM_ADDRESS + 3);

    // A magas bájt beolvasása és kombinálása az alacsony bájttal.
    storedFrequency |= static_cast<uint16_t>(EEPROM.read(HGA_TUNING_EEPROM_ADDRESS + 4)) << 8;
    if (storedFrequency < 1200 || storedFrequency > 3000 || EEPROM.read(HGA_TUNING_EEPROM_ADDRESS + 5) != tuningChecksum(storedFrequency)) {
        return false;
    }

    // Az alacsony frekvencia értékét visszaadjuk a hívónak.
    lowFrequency = storedFrequency;
    return true;
}

/**
 * @brief A tuning kalibráció mentése az EEPROM-ba.
 * @param lowFrequency Az alacsony frekvencia értéke.
 */
void saveTuningCalibration(uint16_t lowFrequency) {

    // Ellenőrizzük, hogy a tuning kalibráció már megegyezik-e az EEPROM-ban tárolt értékkel.
    uint16_t storedFrequency;
    if (readTuningCalibration(storedFrequency) && storedFrequency == lowFrequency) {
        return;
    }

    // Az aláírás csak az összes adat kiírása után válik érvényessé.
    // Kiírjuk az EEPROM-ba az összes adatot, az aláírást csak a végén állítjuk be.
    EEPROM.update(HGA_TUNING_EEPROM_ADDRESS, 0);
    EEPROM.update(HGA_TUNING_EEPROM_ADDRESS + 1, 0);
    EEPROM.update(HGA_TUNING_EEPROM_ADDRESS + 2, HGA_TUNING_RECORD_VERSION);
    EEPROM.update(HGA_TUNING_EEPROM_ADDRESS + 3, lowFrequency);
    EEPROM.update(HGA_TUNING_EEPROM_ADDRESS + 4, lowFrequency >> 8);
    EEPROM.update(HGA_TUNING_EEPROM_ADDRESS + 5, tuningChecksum(lowFrequency));
    EEPROM.update(HGA_TUNING_EEPROM_ADDRESS, HGA_TUNING_MAGIC_0);
    EEPROM.update(HGA_TUNING_EEPROM_ADDRESS + 1, HGA_TUNING_MAGIC_1);
}
} // namespace
#endif

/**
 * @brief Inicializálja a HgaReceiver objektumot.
 */
void HgaReceiver::begin() {
#if HGA_AUTO_TUNE && !HGA_TUNER_FORCE_SEARCH
    uint16_t storedFrequency;
    if (readTuningCalibration(storedFrequency)) {
        autoTuner_.loadCalibration(storedFrequency);
        goertzel_.setLowFrequency(storedFrequency);
    }
#endif
}

/**
 * @brief A függőben lévő tuning kalibráció mentése.
 */
void HgaReceiver::servicePendingCalibrationSave() {
#if HGA_AUTO_TUNE
    if (calibrationSavePending_) {
        saveTuningCalibration(autoTuner_.lowFrequency());
        calibrationSavePending_ = false;
    }
#endif
}

/**
 * @brief Visszaadja a lekevert jel becsült jel-zaj viszonyát.
 *
 * @return A becsült SNR dB-ben, -20 és +20 dB közé korlátozva.
 */
int8_t HgaReceiver::snrDb() const {

    // Ha a jel-zaj arány nem áll rendelkezésre, vagy a jel teljesítménye nulla, -20 dB-t adunk vissza.
    if (!snrAvailable_ || snrSignalPower_ == 0) {
        return -20;
    }
    // A zaj teljesítményének kiszámítása és a jel-zaj arány számítása.
    uint32_t noisePower = snrNoisePower_ == 0 ? 1 : snrNoisePower_;
    float ratio = static_cast<float>(snrSignalPower_) / noisePower;
    float value = 10.0f * log10f(ratio);

    // A jel-zaj arány dB-ben.
    const float rounded = value >= 0.0f ? value + 0.5f : value - 0.5f;

    // A lekerekített értéket a -20 és 20 közé korlátozzuk.
    return constrain(rounded, -20.0f, 20.0f);
}

/**
 * @brief A célhang teljesítményét és a fennmaradó váltakozó energiát becsli.
 *
 * @param low Az alacsonyabb frekvencia Goertzel-energiája.
 * @param high A magasabb frekvencia Goertzel-energiája.
 * @param acEnergy A teljes ablak váltakozó energiája.
 */
void HgaReceiver::updateSnr(int32_t low, int32_t high, uint32_t acEnergy) {

    // Ha az ablak váltakozó energiája nulla, a jel és zaj teljesítménye is nulla, és az SNR nem elérhető.
    if (acEnergy == 0) {
        snrSignalPower_ = 0;
        snrNoisePower_ = 0;
        snrAvailable_ = false;
        return;
    }

    int32_t peak = low > high ? low : high;
    uint32_t tonePower = peak > 0 ? (peak + 10UL) / 20U : 0;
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
 * @brief Frissíti az alsó és a felső hang lassan csökkenő csúcsenergiáját.
 *
 * Az alsó hang az üresjárati sípolás alatt, a felső csak táviratok közben szólal meg,
 * ezért a csúcsot kb. 40 s időállandóval felejtjük el (10 másodpercenként jön távirat).
 *
 * @param low Az alacsony frekvenciájú komponens energiája.
 * @param high A magas frekvenciájú komponens energiája.
 */
void HgaReceiver::updateReferences(int32_t low, int32_t high) {

    // Frissítjük az alsó és felső hang csúcsértékeit, ha az aktuális energia nagyobb.
    if (low > 0 && static_cast<uint32_t>(low) > lowReference_) {
        lowReference_ = low;
    }
    // Ha az aktuális energia kisebb, a csúcsérték lassan csökken.
    if (high > 0 && static_cast<uint32_t>(high) > highReference_) {
        highReference_ = high;
    }

    // Minden 64. frissítésnél (kb. 80 ms) csökkentjük a csúcsokat. Ez biztosítja a lassú csökkenést.
    if (++referenceTick_ >= 64) {
        referenceTick_ = 0;
        lowReference_ -= (lowReference_ >> 8) + (lowReference_ > 0 ? 1 : 0);
        highReference_ -= (highReference_ >> 8) + (highReference_ > 0 ? 1 : 0);
    }
}

/**
 * @brief Adaptív döntés: a két hang energiáját a saját csúcsszintjéhez viszonyítja.
 *
 * Akkor felső a bit, ha high / highReference > low / lowReference. Ha valamelyik
 * csúcsszint még nem ismert, a rögzített kompenzált szabályt használja.
 *
 * @param low Az alacsony frekvenciájú komponens energiája.
 * @param high A magas frekvenciájú komponens energiája.
 * @return Igaz, ha a felső hang relatíve erősebb.
 */
bool HgaReceiver::adaptiveDecision(int32_t low, int32_t high) const {
    // Ha a csúcsszintek még nem értek el egy minimális értéket, a rögzített kompenzált szabályt használjuk.
    if (lowReference_ < HGA_RECEIVER_MIN_REFERENCE || highReference_ < HGA_RECEIVER_MIN_REFERENCE) {
        return high > low - low / 2;
    }

    // A szorzatok 32 biten maradnak: a >> 5 után 2·10^6-ig biztonságosan elférnek.
    uint32_t lowValue = low > 0 ? low >> 5 : 0;
    uint32_t highValue = high > 0 ? high >> 5 : 0;
    
    // Az adaptív döntés lazítása: a felső frekvencia könnyebben azonosítható
    // ha a relaxáció > 0 (pl. 90% azt jelenti 10% lazítás).
    uint32_t relaxedHighReference = (highReference_ >> 5) * HGA_ADAPTIVE_RELAXATION_PERCENT / 100;
    return highValue * (lowReference_ >> 5) > lowValue * relaxedHighReference;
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

#if HGA_AGC
    agc_.noteValidFrame(now);
#endif

#ifdef __DEBUG__
    HgaDiagnostics::acceptedTime();
#endif

#if HGA_AUTO_TUNE
    // A hangolás megerősítése: mivel értelmeztünk egy időt,
    // így a hangolás is helyesnek tekinthető, megtaláltuk a megfelelő frekvenciákat.
    autoTuner_.confirm();
    calibrationSavePending_ = true;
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
    uint8_t byteValue = 0;

    // A dekóder feldolgozása a kapott bit alapján.
    HgaDecodeResult result = decoder.push(bit, received, now, byteValue);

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
 * @param acEnergy Az ablak teljes váltakozó energiája (0, ha nem elérhető).
 * @param now Az aktuális idő milliszekundumban.
 */
void HgaReceiver::processEnergy(int32_t low, int32_t high, uint32_t acEnergy, uint32_t now) {

    // A jel szintjének meghatározása a két frekvencia energiájából.
    int32_t level = low > high ? low : high;

#ifdef __DEBUG__
    if (acEnergy > 0) {
        HgaDiagnostics::energy(low, high, acEnergy);
    }
#endif

    bool highDecision, compensatedDecision, adaptiveDecisionValue;

    // Ha a jel gyenge, a döntéseket az előző értékek alapján hozzuk meg.
    if (level < HGA_DECODER_ENERGY_THRESHOLD) {

        // Ha nincs jel jelen, nem kell további feldolgozás.
        if (!signalPresent_) {
            return;
        }

        // Ha a jel gyenge, növeljük a gyenge futás számlálót.
        if (++weakRun_ > 2) {

            // A gyenge jel miatt minden dekódert alaphelyzetbe állítunk.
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
        adaptiveDecisionValue = lastAdaptiveDecision_;

    } else {
        // Ha a jel erős, a döntéseket az aktuális energiák alapján hozzuk meg.

        weakRun_ = 0;
        signalPresent_ = true;
        lastSignalMs_ = now;

        // A csúcsszintek csak erős jelnél frissülnek, hogy a zaj ne torzítsa őket.
        updateReferences(low, high);

        // A magas frekvencia döntése
        highDecision = high > low;
        lastDecision_ = highDecision; // Mentjük az utolsó döntést

        // A kompenzált döntés
        compensatedDecision = high > low - low / 3;
        lastCompensatedDecision_ = compensatedDecision; // Mentjük az utolsó kompenzált döntést

        // Az adaptív döntés a két hangot a saját csúcsszintjéhez viszonyítja
        adaptiveDecisionValue = adaptiveDecision(low, high);
        lastAdaptiveDecision_ = adaptiveDecisionValue;
    }

    // Inverted Dekóder meghajtása (adaptív döntéssel, megfordítva)
    feedDecoder(inverted_, !adaptiveDecisionValue, now);

    // Kompenzált Dekóder meghajtása (adaptív döntéssel)
    feedDecoder(compensated_, !adaptiveDecisionValue, now);

    // Korai Dekóder meghajtása (a rögzített kompenzált döntéssel)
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

#if HGA_AGC
    agc_.noteSample(sample);
#endif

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

            // Idle hang detektálása: az alsó hang nagyobb, mint a felső, és eléri a minimális küszöböt, valamint az AC energia arányát.
            bool idleToneDetected = low > high && low >= 200 && low * 5UL >= acEnergy * 40UL;
            if (idleToneDetected) {
                if (idleToneTicks_ < HGA_RECEIVER_IDLE_TONE_CONFIRM_TICKS) {
                    ++idleToneTicks_;
                }
                idleWhistlePresent_ = idleToneTicks_ >= HGA_RECEIVER_IDLE_TONE_CONFIRM_TICKS;
            } else {
                idleToneTicks_ = 0;
                idleWhistlePresent_ = false;
            }

            if (idleWhistlePresent_) {
                updateSnr(low, high, acEnergy);
            }
            receptionPresent_ = carrierDetector_.push(low, high, acEnergy);

#if HGA_AGC
            // A célhang (idle vagy aktív) teljesítménye (a Goertzel-energia kb. 20-szorosa az ablak négyzetösszegének).
            // A csúcsérték a nagyobbik hang energiája.
            int32_t tonePeak = low > high ? low : high;
            bool gainChanged = agc_.update(tonePeak > 0 ? (tonePeak + 10UL) / 20U : 0, now);
#ifdef __DEBUG__
            HgaDiagnostics::agc(agc_.gainIndex());
            HgaDiagnostics::energy(low, high, acEnergy);
#endif
            // Az erősítésváltás tranziense miatt a Goertzel-ablakot eldobjuk, a csúcsszintek pedig az új erősítéshez tartoznak.
            if (gainChanged) {
                goertzel_.reset();
                lowReference_ = 0;
                highReference_ = 0;
            }
#else
#ifdef __DEBUG__
            HgaDiagnostics::energy(low, high, acEnergy);
#endif
#endif
        }
    }

    // Goetzel energia feldolgozása
    processEnergy(low, high, 0, now);
}

/**
 * @brief A vevő állapotának alaphelyzetbe állítása.
 *
 * @param invalidateSynchronization Ha true, a szinkronizáció érvénytelenítése is megtörténik.
 */
void HgaReceiver::reset(bool invalidateSynchronization, bool resetTuningScan) {
    goertzel_.reset();
#if HGA_AUTO_TUNE
    if (resetTuningScan) {
        autoTuner_.resetScan();
    }
#else
    (void)resetTuningScan;
#endif
    lowReference_ = 0;
    highReference_ = 0;
    referenceTick_ = 0;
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

    // Újraindítjuk a dekódereket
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

    // Másodpercenkénti órafrissítés
    while (haveTime_ && now - clockBaseMs_ >= 1000) {
        clockBaseMs_ += 1000;
        hgaAdvanceSecond(clockTime_);
    }
}

/**
 * @brief Ellenőrzi, hogy a vevő szinkronizált-e.
 * @param now Az aktuális idő milliszekundumban.
 * @return true, ha a vevő szinkronizált, különben false.
 */
bool HgaReceiver::synced(uint32_t now) const { return haveTime_ && streamHealthy_ && now - lastFrameMs_ < 30000UL && now - lastSignalMs_ < 1000UL; }

uint8_t HgaReceiver::agcGainIndex() const {
#if HGA_AGC
    return agc_.gainIndex();
#else
    return HGA_AGC_MAX_GAIN_INDEX;
#endif
}

/**
 * @brief Az alacsony frekvencia lekérdezése.
 *
 * @return Az alacsony frekvencia értéke.
 */
uint16_t HgaReceiver::lowFrequency() const {
#if HGA_AUTO_TUNE
    return autoTuner_.lowFrequency();
#else
    return HGA_LOW_FREQUENCY_DEFAULT;
#endif
}

/**
 * @brief Ellenőrzi, hogy a hangolás megkezdődött-e.
 *
 * @return true, ha a hangolás elkezdődött, különben false.
 */
bool HgaReceiver::tuningAttempted() const {
#if HGA_AUTO_TUNE
    return autoTuner_.attempted();
#else
    return false;
#endif
}

/**
 * @brief Ellenőrzi, hogy a hangolás megerősített-e.
 *
 * @param now Az aktuális idő milliszekundumban.
 * @return true, ha a hangolás megerősített, különben false.
 */
bool HgaReceiver::tuningConfirmed(uint32_t now) const {
#if HGA_AUTO_TUNE
    return autoTuner_.confirmed() && haveTime_ && now - lastFrameMs_ < 30000UL;
#else
    (void)now;
    return false;
#endif
}

/**
 * @brief Ellenőrzi, hogy a hangolás keresés alatt van-e.
 *
 * @param now Az aktuális idő milliszekundumban.
 * @return true, ha a hangolás keresés alatt van, különben false.
 */
bool HgaReceiver::tuningSearching(uint32_t now) const {
#if HGA_AUTO_TUNE
    return autoTuner_.searching(now, haveTime_, lastFrameMs_);
#else
    (void)now;
    return false;
#endif
}
