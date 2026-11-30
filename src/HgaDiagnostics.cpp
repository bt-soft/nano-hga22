/**
 * @file HgaDiagnostics.cpp
 * @brief A diagnosztikai információk gyűjtése és kiírása a soros porton.
 */
#include "HgaDiagnostics.h"

#ifdef __DEBUG__
#include <Arduino.h>
#include "HgaSampling.h"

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
    uint16_t normalBytes;
    uint16_t invertedBytes;
    uint16_t compensatedBytes;
    uint16_t earlyBytes;
    uint16_t overflows;
    uint16_t queueFull;
    uint16_t adcBusy;
    uint16_t fullPhases[static_cast<uint8_t>(HgaSampling::Phase::COUNT)];
    uint16_t frames;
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
    uint32_t normal;
    uint32_t inverted;
    uint32_t compensated;
    uint32_t early;
};

static Diagnostics diagnostics = {};
static Diagnostics diagnosticsReport = {};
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
 */
void decoded(HgaDecoderKind kind, HgaDecodeResult result) {
    if (result == HgaDecodeResult::NONE)
        return;

    switch (kind) {
        case HgaDecoderKind::NORMAL:
            ++diagnostics.normalBytes;
            if (result == HgaDecodeResult::TIME)
                ++frameCounts.normal;
            break;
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
    if (result == HgaDecodeResult::TIME)
        ++diagnostics.frames;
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
    if (diagnosticsLine == 0 && static_cast<uint32_t>(now - diagnosticsStartMs) >= 1000UL) {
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
        diagnosticsStartMs = now;
        diagnosticsLine = 1;
    }

    // Ha nincs elég hely a sorban, várjon a következő alkalommal.
    if (diagnosticsLine == 0 || Serial.availableForWrite() < 63) {
        return;
    }

    // Kiírja a diagnosztikai információkat soronként.
    switch (diagnosticsLine++) {
        case 1:
            Serial.println(F("----"));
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
            Serial.print(F("Bájt: normál="));
            Serial.print(diagnosticsReport.normalBytes);
            Serial.print(F(" ford.="));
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
            Serial.print(diagnosticsReport.fullPhases[static_cast<uint8_t>(HgaSampling::Phase::STATUS)]);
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
            Serial.print(F("Dekóder: normál="));
            Serial.print(frameCountsReport.normal);
            Serial.print(F(", ford.="));
            Serial.print(frameCountsReport.inverted);
            Serial.print(F(", komp.="));
            Serial.print(frameCountsReport.compensated);
            Serial.print(F(", korai="));
            Serial.println(frameCountsReport.early);
#if !HGA_AUTO_TUNE
            diagnosticsLine = 0;
#endif
            break;
#if HGA_AUTO_TUNE
        case 11:
            Serial.print(F("Goetzel hangolás: alsó="));
            Serial.print(diagnosticsReport.lowFrequency);
            Serial.print(F(" felső="));
            Serial.print(diagnosticsReport.lowFrequency + 340U);
            Serial.print(F(" Hz mód="));
            if (diagnosticsReport.tuningConfirmed) {
                Serial.println(F("igazolt"));
            } else if (diagnosticsReport.tuningSearching) {
                Serial.println(F("keres"));
            } else {
                Serial.println(diagnosticsReport.tuningAttempted ? F("próba") : F("alap"));
            }
            diagnosticsLine = 0;
            break;
#endif
    }
}
} // namespace HgaDiagnostics
#endif
