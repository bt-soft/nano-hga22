/**
 * @file HgaSampling.cpp
 * @brief Az ADC mintavételezés kezelése
 */
#include <Arduino.h>
#include <util/atomic.h>

#include "HgaAgc.h"
#include "HgaDiagnostics.h"
#include "HgaReceiver.h"
#include "HgaSampling.h"
#include "defines.h"

// A Vcc méréshez a belső bandgap-referencia és az ADC 1024 lépésének szorzata millivoltban.
//   -> 1126400 = 1100 mV × 1024 lépés.
// Az ADMUX úgy van beállítva, hogy az ADC bemenete a belső referencia legyen, míg a feszültségreferencia a Vcc.
// Képlet: Vcc = (1,1 V × 1024 × 1000) / ADC_eredmény  = 1126400.0f / ADC_eredmény
#define HGA_VCC_BANDGAP_ADC_MILLIVOLT 1126400UL
#define HGA_ADC_OVERFLOW_BUSY (static_cast<uint8_t>(1))
#define HGA_ADC_OVERFLOW_FULL (static_cast<uint8_t>(2))

// ADC mintavételezési sor és vezérlő változók.
static volatile uint8_t adcQueue[256];
static volatile uint8_t adcWrite = 0;
static volatile uint8_t adcRead = 0;
static volatile uint8_t adcOverflow = 0;
#ifdef __DEBUG__
static volatile uint8_t adcQueuePeak = 0;
volatile HgaSampling::Phase HgaSampling::currentPhase = HgaSampling::Phase::OTHER;
static volatile HgaSampling::Phase queueFullPhase = HgaSampling::Phase::OTHER;
#endif

/**
 * @brief Timer2 összehasonlító megszakítás kezelése.
 */
ISR(TIMER2_COMPA_vect) {

    if (ADCSRA & _BV(ADSC)) { // ADC éppen konverzióban van
        adcOverflow |= HGA_ADC_OVERFLOW_BUSY;
    } else {
        ADCSRA |= _BV(ADSC); // Az ADC konverzió indítása
    }
}

/**
 * @brief ADC konverzió befejeződésének megszakítás kezelése.
 */
ISR(ADC_vect) {

    // A következő írási pozíció kiszámítása
    uint8_t next = adcWrite + 1;

    // Az ADC mintavételezéshez a következő pozíció kiszámítása
    uint8_t sample = ADCH;

    // Ellenőrizzük, hogy a következő pozíció nem ütközik-e az olvasási pozícióval
    if (next == adcRead) {
#ifdef __DEBUG__
        if (!(adcOverflow & HGA_ADC_OVERFLOW_FULL)) {
            queueFullPhase = HgaSampling::currentPhase;
        }
#endif
        // Ha a sor tele van, jelöljük a túlcsordulást
        adcOverflow |= HGA_ADC_OVERFLOW_FULL;
    } else {
        // Ha a sor nem tele, írjuk be az új mintát és frissítsük az írási pozíciót.
        adcQueue[adcWrite] = sample;
        adcWrite = next;
#ifdef __DEBUG__
        uint8_t queued = static_cast<uint8_t>(next - adcRead);
        if (queued > adcQueuePeak) {
            adcQueuePeak = queued;
        }
#endif
    }
}

/**
 * @brief Inicializálja a mintavételezést.
 */
void HgaSampling::begin() {

    // Mindhárom AGC visszacsatolási ág bekapcsolása a maximális erősítéshez.
    HgaAgc::applyGain(HGA_AGC_MAX_GAIN_INDEX);

    // Timer1 konfigurálása a keverő jelhez.
    pinMode(9, OUTPUT);              // A keverőhöz használt Timer1kimenet beállítása
    TCCR1B = 0;                      // Timer1 leállítása a konfigurálás előtt
    TCCR1A = _BV(COM1A0);            // OC1A összehasonlító kimenet beállítása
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
#ifdef __DEBUG__
    PhaseScope phase(Phase::SAMPLES);
#endif
    if (adcOverflow) {
        uint8_t overflow;
#ifdef __DEBUG__
        Phase fullPhase;
#endif
        // Ha ADC túlcsordulás történt, állítsa vissza az olvasási mutatót és törölje a túlcsordulás jelzőt.
        ATOMIC_BLOCK(ATOMIC_RESTORESTATE) {
            overflow = adcOverflow;
#ifdef __DEBUG__
            fullPhase = queueFullPhase;
#endif
            adcRead = adcWrite;
            adcOverflow = 0;
        }
#ifdef __DEBUG__
        HgaDiagnostics::overflow((overflow & HGA_ADC_OVERFLOW_FULL) != 0, (overflow & HGA_ADC_OVERFLOW_BUSY) != 0, fullPhase);
#else
        (void)overflow;
#endif
        receiver.reset(true, false);
    }

    uint8_t pendingEnd = adcWrite;
    while (adcRead != pendingEnd) {
        // Feldolgozzuk az összes függőben lévő mintát a sorban.
        uint8_t sample = adcQueue[adcRead];
        ++adcRead;
        receiver.processSample(sample);
    }
}

#ifdef __DEBUG__
/**
 * @brief Visszaadja az ADC sor csúcsértékét.
 * @return Az ADC sor csúcsértéke.
 */
uint8_t HgaSampling::takeQueuePeak() {
    uint8_t peak;
    ATOMIC_BLOCK(ATOMIC_RESTORESTATE) {
        peak = adcQueuePeak;
        adcQueuePeak = static_cast<uint8_t>(adcWrite - adcRead);
    }
    return peak;
}
#endif

/**
 * @brief Elvégzi az ADC konverziót és visszaadja az eredményt.
 * @return Az ADC konverzió eredménye.
 */
static uint16_t readAdcConversion() {
    ADCSRA |= _BV(ADSC); // ADC konverzió indítása

    // Várakozás az ADC konverzió befejezésére
    while (ADCSRA & _BV(ADSC)) {
    }

    // ADC konverzió eredményének visszaadása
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

    TCNT2 = 0;                   // Timer2 számláló regiszter visszaállítása
    TIFR2 = _BV(OCF2A);          // Timer2 összehasonlító megszakítás flag törlése
    TCCR2B = savedTimer2Control; // Timer2 vezérlő regiszter visszaállítása
    TIMSK2 = savedTimer2Mask;    // Timer2 megszakítási maszk regiszter visszaállítása

    if (result == 0) {
        return false;
    }

    // A mérés eredményének feldolgozása és a Vcc feszültség kiszámítása
    volts = (static_cast<float>(HGA_VCC_BANDGAP_ADC_MILLIVOLT) / static_cast<float>(result)) / 1000.0f;
    return true;
}
