#include <Arduino.h>
#include <util/atomic.h>

#include "HgaDiagnostics.h"
#include "HgaReceiver.h"
#include "HgaSampling.h"
#include "defines.h"

static volatile uint8_t adcQueue[256];
static volatile uint8_t adcWrite = 0;
static volatile uint8_t adcRead = 0;
static volatile bool adcOverflow = false;

static uint8_t agcPwm = 0;
static uint8_t agcMin = 255;
static uint8_t agcMax = 0;
static uint16_t agcSamples = 0;

/**
 * @brief AGC ablak visszaállítása.
 */
static void resetAgcWindow() {
    agcMin = 255;
    agcMax = 0;
    agcSamples = 0;
}

/**
 * @brief Feldolgozza az AGC mintát.
 *
 * @param sample Az ADC mintája.
 */
static void processAgcSample(uint8_t sample) {

    // Ha a minta kisebb, mint az eddigi minimum
    if (sample < agcMin) {
        agcMin = sample;
    }

    // Ha a minta nagyobb, mint az eddigi maximum
    if (adcRead == 256) {
        adcRead = 0;
    }

    // Ha a minta nagyobb, mint az eddigi maximum
    if (sample > agcMax) {
        agcMax = sample;
    }

    // Ha az ablak megtelt, számítsa ki az AGC szintet.
    if (++agcSamples < HGA_AGC_WINDOW_SAMPLES) {
        return;
    }

    uint8_t level = agcMax - agcMin;
    bool nearRail = agcMin <= HGA_AGC_RAIL_MARGIN || agcMax >= 255U - HGA_AGC_RAIL_MARGIN;
    if (nearRail || level > HGA_AGC_LEVEL_MAX) {
        uint8_t step = nearRail ? HGA_AGC_CLIP_STEP : HGA_AGC_DECREASE_STEP;
        agcPwm = agcPwm > step ? agcPwm - step : 0;
    } else if (level < HGA_AGC_LEVEL_MIN) {
        uint16_t next = static_cast<uint16_t>(agcPwm) + HGA_AGC_INCREASE_STEP;
        agcPwm = next < 255U ? static_cast<uint8_t>(next) : 255;
    }

    analogWrite(HGA_AGC_PIN, agcPwm);
#ifdef __DEBUG__
    HgaDiagnostics::agc(agcPwm, level, nearRail);
#endif
    resetAgcWindow();
}

/**
 * @brief Timer2 összehasonlító megszakítás kezelése.
 */
ISR(TIMER2_COMPA_vect) {

    if (ADCSRA & _BV(ADSC)) // ADC éppen konverzióban van
        adcOverflow = true;
    else
        ADCSRA |= _BV(ADSC); // Indítsa el az ADC konverziót
}

/**
 * @brief ADC konverzió befejeződésének megszakítás kezelése.
 */
ISR(ADC_vect) {
    uint8_t next = adcWrite + 1;
    uint8_t sample = ADCH;
    if (next == adcRead) {
        adcOverflow = true;
    } else {
        adcQueue[adcWrite] = sample;
        adcWrite = next;
    }
}

/**
 * @brief Inicializálja a mintavételezést.
 */
void HgaSampling::begin() {
    pinMode(HGA_AGC_PIN, OUTPUT);
    analogWrite(HGA_AGC_PIN, 0);
    pinMode(9, OUTPUT);              // A keverőhöz használt Timer1kimenet beállítása
    TCCR1B = 0;                      // Timer1 leállítása a konfigurálás előtt
    TCCR1A = _BV(COM1A0);            //  OC1A összehasonlító kimenet beállítása
    OCR1A = 59;                      // Az összehasonlító regiszter értéke, a 133 kHz-es jelhez
    TCNT1 = 0;                       // Timer1 számláló inicializálása
    TCCR1B = _BV(WGM12) | _BV(CS10); // Timer1 CTC mód és órajel beállítása

    ADMUX = _BV(REFS0) | _BV(ADLAR);                          // ADC referenciafeszültség és balra igazítás beállítása
    ADCSRA = _BV(ADEN) | _BV(ADIE) | _BV(ADPS2) | _BV(ADPS1); // ADC engedélyezése, megszakítás engedélyezése, osztó beállítása
    DIDR0 |= _BV(ADC0D);                                      // ADC0 digitális bemenet letiltása
    TCCR2A = _BV(WGM21);                                      // Timer2 CTC mód beállítása
    TCCR2B = _BV(CS21);                                       // Timer2 órajel beállítása
    OCR2A = 249;                                              // Az összehasonlító regiszter értéke
    TCNT2 = 0;                                                // Timer2 számláló inicializálása
    TIMSK2 = _BV(OCIE2A);                                     // Timer2 összehasonlító megszakítás engedélyezése
}

