#pragma once
/**
 * @file defines.h
 * @brief A HGA22-vevő firmware konfigurációs és definíciós fájlja.
 */

// Soros diagnosztika
#ifndef __DEBUG__
#define __DEBUG__
#endif

// A gyengébb jelhez (pl. egy áthangolt  DCF-77 antennához)
// kísérletileg beállított Goertzel-energiaküszöb a gyengébb jelhez.
#define HGA_DECODER_ENERGY_THRESHOLD 20L

// Az adaptív döntés lazítási faktora az inverz és kompenzált dekóderekhez.
// Ez egy reciprok érték (0-100 tartomány), mely azt mutatja, hogy az adaptív döntés
// mennyire kellene lazábbnak lennie. Nagyobb érték = lazább döntés.
// 0 = teljesen lazított (csak rögzített kompenzált döntést használ),
// 100 = eredeti adaptív döntés (nincs lazítás).
// Javasolt: 85-95 (8-15% lazítás).
#define HGA_ADAPTIVE_RELAXATION_PERCENT 95

// Az automatikus hangoló normalizált csúcspontszámának küszöbe.
// Kisebb értékkel gyengébb jel is frekvenciajelöltté válhat.
#define HGA_AUTO_TUNE_SCORE_THRESHOLD 256UL

// Automatikus Goertzel-hangolás: az egyes Nano-példányok és az analóg alkatrészek
// eltérései miatt a használható frekvenciapár készülékenként eltérhet. A hangolást
// csak egy érvényes időtávirat erősíti meg; az így megerősített alsó frekvencia EEPROM-ba kerül.
//
// A HGA_AUTO_TUNE 0 esetén a HGA_LOW_FREQUENCY_DEFAULT és HGA_HIGH_FREQUENCY_OFFSET_DEFAULT-al
// számolt felső frekvenciapár marad rögzítve.
#ifndef HGA_AUTO_TUNE
#define HGA_AUTO_TUNE 1
#endif

// Az alapértelmezett HGA22 alsó/nyugalmi frekvencia (Hz)
#define HGA_LOW_FREQUENCY_DEFAULT 1900

// Az alapértelmezett HGA22 frekvenciaeltolás (Hz)
#define HGA_HIGH_FREQUENCY_OFFSET_DEFAULT 340

// Az alapértelmezett HGA22 felső frekvencia (Hz)
// #define HGA_HIGH_FREQUENCY_DEFAULT (HGA_LOW_FREQUENCY_DEFAULT + HGA_HIGH_FREQUENCY_OFFSET_DEFAULT)

// Ha új Nanót használsz akkor érdemes a HGA_TUNER_FORCE_SEARCH-t 1-re állítani az első indításkor.
// 1 esetén az indulás figyelmen kívül hagyja az esetlegesen az EEPROM-ba mentett frekvenciahangolást, és új keresést indít.
// Új érvényes távirat után az új frekvenciát elmenti; utána állítsd vissza 0-ra.
#ifndef HGA_TUNER_FORCE_SEARCH
#define HGA_TUNER_FORCE_SEARCH 0
#endif

// Lépcsős automatikus erősítésszabályozás (AGC) az U1D fokozaton.
// 0 esetén a maximális erősítés marad.
#ifndef HGA_AGC
#define HGA_AGC 1
#endif

// Az AGC célhang-teljesítményének határai (a 40 mintás ablak négyzetösszegének egységében,
// a hang amplitúdója = sqrt(2 * érték / 40) ADC-lépés). Az alsó határ alatt nő, a felső fölött csökken az erősítés.
// 8000 ≈ 20, 16000 ≈ 28 lépés amplitúdó. Ez a sáv a tesztelt jelnél enged visszaszabályozást,
// de a korábbi beállításnál nagyobb erősítést tart meg; az ADC-levágást külön gyors védelem kezeli.
#define HGA_AGC_LOW_ENERGY 8000L
#define HGA_AGC_HIGH_ENERGY 16000L

// A Nano/ATmega328Psoros port sebessége.
#define HGA_SERIAL_BAUD 115200UL

// A Vcc mérésének intervalluma (ms)
#define HGA_VCC_MEASUREMENT_INTERVAL_MS (60 * 1000UL)

// A kijelző frissítésének intervalluma (ms)
#define HGA_DISPLAY_REFRESH_INTERVAL_MS (500UL)
