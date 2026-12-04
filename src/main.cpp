/**
 * @file main.cpp
 * @brief A HGA22-vevő
 */
#include <Arduino.h>

#include "HgaDiagnostics.h"
#include "HgaDisplay.h"
#include "HgaReceiver.h"
#include "HgaSampling.h"
#include "defines.h"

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
#ifdef __DEBUG__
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
    HgaSampling::service(receiver);

    uint32_t now = millis();
    if (!vccMeasured || static_cast<uint32_t>(now - lastVccMeasurementMs) >= 60000UL) {
        lastVccMeasurementMs = now;
        vccMeasured = true;
        vccValid = HgaSampling::readVccInVolts(receiver, vccVolts);
        now = millis();
    }
    receiver.advanceClock(now);

#ifdef __DEBUG__
    {
        HgaSampling::PhaseScope phase(HgaSampling::Phase::DIAGNOSTICS);
        HgaDiagnostics::service(now, receiver.carrierPresent(), receiver.lowFrequency(), receiver.tuningAttempted(), receiver.tuningConfirmed(now), receiver.tuningSearching(now));
    }
#endif

    static uint32_t lastDisplay = 0;
    if (static_cast<uint32_t>(now - lastDisplay) >= 50) {
        lastDisplay = now;
        HgaDisplay::draw(now, receiver, vccVolts, vccValid);
    }

    receiver.servicePendingCalibrationSave();
}
