/**
 * @file HgaDiagnostics.cpp
 * @brief A diagnosztikai információk gyűjtése és kiírása a soros porton.
 */
#include "HgaDiagnostics.h"

#ifdef __DEBUG__
#include "HgaSampling.h"
#include <Arduino.h>

namespace HgaDiagnostics {

// Az aktuális másodperc diagnosztikai adatai
struct Diagnostics {
    int32_t lowMax;
    int32_t highMax;
    uint32_t acEnergyMax;
    uint32_t lowReference;
    uint32_t highReference;
    uint16_t overflows;
    uint16_t disagreements;
    uint16_t weakWindows;
    uint16_t decoderTotals[3];
    uint8_t agcIndex;
    uint8_t adcMin;
    uint8_t adcMax;
    uint8_t ratioMin;
    uint8_t ratioMax;
    uint8_t qualityMin;
    uint8_t qualityMax;
    uint8_t overflowReason;
    uint8_t overflowPhase;
    uint8_t queuePeak;
    uint16_t frequency;
    char tuning;
    bool carrier;
    bool hasRatio;
    bool hasQuality;
};

// A diagnosztikai adatok másodpercenkénti gyűjtéséhez használt struktúra
static Diagnostics diagnostics = {};
#if !HGA_DEBUG_BROADCAST_ONLY
// A soros port megjelenítése során használt diagnosztikai adatok
static Diagnostics diagnosticsReport = {};
#endif

// A diagnosztikai időzítő kezdőértéke
static uint32_t diagnosticsStartMs = 0;
static uint8_t reportStep = 0;
static uint16_t tuningSavedFrequency = 0;
static bool tuningSavePending = false;

// Broadcast keret diagnosztikai adatai
static uint8_t broadcastData[16];
static uint8_t broadcastLength = 0;
static uint8_t broadcastControl = 0;
static uint32_t broadcastMs = 0;
static uint16_t broadcastDropped = 0;
static bool broadcastSeen = false;
static bool broadcastPending = false;
static uint32_t broadcastAddressMs = 0;
static uint16_t broadcastAddressesPending = 0;
static uint8_t broadcastAddressControl = 0;
static uint8_t broadcastAddressLength = 0;
static bool broadcastAddressSeen = false;

uint16_t adaptiveEarlyDecoderAccumulated; // Az összesített sikeres korai adaptív dekóder számláló
uint16_t compensatedDecoderAccumulated;   // Az összesített sikeres kompenzált dekóder számláló
uint16_t earlyDecoderAccumulated;         // Az összesített sikeres korai dekóder számláló

/**
 * @brief Inicializálja a diagnosztikai információkat.
 */
void begin() {
    diagnostics.adcMin = 255;
    diagnostics.ratioMin = 100;
    diagnostics.qualityMin = 100;
    diagnosticsStartMs = millis();
}

/**
 * @brief ADC mintavétel és a diagnosztikai információk frissítése.
 * @param value Az ADC mintavétel értéke.
 */
void sample(uint8_t value) {
    diagnostics.adcMin = min(diagnostics.adcMin, value);
    diagnostics.adcMax = max(diagnostics.adcMax, value);
}

/**
 * @brief Az alacsony és magas energia értékek frissítése a diagnosztikai információkban.
 * @param low Az alacsony energia érték.
 * @param high A magas energia érték.
 * @param acEnergy Az ablak teljes váltakozó energiája.
 */
void energy(int32_t low, int32_t high, uint32_t acEnergy) {
    diagnostics.lowMax = max(diagnostics.lowMax, low);
    diagnostics.highMax = max(diagnostics.highMax, high);
    diagnostics.acEnergyMax = max(diagnostics.acEnergyMax, acEnergy);
    static uint8_t qualityTick = 0;
    if (++qualityTick < 8) {
        return;
    }
    qualityTick = 0;
    int32_t peak = max(low, high);
    if (peak < 200 || acEnergy == 0) {
        return;
    }
    uint8_t quality = static_cast<uint32_t>(peak) >= acEnergy * 20UL ? 100 : static_cast<uint32_t>(peak) * 5UL / acEnergy;
    diagnostics.qualityMin = min(diagnostics.qualityMin, quality);
    diagnostics.qualityMax = max(diagnostics.qualityMax, quality);
    diagnostics.hasQuality = true;
}

void decision(int32_t low, int32_t high, uint32_t lowReference, uint32_t highReference, bool adaptive, bool fixed) {
    diagnostics.lowReference = lowReference;
    diagnostics.highReference = highReference;
    int32_t peak = max(low, high);
    if (peak < HGA_DECODER_ENERGY_THRESHOLD) {
        ++diagnostics.weakWindows;
    } else if (adaptive != fixed) {
        ++diagnostics.disagreements;
    }
    if (peak < 200) {
        return;
    }
    uint32_t lowValue = low > 0 ? static_cast<uint32_t>(low) >> 4 : 0;
    uint32_t highValue = high > 0 ? static_cast<uint32_t>(high) >> 4 : 0;
    while (lowValue > 42949672UL || highValue > 42949672UL) {
        lowValue >>= 1;
        highValue >>= 1;
    }
    uint8_t ratio = highValue * 100UL / (lowValue + highValue);
    diagnostics.ratioMin = min(diagnostics.ratioMin, ratio);
    diagnostics.ratioMax = max(diagnostics.ratioMax, ratio);
    diagnostics.hasRatio = true;
}

/**
 * @brief Az AGC állapotának rögzítése.
 * @param gainIndex Az aktuális erősítési fokozat.
 */
void agc(uint8_t gainIndex) { diagnostics.agcIndex = gainIndex; }

/**
 * @brief Túlfutás esemény rögzítése.
 */
void overflow(uint8_t reason, uint8_t phase) {
    ++diagnostics.overflows;
    diagnostics.overflowReason |= reason;
    if (reason & 2) {
        diagnostics.overflowPhase = phase;
    }
}

/**
 * @brief Érvényes időtávirat dekóderenkénti számlálása.
 * @param kind A dekóder típusa.
 */
void decoded(HgaDecoderKind kind) {
    switch (kind) {
        case HgaDecoderKind::ADAPTIVE_EARLY:
            ++adaptiveEarlyDecoderAccumulated;
            break;
        case HgaDecoderKind::COMPENSATED:
            ++compensatedDecoderAccumulated;
            break;
        case HgaDecoderKind::EARLY:
            ++earlyDecoderAccumulated;
            break;
    }
}

void broadcastAddress(uint8_t control, uint8_t length, uint32_t now) {
    if (broadcastAddressSeen && now - broadcastAddressMs < 100UL
        && control == broadcastAddressControl && length == broadcastAddressLength) {
        return;
    }
    broadcastAddressMs = now;
    broadcastAddressControl = control;
    broadcastAddressLength = length;
    broadcastAddressSeen = true;
    if (broadcastAddressesPending != UINT16_MAX) {
        ++broadcastAddressesPending;
    } else if (broadcastDropped != UINT16_MAX) {
        ++broadcastDropped;
    }
}

void broadcast(uint8_t control, const uint8_t *data, uint8_t length, uint32_t now) {
    bool duplicate = broadcastSeen && now - broadcastMs < 100UL && control == broadcastControl && length == broadcastLength;
    for (uint8_t i = 0; duplicate && i < length; ++i) {
        duplicate = data[i] == broadcastData[i];
    }
    if (duplicate) {
        return;
    }
    if (broadcastPending) {
        ++broadcastDropped;
        return;
    }
    for (uint8_t i = 0; i < length; ++i) {
        broadcastData[i] = data[i];
    }
    broadcastControl = control;
    broadcastLength = length;
    broadcastMs = now;
    broadcastSeen = true;
    broadcastPending = true;
}

void tuningSaved(uint16_t lowFrequency) {
    tuningSavedFrequency = lowFrequency;
    tuningSavePending = true;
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
#if HGA_DEBUG_BROADCAST_ONLY
    (void)now;
    (void)carrier;
    (void)lowFrequency;
    (void)tuningAttempted;
    (void)tuningConfirmed;
    (void)tuningSearching;
#else
    if (reportStep == 0 && now - diagnosticsStartMs >= 1000UL) {
        diagnostics.carrier = carrier;
        diagnostics.frequency = lowFrequency;
        diagnostics.tuning = tuningSearching ? 'S' : tuningConfirmed ? 'C' : tuningAttempted ? 'P' : '-';
        diagnostics.queuePeak = HgaSampling::takeQueuePeak();
        diagnostics.decoderTotals[0] = adaptiveEarlyDecoderAccumulated;
        diagnostics.decoderTotals[1] = compensatedDecoderAccumulated;
        diagnostics.decoderTotals[2] = earlyDecoderAccumulated;
        diagnosticsReport = diagnostics;
        diagnostics = {};
        diagnostics.agcIndex = diagnosticsReport.agcIndex;
        diagnostics.adcMin = 255;
        diagnostics.ratioMin = 100;
        diagnostics.qualityMin = 100;
        diagnosticsStartMs = now;
        reportStep = 1;
    }
    if (reportStep == 0 && tuningSavePending && Serial.availableForWrite() >= 32) {
        Serial.print(F("EEPROM saved: "));
        Serial.print(tuningSavedFrequency);
        Serial.println(F(" Hz"));
        tuningSavePending = false;
        return;
    }
#endif
    if (reportStep == 0 && broadcastAddressesPending && Serial.availableForWrite() >= 32) {
        Serial.println(F("Broadcast cím: FF FF"));
        --broadcastAddressesPending;
        return;
    }
    if (reportStep == 0 && broadcastPending && Serial.availableForWrite() >= 32) {
        Serial.print(F("Broadcast: "));
        for (uint8_t i = 0; i < broadcastLength; ++i) {
            uint8_t b = broadcastData[i];
            Serial.write(b >= 0x20 && b <= 0x7E ? b : '.');
        }
        Serial.println();
        broadcastPending = false;
        return;
    }
    if (reportStep == 0 && broadcastDropped && Serial.availableForWrite() >= 32) {
        Serial.print(F("Elveszett broadcast: "));
        Serial.println(broadcastDropped);
        broadcastDropped = 0;
        return;
    }
#if !HGA_DEBUG_BROADCAST_ONLY
    if (reportStep == 0 || Serial.availableForWrite() < 32) {
        return;
    }

    // Egy lépés legfeljebb 32 bájtot ír, így nem vár a soros pufferre.
    switch (reportStep++) {
        case 1:
            Serial.print(F("AGC="));
            Serial.print(diagnosticsReport.agcIndex);
            Serial.print(F(" ADC="));
            Serial.print(diagnosticsReport.adcMin);
            Serial.print('-');
            Serial.print(diagnosticsReport.adcMax);
            break;
        case 2:
            Serial.print(F(" FSK="));
            Serial.print(diagnosticsReport.lowMax);
            Serial.print('/');
            Serial.print(diagnosticsReport.highMax);
            break;
        case 3:
            Serial.print(F(" AC="));
            Serial.print(diagnosticsReport.acEnergyMax);
            Serial.print(F(" R="));
            Serial.print(diagnosticsReport.hasRatio ? diagnosticsReport.ratioMin : 0);
            Serial.print('-');
            Serial.print(diagnosticsReport.ratioMax);
            break;
        case 4:
            Serial.print(F(" Q="));
            Serial.print(diagnosticsReport.hasQuality ? diagnosticsReport.qualityMin : 0);
            Serial.print('-');
            Serial.print(diagnosticsReport.qualityMax);
            Serial.print(F(" D="));
            Serial.print(diagnosticsReport.disagreements);
            Serial.print(F(" W="));
            Serial.print(diagnosticsReport.weakWindows);
            break;
        case 5:
            Serial.print(F(" F="));
            Serial.print(diagnosticsReport.frequency);
            Serial.print('/');
            Serial.print(diagnosticsReport.tuning);
            Serial.print(F(" Viv="));
            Serial.print(diagnosticsReport.carrier ? F("OK") : F("--"));
            break;
        case 6:
            Serial.print(F(" OVF="));
            Serial.print(diagnosticsReport.overflows);
            Serial.print('/');
            Serial.print(diagnosticsReport.overflowReason);
            Serial.print('/');
            Serial.print(diagnosticsReport.overflowPhase);
            Serial.print(F(" QP="));
            Serial.print(diagnosticsReport.queuePeak);
            break;
        case 7:
            Serial.print(F(" REF="));
            Serial.print(diagnosticsReport.lowReference);
            Serial.print('/');
            Serial.print(diagnosticsReport.highReference);
            break;
        case 8:
            Serial.print(F(" DEC=A:"));
            Serial.print(diagnosticsReport.decoderTotals[0]);
            Serial.print(F(" C:"));
            Serial.print(diagnosticsReport.decoderTotals[1]);
            break;
        case 9:
            Serial.print(F(" E:"));
            Serial.println(diagnosticsReport.decoderTotals[2]);
            reportStep = 0;
            break;
    }
#endif
}
} // namespace HgaDiagnostics
#endif
