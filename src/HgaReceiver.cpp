/**
 * @file HgaReceiver.cpp
 * @brief A vevő és az EFR idődekóder kezelése.
 *
 * (IEC 60870-5-1 FT1.2 időjel dekódolás)
 * https://infosys.beckhoff.com/english.php?content=../content/1033/ts650x_tcplc_iec60870-5-10x/11700014987.html&id=
 * https://k183.bake-neko.net/ji3bnb/pdf/teleswitch_document_004.pdf
 */
#include "defines.h"
#include <Arduino.h>
#include <avr/pgmspace.h>

#if HGA_TUNING_EEPROM_ENABLED
#include <EEPROM.h>
#endif

#include "HgaDiagnostics.h"
#include "HgaReceiver.h"
#include "HgaTelegramLogger.h"

#ifdef __DEBUG__
#define HGA_RECEIVER_MIN_REFERENCE 1000UL

#if HGA_ADAPTIVE_RELAXATION_PERCENT < 0 || HGA_ADAPTIVE_RELAXATION_PERCENT > 100
#error HGA_ADAPTIVE_RELAXATION_PERCENT must be between 0 and 100
#endif
#endif

static const uint16_t snrThresholds[] PROGMEM = {288, 362, 456, 574, 722, 909, 1144, 1440, 1813, 2282, 2873, 3617, 4553, 5732, 7216, 9084, 11436, 14396, 18124, 22817};

#if HGA_TUNING_EEPROM_ENABLED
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
#if HGA_AUTO_TUNE_ENABLED
bool saveTuningCalibration(uint16_t lowFrequency) {

    // Ellenőrizzük, hogy a tuning kalibráció már megegyezik-e az EEPROM-ban tárolt értékkel.
    uint16_t storedFrequency;
    if (readTuningCalibration(storedFrequency) && storedFrequency == lowFrequency) {
        return false;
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
    return true;
}
#endif
} // namespace
#endif

/**
 * @brief Inicializálja a HgaReceiver objektumot.
 */
void HgaReceiver::begin() {
#if HGA_TUNING_EEPROM_ENABLED && (!HGA_AUTO_TUNE_ENABLED || !HGA_TUNER_IGNORE_EEPROM)
    uint16_t storedFrequency;
    if (readTuningCalibration(storedFrequency)) {
        lowFrequency_ = storedFrequency;
#if HGA_AUTO_TUNE_ENABLED
        autoTuner_.loadCalibration(storedFrequency);
#endif
        goertzel_.setLowFrequency(storedFrequency);
        calibrationLoaded_ = true;
    }
#endif
}

/**
 * @brief A függőben lévő tuning kalibráció mentése.
 */
void HgaReceiver::servicePendingCalibrationSave() {
#if HGA_AUTO_TUNE_ENABLED && HGA_TUNING_EEPROM_ENABLED
    if (calibrationSavePending_) {
        uint16_t lowFrequency = lowFrequency_;
        if (saveTuningCalibration(lowFrequency)) {
#ifdef __DEBUG__
            HgaDiagnostics::tuningSaved(lowFrequency);
#endif
        }
        calibrationSavePending_ = false;
    }
#endif
}

bool HgaReceiver::canMeasureVcc(uint32_t now) const {
#if HGA_TELEGRAM_LOG
    if (HgaTelegramLogger::receiving()) {
        return false;
    }
#endif
    return early_.idle(now);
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
    if (snrNoisePower_ == 0) {
        return 20;
    }

    bool negative = snrSignalPower_ < snrNoisePower_;
    uint32_t larger = negative ? snrNoisePower_ : snrSignalPower_;
    uint32_t smaller = negative ? snrSignalPower_ : snrNoisePower_;
    uint32_t ratio = (larger * 256UL) / smaller;
    uint8_t db = 0;
    while (db < 20 && ratio >= pgm_read_word(&snrThresholds[db])) {
        ++db;
    }
    return negative ? -static_cast<int8_t>(db) : static_cast<int8_t>(db);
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

#ifdef __DEBUG__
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

    uint32_t lowValue = low > 0 ? static_cast<uint32_t>(low) : 0;
    uint32_t highValue = high > 0 ? static_cast<uint32_t>(high) : 0;
    uint32_t maximum = lowReference_ > highReference_ ? lowReference_ : highReference_;
    if (lowValue > maximum) {
        maximum = lowValue;
    }
    if (highValue > maximum) {
        maximum = highValue;
    }
    uint8_t shift = 5;
    while ((maximum >> shift) > 65535UL) {
        ++shift;
    }
    uint16_t lowScaled = lowValue >> shift;
    uint16_t highScaled = highValue >> shift;
    uint16_t lowReferenceScaled = lowReference_ >> shift;
    uint16_t highReferenceScaled = highReference_ >> shift;

    // A felbontás elkerüli a 32 bites osztást és a 16 bites szorzatok túlcsordulását.
    uint16_t relaxedHighReference = (highReferenceScaled / 100U) * HGA_ADAPTIVE_RELAXATION_PERCENT + ((highReferenceScaled % 100U) * HGA_ADAPTIVE_RELAXATION_PERCENT) / 100U;
    return static_cast<uint32_t>(highScaled) * lowReferenceScaled > static_cast<uint32_t>(lowScaled) * relaxedHighReference;
}
#endif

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

