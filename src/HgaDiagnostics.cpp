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
    uint16_t frames;
    uint16_t overflows;
    uint8_t agcIndex;
    uint8_t adcMin;
    uint8_t adcMax;
    bool carrier;
};

// A diagnosztikai adatok másodpercenkénti gyűjtéséhez használt struktúra
static Diagnostics diagnostics = {};
// A soros port megjelenítése során használt diagnosztikai adatok
static Diagnostics diagnosticsReport = {};

// A diagnosztikai időzítő kezdőértéke
static uint32_t diagnosticsStartMs = 0;

uint16_t framesAccumulated;             // Az összes dekóder által vett táviratok száma
uint16_t timeAcceptedCount;             // Az óra frissítésének száma (az aktuális másodpercben)
uint16_t timeAcceptedAccumulated;       // Az óra frissítésének száma (akkumulált)
uint16_t invertedDecoderAccumulated;    // Az összesített sikeres invertált dekóder számláló
uint16_t compensatedDecoderAccumulated; // Az összesített sikeres kompenzált dekóder számláló
uint16_t earlyDecoderAccumulated;       // Az összesített sikeres korai dekóder számláló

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
}

/**
 * @brief Az AGC állapotának rögzítése.
 * @param gainIndex Az aktuális erősítési fokozat.
 */
void agc(uint8_t gainIndex) { diagnostics.agcIndex = gainIndex; }

/**
 * @brief Túlfutás esemény rögzítése.
 */
void overflow() { ++diagnostics.overflows; }

/**
 * @brief Dekódolt bit feldolgozása és a keretszámlálók frissítése.
 * @param kind A dekóder típusa.
 * @param result A dekódolás eredménye.
 */
void decoded(HgaDecoderKind kind, HgaDecodeResult result) {
    if (result == HgaDecodeResult::TIME) {
        ++diagnostics.frames;
        ++framesAccumulated;
        switch (kind) {
            case HgaDecoderKind::INVERTED:
                ++invertedDecoderAccumulated;
                break;
            case HgaDecoderKind::COMPENSATED:
                ++compensatedDecoderAccumulated;
                break;
            case HgaDecoderKind::EARLY:
                ++earlyDecoderAccumulated;
                break;
        }
    }
}

/**
 * @brief Az óra frissítésének rögzítése.
 */
void acceptedTime() {
    ++timeAcceptedCount;
    ++timeAcceptedAccumulated;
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
    if (now - diagnosticsStartMs >= 1000UL) {
        if (Serial.availableForWrite() < 32) {
            return;
        }

        diagnostics.carrier = carrier;
        diagnosticsReport = diagnostics;

        // Reset
        diagnostics.lowMax = 0;
        diagnostics.highMax = 0;
        diagnostics.acEnergyMax = 0;
        diagnostics.frames = 0;
        diagnostics.overflows = 0;
        diagnostics.adcMin = 255;
        diagnostics.adcMax = 0;
        timeAcceptedCount = 0;
        diagnosticsStartMs = now;

        // Kompakt kimeneti formátum
        Serial.print(F("AGC="));
        Serial.print(diagnosticsReport.agcIndex);

        Serial.print(F(" ADC="));
        Serial.print(diagnosticsReport.adcMin);
        Serial.print(F("-"));
        Serial.print(diagnosticsReport.adcMax);

        Serial.print(F(" FSK="));
        Serial.print(diagnosticsReport.lowMax);
        Serial.print(F("/"));
        Serial.print(diagnosticsReport.highMax);

        Serial.print(F(" AC="));
        Serial.print(diagnosticsReport.acEnergyMax);

        Serial.print(F(" OVF="));
        Serial.print(diagnosticsReport.overflows);
        Serial.print(F(" Viv="));
        Serial.print(diagnosticsReport.carrier ? F("OK") : F("--"));

        Serial.print(F(" FRM="));
        Serial.print(diagnosticsReport.frames);
        Serial.print(F("/"));
        Serial.print(timeAcceptedAccumulated);
        Serial.print(F(" DEC=I:"));
        Serial.print(invertedDecoderAccumulated);
        Serial.print(F(" C:"));
        Serial.print(compensatedDecoderAccumulated);
        Serial.print(F(" E:"));
        Serial.println(earlyDecoderAccumulated);
    }
}
} // namespace HgaDiagnostics
#endif