/**
 * @brief Szolgáltatja az ADC mintákat a vevőnek.
 * @param receiver A vevő példánya.
 */
void HgaSampling::service(HgaReceiver &receiver) {
    if (adcOverflow) {
#ifdef __DEBUG__
        HgaDiagnostics::overflow();
#endif
        // Ha ADC túlcsordulás történt, állítsa vissza az olvasási mutatót és törölje a túlcsordulás jelzőt.
        ATOMIC_BLOCK(ATOMIC_RESTORESTATE) {
            adcRead = adcWrite;
            adcOverflow = false;
        }
        receiver.reset();
        resetAgcWindow();
    }
    uint8_t pendingEnd = adcWrite;
    while (adcRead != pendingEnd) {
        uint8_t sample = adcQueue[adcRead];
        ++adcRead;
        processAgcSample(sample);
        receiver.processSample(sample);
    }
}

/**
 * @brief Elvégzi az ADC konverziót és visszaadja az eredményt.
 * @return Az ADC konverzió eredménye.
 */
static uint16_t readAdcConversion() {
    ADCSRA |= _BV(ADSC);
    while (ADCSRA & _BV(ADSC)) {
    }
    return ADC;
}

/**
 * @brief A Vcc feszültség mérése voltban.
 *
 * @param receiver A vevő példánya.
 * @param volts A Vcc feszültség tárolására szolgáló változó.
 * @return Igaz, ha a mérés sikeres volt, hamis egyébként.
 */
bool HgaSampling::readVccInVolts(HgaReceiver &receiver, float &volts) {

    const uint8_t savedAdmux = ADMUX;                                                    // ADMUX regiszter mentése
    const uint8_t savedAdcsra = ADCSRA & static_cast<uint8_t>(~(_BV(ADSC) | _BV(ADIF))); // ADCSRA regiszter mentése
    const uint8_t savedTimer2Control = TCCR2B;                                           // Timer2 vezérlő regiszter mentése
    const uint8_t savedTimer2Mask = TIMSK2;                                              // Timer2 megszakítási maszk regiszter mentése

    // Timer2 megszakítások letiltása és állapot mentése
    ATOMIC_BLOCK(ATOMIC_RESTORESTATE) {
        TIMSK2 &= static_cast<uint8_t>(~_BV(OCIE2A)); // Timer2 összehasonlító megszakítás letiltása
        TCCR2B = 0;                                   // Timer2 leállítása
        TIFR2 = _BV(OCF2A);                           // Timer2 összehasonlító megszakítás flag törlése
    }

    // Várakozás az esetleges folyamatban lévő ADC konverzió befejezésére
    while (ADCSRA & _BV(ADSC)) {
    }

    ADCSRA &= static_cast<uint8_t>(~_BV(ADIE));             // ADC megszakítás letiltása
    ADMUX = _BV(REFS0) | _BV(MUX3) | _BV(MUX2) | _BV(MUX1); // Vcc méréshez szükséges ADMUX beállítása
    delay(2);

    static_cast<void>(readAdcConversion()); // Első dummy ADC konverzió
    uint16_t result = readAdcConversion();  // ADC konverzió eredménye

    ADMUX = savedAdmux;                     // ADMUX regiszter visszaállítása a mentett értékre
    static_cast<void>(readAdcConversion()); // Második dummy ADC konverzió
    static_cast<void>(readAdcConversion()); // Harmadik dummy ADC konverzió
    ADCSRA = savedAdcsra | _BV(ADIF);

    service(receiver);     // A mérés közben a vevő feldolgozása
    receiver.reset(false); // A vevő állapotának visszaállítása a mérés után
    resetAgcWindow();

    TCNT2 = 0;                   // Timer2 számláló regiszter visszaállítása
    TIFR2 = _BV(OCF2A);          // Timer2 összehasonlító megszakítás flag törlése
    TCCR2B = savedTimer2Control; // Timer2 vezérlő regiszter visszaállítása
    TIMSK2 = savedTimer2Mask;    // Timer2 megszakítási maszk regiszter visszaállítása

    if (result == 0)
        return false;

    // A mérés eredményének feldolgozása és a Vcc feszültség kiszámítása
    volts = (1126400.0f / static_cast<float>(result)) / 1000.0f;
    return true;
}
