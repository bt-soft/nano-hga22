/**
 * @file HgaDiagnostics.cpp
 * @brief A diagnosztikai információk gyűjtése és kiírása a soros porton.
 */
#include "HgaDiagnostics.h"

#ifdef __DEBUG__
#include "HgaSampling.h"
#include <Arduino.h>

namespace HgaDiagnostics {

struct Diagnostics {
    uint32_t durationMs;
    int32_t lowMax;
    int32_t highMax;
    uint32_t acMax;
    uint16_t lowDecisions;
    uint16_t highDecisions;
    uint16_t weakWindows;
    uint16_t clippedSamples;
    uint16_t invertedBytes;
    uint16_t compensatedBytes;
    uint16_t earlyBytes;
    uint16_t overflows;
    uint16_t queueFull;
    uint16_t adcBusy;
    uint16_t fullPhases[static_cast<uint8_t>(HgaSampling::Phase::COUNT)];
    uint16_t frames;
    uint16_t agcChanges;
    uint32_t agcEnergy;
    uint8_t agcIndex;
    uint8_t adcMin;
    uint8_t adcMax;
    uint8_t queuePeak;
#if HGA_AUTO_TUNE
    uint16_t lowFrequency;
#endif
    bool carrier;
#if HGA_AUTO_TUNE
    bool tuningAttempted;
    bool tuningConfirmed;
    bool tuningSearching;
#endif
};

struct FrameCounts {
    uint32_t inverted;
    uint32_t compensated;
    uint32_t early;
};

static Diagnostics diagnostics = {};
static Diagnostics diagnosticsReport = {};
static uint8_t byteHistory[3][8] = {};
static uint8_t byteHistoryCount[3] = {};
static FrameCounts frameCounts = {};
static FrameCounts frameCountsReport = {};
static uint32_t diagnosticsStartMs = 0;
static uint8_t diagnosticsLine = 0;

/**
 * @brief Inicializálja a diagnosztikai információkat.
 */
void begin() {
    diagnostics.adcMin = 255;
    diagnosticsStartMs = millis();
}

/**
 * @brief ADC mintavétel és a diagnosztikai információk frissítése.
 * @param value Az ADC mintavétel értéke.
 */
void sample(uint8_t value) {
    if (value < diagnostics.adcMin) {
        diagnostics.adcMin = value;
    }
    if (value > diagnostics.adcMax) {
        diagnostics.adcMax = value;
    }
    if (value == 0 || value == 255) {
        ++diagnostics.clippedSamples;
    }
}
/**
 * @brief Az alacsony és magas energia értékek frissítése a diagnosztikai információkban.
 * @param low Az alacsony energia érték.
 * @param high A magas energia érték.
 */
void energy(int32_t low, int32_t high) {

    if (low > diagnostics.lowMax) {
        diagnostics.lowMax = low;
    }
    if (high > diagnostics.highMax) {
        diagnostics.highMax = high;
    }

    int32_t level = low > high ? low : high;
    // Ha az energia szint alacsony, növelje a gyenge ablakok számlálóját.
    if (level < HGA_DECODER_ENERGY_THRESHOLD) {
        ++diagnostics.weakWindows;
    } else if (high > low) {
        // Ha a magas energia érték nagyobb, növelje a magas döntések számlálóját.
        ++diagnostics.highDecisions;
    } else {
        // Ha az alacsony energia érték nagyobb, növelje az alacsony döntések számlálóját.
        ++diagnostics.lowDecisions;
    }
}

/**
 * @brief Az AC energia érték frissítése a diagnosztikai információkban.
 * @param value Az AC energia érték.
 */
void acEnergy(uint32_t value) {
    if (value > diagnostics.acMax) {
        diagnostics.acMax = value;
    }
}

/**
 * @brief Az AGC állapotának rögzítése.
 * @param gainIndex Az aktuális erősítési fokozat.
 * @param averageEnergy A simított AC-energia.
 * @param changed Igaz, ha az erősítés most változott.
 */
void agc(uint8_t gainIndex, uint32_t averageEnergy, bool changed) {
    diagnostics.agcIndex = gainIndex;
    diagnostics.agcEnergy = averageEnergy;
    if (changed) {
        ++diagnostics.agcChanges;
    }
}

/**
 * @brief Túlfutás esemény kezelése.
 */
void overflow(bool queueFull, bool adcBusy, HgaSampling::Phase fullPhase) {
    ++diagnostics.overflows;
    if (queueFull) {
        ++diagnostics.queueFull;
        ++diagnostics.fullPhases[static_cast<uint8_t>(fullPhase)];
    }
    if (adcBusy) {
        ++diagnostics.adcBusy;
    }
}

/**
 * @brief Dekódolt bit feldolgozása és a keretszámlálók frissítése.
 * @param kind A dekóder típusa.
 * @param result A dekódolás eredménye.
 * @param byteValue Az elfogadott bájt.
 */
void decoded(HgaDecoderKind kind, HgaDecodeResult result, uint8_t byteValue) {
    if (result == HgaDecodeResult::NONE)
        return;

    uint8_t index = static_cast<uint8_t>(kind) - 1;
    switch (kind) {
        case HgaDecoderKind::INVERTED:
            ++diagnostics.invertedBytes;
            if (result == HgaDecodeResult::TIME)
                ++frameCounts.inverted;
            break;
        case HgaDecoderKind::COMPENSATED:
            ++diagnostics.compensatedBytes;
            if (result == HgaDecodeResult::TIME)
                ++frameCounts.compensated;
            break;
        case HgaDecoderKind::EARLY:
            ++diagnostics.earlyBytes;
            if (result == HgaDecodeResult::TIME)
                ++frameCounts.early;
            break;
    }
    if (byteHistoryCount[index] < 8) {
        byteHistory[index][byteHistoryCount[index]++] = byteValue;
    } else {
        for (uint8_t i = 1; i < 8; ++i) {
            byteHistory[index][i - 1] = byteHistory[index][i];
        }
        byteHistory[index][7] = byteValue;
    }
    if (result == HgaDecodeResult::TIME)
        ++diagnostics.frames;
}

/**
 * @brief Kiírja a bájttörténetet a soros porton.
 * @param bytes A bájtok tömbje.
 * @param count A bájtok száma.
 */
static void printByteHistory(const uint8_t *bytes, uint8_t count) {
    if (count == 0) {
        Serial.print('-');
        return;
    }
    for (uint8_t i = 0; i < count; ++i) {
        if (bytes[i] < 0x10) {
            Serial.print('0');
        }
        Serial.print(bytes[i], HEX);
    }
}

/**
 * @brief Szerviz függvény a diagnosztikai információk frissítéséhez és kiírásához.
 * @param now Az aktuális idő milliszekundumban.
 * @param carrier A vivőjel állapota.
 * @param lowFrequency Az alacsony frekvencia értéke.
 * @param tuningAttempted A hangolás próbálkozásának állapota.
 * @param tuningConfirmed A hangolás megerősítésének állapota.
 * @param tuningSearching A hangolás keresésének állapota.
 */
void service(uint32_t now, bool carrier, uint16_t lowFrequency, bool tuningAttempted, bool tuningConfirmed, bool tuningSearching) {
#if !HGA_AUTO_TUNE
    (void)lowFrequency;
    (void)tuningAttempted;
    (void)tuningConfirmed;
    (void)tuningSearching;
#endif

    // Ha eltelt egy másodperc, frissítse a diagnosztikai információkat.
    if (diagnosticsLine == 0 && now - diagnosticsStartMs >= 1000UL) {
        if (Serial.availableForWrite() < 63) {
            return;
        }

        diagnostics.durationMs = now - diagnosticsStartMs;
        diagnostics.carrier = carrier;
        diagnostics.queuePeak = HgaSampling::takeQueuePeak();

#if HGA_AUTO_TUNE
        diagnostics.lowFrequency = lowFrequency;
        diagnostics.tuningAttempted = tuningAttempted;
        diagnostics.tuningConfirmed = tuningConfirmed;
        diagnostics.tuningSearching = tuningSearching;
#endif
        diagnosticsReport = diagnostics;
        frameCountsReport = frameCounts;
        diagnostics = {};
        diagnostics.adcMin = 255;
        // Az AGC állapota a következő mérésig is érvényes marad.
        diagnostics.agcIndex = diagnosticsReport.agcIndex;
        diagnostics.agcEnergy = diagnosticsReport.agcEnergy;
        diagnosticsStartMs = now;

        Serial.println(F("----"));
        if (byteHistoryCount[0] != 0 || byteHistoryCount[1] != 0 || byteHistoryCount[2] != 0) {
            Serial.print(F("RX I="));
            printByteHistory(byteHistory[0], byteHistoryCount[0]);
            Serial.print(F(" C="));
            printByteHistory(byteHistory[1], byteHistoryCount[1]);
            Serial.print(F(" E="));
            printByteHistory(byteHistory[2], byteHistoryCount[2]);
            Serial.println();
        }
        memset(byteHistoryCount, 0, sizeof(byteHistoryCount));
        diagnosticsLine = 1;
    }

    // Ha nincs elég hely a sorban, várjon a következő alkalommal.
    if (diagnosticsLine == 0 || Serial.availableForWrite() < 63) {
        return;
    }

    // Kiírja a diagnosztikai információkat soronként.
    switch (diagnosticsLine++) {
        case 1:
            Serial.print(F("Mérés: ms="));
            Serial.print(diagnosticsReport.durationMs);
            Serial.print(F(" vivő="));
            Serial.print(diagnosticsReport.carrier);
            Serial.print(F(" AC-csúcs="));
            Serial.println(diagnosticsReport.acMax);
            break;
        case 2:
            Serial.print(F("ADC: min="));
            Serial.print(diagnosticsReport.adcMin);
            Serial.print(F(" max="));
            Serial.print(diagnosticsReport.adcMax);
            Serial.print(F(" szélső="));
            Serial.println(diagnosticsReport.clippedSamples);
            break;
        case 3:
            Serial.print(F("FSK-csúcs: alsó="));
            Serial.print(diagnosticsReport.lowMax);
            Serial.print(F(" felső="));
            Serial.println(diagnosticsReport.highMax);
            break;
        case 4:
            Serial.print(F("Ablak: alsó="));
            Serial.print(diagnosticsReport.lowDecisions);
            Serial.print(F(" felső="));
            Serial.print(diagnosticsReport.highDecisions);
            Serial.print(F(" gyenge="));
            Serial.println(diagnosticsReport.weakWindows);
            break;
        case 5:
            Serial.print(F("Bájt: ford.="));
            Serial.print(diagnosticsReport.invertedBytes);
            Serial.print(F(" komp.="));
            Serial.print(diagnosticsReport.compensatedBytes);
            Serial.print(F(" korai="));
            Serial.println(diagnosticsReport.earlyBytes);
            break;
        case 6:
            Serial.print(F("Túlcsordulás="));
            Serial.print(diagnosticsReport.overflows);
            Serial.print(F(" időtávirat="));
            Serial.println(diagnosticsReport.frames);
            break;
        case 7:
            Serial.print(F("Mintapuffer: max="));
            Serial.print(diagnosticsReport.queuePeak);
            Serial.print(F(" tele="));
            Serial.print(diagnosticsReport.queueFull);
            Serial.print(F(" ADC-foglalt="));
            Serial.println(diagnosticsReport.adcBusy);
            break;
        case 8:
            Serial.print(F("Tele: minta="));
            Serial.print(diagnosticsReport.fullPhases[static_cast<uint8_t>(HgaSampling::Phase::SAMPLES)]);
            Serial.print(F(" SNR="));
            Serial.print(diagnosticsReport.fullPhases[static_cast<uint8_t>(HgaSampling::Phase::SNR)]);
            Serial.print(F(" statusz="));
            Serial.print(diagnosticsReport.fullPhases[static_cast<uint8_t>(HgaSampling::Phase::HEADER)]);
            Serial.print(F(" ido="));
            Serial.println(diagnosticsReport.fullPhases[static_cast<uint8_t>(HgaSampling::Phase::TIME)]);
            break;
        case 9:
            Serial.print(F("Tele: datum="));
            Serial.print(diagnosticsReport.fullPhases[static_cast<uint8_t>(HgaSampling::Phase::DATE)]);
            Serial.print(F(" naplo="));
            Serial.print(diagnosticsReport.fullPhases[static_cast<uint8_t>(HgaSampling::Phase::DIAGNOSTICS)]);
            Serial.print(F(" egyeb="));
            Serial.println(diagnosticsReport.fullPhases[static_cast<uint8_t>(HgaSampling::Phase::OTHER)]);
            break;
        case 10:
            Serial.print(F("Dekóder: ford.="));
            Serial.print(frameCountsReport.inverted);
            Serial.print(F(", komp.="));
            Serial.print(frameCountsReport.compensated);
            Serial.print(F(", korai="));
            Serial.println(frameCountsReport.early);
            break;
        case 11:
            Serial.print(F("AGC: fokozat="));
            Serial.print(diagnosticsReport.agcIndex);
            Serial.print(F(" hang="));
            Serial.print(diagnosticsReport.agcEnergy);
            Serial.print(F(" valtas="));
            Serial.println(diagnosticsReport.agcChanges);
            break;
        case 12:
#if HGA_AUTO_TUNE
            Serial.print(F("Goetzel hangolás: alsó="));
            Serial.print(diagnosticsReport.lowFrequency);
            Serial.print(F(" felső="));
            Serial.print(diagnosticsReport.lowFrequency + HGA_HIGH_FREQUENCY_OFFSET_DEFAULT);
            Serial.print(F(" Hz mód="));
            if (diagnosticsReport.tuningConfirmed) {
                Serial.println(F("igazolt"));
            } else if (diagnosticsReport.tuningSearching) {
                Serial.println(F("keres"));
            } else {
                Serial.println(diagnosticsReport.tuningAttempted ? F("próba") : F("alap"));
            }
#endif
            diagnosticsLine = 0;
            break;
    }
}
} // namespace HgaDiagnostics
#endif