#if HGA_AUTO_TUNE_ENABLED
    // A hangolás megerősítése: mivel értelmeztünk egy időt,
    // így a hangolás is helyesnek tekinthető, megtaláltuk a megfelelő frekvenciákat.
    autoTuner_.confirm();
#if HGA_TUNING_EEPROM_ENABLED
    calibrationSavePending_ = true;
#endif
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

#if HGA_TELEGRAM_LOG
    if (result != HgaDecodeResult::NONE) {
        HgaTelegramLogger::push(byteValue, result == HgaDecodeResult::TIME, now);
    }
#endif

    // Ha a dekóder új időt talált, azt elfogadjuk és eltároljuk.
    if (result == HgaDecodeResult::TIME) {
#ifdef __DEBUG__
        HgaDiagnostics::decoded();
#endif
        acceptTime(received, now);
    }
#ifdef __DEBUG__
    // Ha a dekóder broadcast cím üzenetet talált (A1 = 0xFF, A2 = 0xFF), azt is megjelenítjük a logban.
    else if (result == HgaDecodeResult::BROADCAST_ADDRESS) {
        HgaDiagnostics::broadcastAddress(decoder.broadcastControl(), decoder.broadcastLength(), now);
    }
    // Ha a dekóder broadcast üzenetet talált, azt is megjelenítjük a logban.
    else if (result == HgaDecodeResult::BROADCAST) {
        HgaDiagnostics::broadcast(decoder.broadcastControl(), decoder.broadcastData(), decoder.broadcastLength(), now);
    }
#endif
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

    bool compensatedDecision;

    // Ha a jel gyenge, a döntéseket az előző értékek alapján hozzuk meg.
    if (level < HGA_DECODER_ENERGY_THRESHOLD) {

        // Ha nincs jel jelen, nem kell további feldolgozás.
        if (!signalPresent_) {
            return;
        }

        // Ha a jel gyenge, növeljük a gyenge futás számlálót.
        if (++weakRun_ > 2) {

            // A gyenge jel miatt a dekódert alaphelyzetbe állítjuk.
            early_.reset();
#if HGA_TELEGRAM_LOG
            HgaTelegramLogger::reset(HgaTelegramLogger::ResetReason::WEAK_SIGNAL);
#endif
            signalPresent_ = false;

            // Nem is megyünk tovább
            return;
        }

        // A döntéseket az előző értékek alapján hozzuk meg.
        compensatedDecision = lastCompensatedDecision_;

    } else {
        // Ha a jel erős, a döntéseket az aktuális energiák alapján hozzuk meg.

        weakRun_ = 0;
        signalPresent_ = true;
        lastSignalMs_ = now;

        // A kompenzált döntés
        compensatedDecision = high > low - low / 3;
        lastCompensatedDecision_ = compensatedDecision; // Mentjük az utolsó kompenzált döntést

#ifdef __DEBUG__
        // Az adaptív döntés csak a diagnosztikai összehasonlításhoz szükséges.
        updateReferences(low, high);
        lastAdaptiveDecision_ = adaptiveDecision(low, high);
#endif
    }

    // Korai dekóder meghajtása a rögzített kompenzált döntéssel.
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

