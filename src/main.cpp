/**
 * @file main.cpp
 * @brief HGA22-vevő
 */
#include <Arduino.h>

#include "HgaDiagnostics.h"
#include "HgaDisplay.h"
#include "HgaReceiver.h"
#include "HgaSampling.h"
#include "HgaTelegramLogger.h"
#include "defines.h"

// A Nano/ATmega328Psoros port sebessége.
#define HGA_SERIAL_BAUD 115200UL

// A HGA22-vevő példánya
static HgaReceiver receiver;

// Feszültségméréshez szükséges változók
static float vccVolts = 0.0f;
static bool vccValid = false;
static bool vccMeasured = false;
static uint32_t lastVccMeasurementMs = 0;

/**
 * @brief Inicializálja a HGA22-vevőt, a mintavételezést, a kijelzőt és a diagnosztikát.
 */
void setup() {
#if defined(__DEBUG__) || HGA_TELEGRAM_LOG
    Serial.begin(HGA_SERIAL_BAUD);
#endif
    receiver.begin();
    HgaSampling::begin();
    HgaDisplay::begin();
#ifdef __DEBUG__
    HgaDiagnostics::begin();
#endif
}

/**
 * @brief A fő programciklus, amely kezeli a mintavételezést, az óra előrehaladását, a Vcc mérését és a kijelző frissítését.
 */
void loop() {

    // A mintavételezés kezelése
    HgaSampling::service(receiver);

    uint32_t now = millis();
    // Az esedékes Vcc-mérés távirat vételénél a következő vételi szünetig vár.
    if ((!vccMeasured || now - lastVccMeasurementMs >= HGA_VCC_MEASUREMENT_INTERVAL_MS)
        && receiver.canMeasureVcc(now)) {
        lastVccMeasurementMs = now;
        vccMeasured = true;
        vccValid = HgaSampling::readVccInVolts(receiver, vccVolts);
        now = millis();
    }
    // Az óra előrehaladása a jelenlegi idő szerint
    receiver.advanceClock(now);

#ifdef __DEBUG__
    {
        // A diagnosztikai fázis kezelése
        HgaSampling::PhaseScope phase(HgaSampling::Phase::DIAGNOSTICS);
        // A diagnosztikai információk frissítése
        HgaDiagnostics::service(now, receiver.carrierPresent(), receiver.lowFrequency(), receiver.tuningAttempted(), receiver.tuningConfirmed(now), receiver.tuningSearching(now));
    }
#endif
#if HGA_TELEGRAM_LOG
    HgaTelegramLogger::service();
#endif

    static uint32_t lastDisplay = 0;
    // A kijelző frissítése x ms-onként (HGA_DISPLAY_REFRESH_INTERVAL_MS)
    if (now - lastDisplay >= HGA_DISPLAY_REFRESH_INTERVAL_MS) {
        lastDisplay = now;
        // A kijelző frissítése
        HgaDisplay::draw(now, receiver, vccVolts, vccValid);
    }

    receiver.servicePendingCalibrationSave();
}