#if HGA_AUTO_TUNE_ENABLED
    // Automatikus hangolás: ha az autoTuner új frekvenciát talált, frissítjük a Goertzel algoritmust.
    if (autoTuner_.push(goertzel_, now, haveTime_, lastFrameMs_)) {
        lowFrequency_ = autoTuner_.lowFrequency();
        goertzel_.setLowFrequency(lowFrequency_);
#if HGA_TELEGRAM_LOG
        HgaTelegramLogger::reset(HgaTelegramLogger::ResetReason::AUTO_TUNING);
#endif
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
            bool idleToneDetected = low > high && low >= 200 && low * 10UL >= acEnergy * 25UL;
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

#ifdef __DEBUG__
            HgaDiagnostics::energy(low, high, acEnergy);
#endif
#if HGA_AGC
            // A célhang (idle vagy aktív) teljesítménye (a Goertzel-energia kb. 20-szorosa az ablak négyzetösszegének).
            // A csúcsérték a nagyobbik hang energiája.
            int32_t tonePeak = low > high ? low : high;
            bool gainChanged = agc_.update(tonePeak > 0 ? (tonePeak + 10UL) / 20U : 0, now);
#ifdef __DEBUG__
            HgaDiagnostics::agc(agc_.gainIndex());
#endif
            // Az erősítésváltás tranziense miatt a Goertzel-ablakot eldobjuk, a csúcsszintek pedig az új erősítéshez tartoznak.
            if (gainChanged) {
                goertzel_.reset();
#ifdef __DEBUG__
                lowReference_ = 0;
                highReference_ = 0;
#endif
            }
#elif defined(__DEBUG__)
            HgaDiagnostics::agc(HGA_AGC_MAX_GAIN_INDEX);
#endif
        }
    }

    // Goetzel energia feldolgozása
    processEnergy(low, high, now);

#ifdef __DEBUG__
    // A 81-es lépésköz a négy bitfázist felváltva mintavételezi.
    if (++diagnosticsTick_ == 81) {
        diagnosticsTick_ = 0;
        HgaDiagnostics::decision(low, high, lowReference_, highReference_, lastAdaptiveDecision_, lastCompensatedDecision_);
    }
#endif
}

/**
 * @brief A vevő állapotának alaphelyzetbe állítása.
 *
 * @param invalidateSynchronization Ha true, a szinkronizáció érvénytelenítése is megtörténik.
 */
void HgaReceiver::reset(bool invalidateSynchronization, bool resetTuningScan) {
    goertzel_.reset();
#if HGA_AUTO_TUNE_ENABLED
    if (resetTuningScan) {
        autoTuner_.resetScan();
    }
#else
    (void)resetTuningScan;
#endif
#ifdef __DEBUG__
    lowReference_ = 0;
    highReference_ = 0;
    referenceTick_ = 0;
#endif
    snrSignalPower_ = 0;
    snrNoisePower_ = 0;
    snrAvailable_ = false;
    idleToneTicks_ = 0;
    idleWhistlePresent_ = false;
    signalPresent_ = false;
    weakRun_ = 0;
    carrierDetector_.reset();
    carrierTick_ = 0;
#ifdef __DEBUG__
    diagnosticsTick_ = 0;
#endif
    receptionPresent_ = false;
    if (invalidateSynchronization) {
        streamHealthy_ = false;
    }

    // Újraindítjuk a dekódert.
    early_.reset();
#if HGA_TELEGRAM_LOG
    HgaTelegramLogger::reset(HgaTelegramLogger::ResetReason::OTHER);
#endif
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
uint16_t HgaReceiver::lowFrequency() const { return lowFrequency_; }

/**
 * @brief Ellenőrzi, hogy a hangolás megkezdődött-e.
 *
 * @return true, ha a hangolás elkezdődött, különben false.
 */
bool HgaReceiver::tuningAttempted() const {
#if HGA_AUTO_TUNE_ENABLED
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
#if HGA_AUTO_TUNE_ENABLED
    return autoTuner_.confirmed() && haveTime_ && now - lastFrameMs_ < 30000UL;
#elif HGA_TUNING_EEPROM_ENABLED
    return calibrationLoaded_ && haveTime_ && now - lastFrameMs_ < 30000UL;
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
#if HGA_AUTO_TUNE_ENABLED
    return autoTuner_.searching(now, haveTime_, lastFrameMs_);
#else
    (void)now;
    return false;
#endif
}
