#pragma once
/**
 * @file defines.h
 * @brief A HGA22-vevő firmware konfigurációs és definíciós fájlja.
 */

// Soros diagnosztika
#ifndef __DEBUG__
// #define __DEBUG__
#endif

// Teljes táviratok hexadecimális és ASCII naplózása a soros porton.
#ifndef HGA_TELEGRAM_LOG
#define HGA_TELEGRAM_LOG 1
#endif

#if defined(__DEBUG__) && HGA_TELEGRAM_LOG
#error A diagnosztika és a táviratnapló egyszerre nem engedélyezhető
#endif

// Debug módban 1 esetén csak a broadcast üzenetek és az elvesztésüket jelző sor jelenik meg.
#ifdef __DEBUG__
#ifndef HGA_DEBUG_BROADCAST_ONLY
#define HGA_DEBUG_BROADCAST_ONLY 0
#endif
#endif

// Az automatikus Goertzel-hangolás engedélyezése.
// HGA_AUTO_TUNE_ENABLED: engedélyezi a nyugalmi frekvencia keresését és nem a HGA_LOW_FREQUENCY_DEFAULT értékét használja.
// Ha a HGA_AUTO_TUNE_ENABLED 0, akkor a HGA_LOW_FREQUENCY_DEFAULT értékét használja az alacsony frekvenciához és az ebből számított magas frekvenciát.
#ifndef HGA_AUTO_TUNE_ENABLED
#define HGA_AUTO_TUNE_ENABLED 1
#endif

// HGA_TUNING_EEPROM_ENABLED: az EEPROM olvasás/írás engedélyezése az automatikus hangolás során.
//  - Ha HGA_AUTO_TUNE_ENABLED 1 és megtaláltuk az alapfrekvenciát, akkor azt le is menti az EEPROM-ba.
//     - Ha induláskor a megtalált frekvencia már az EEPROM-ban van, akkor azt nem írja újból le az EEPROM-ba, hanem egyből azt használja.
//  - Ha HGA_AUTO_TUNE_ENABLED 0, akkor az EEPROM-ban tárolt frekvencia kerül betöltésre és azt használja.
// Ha a HGA_TUNING_EEPROM_ENABLED 0, akkor az EEPROM-olvasás/írás nem történik meg.

#ifndef HGA_TUNING_EEPROM_ENABLED
#define HGA_TUNING_EEPROM_ENABLED 1
#endif

// Csak HGA_AUTO_TUNE_ENABLED=1 és HGA_TUNING_EEPROM_ENABLED=1 esetén van hatása.
// 1 értékkel kihagyja az EEPROM-ban mentett frekvencia betöltését, de nem indít azonnali keresést.
#ifndef HGA_TUNER_IGNORE_EEPROM
#define HGA_TUNER_IGNORE_EEPROM 0
#endif

// Lépcsős automatikus erősítésszabályozás (AGC) az U1D fokozaton.
// 0 esetén a maximális erősítés marad.
#ifndef HGA_AGC
#define HGA_AGC 1
#endif

// A gyengébb jelhez (pl. egy áthangolt  DCF-77 antennához)
// kísérletileg beállított Goertzel-energiaküszöb a gyengébb jelhez.
#define HGA_DECODER_ENERGY_THRESHOLD 20L

// A diagnosztikai adaptív döntésben a felső hang referenciaértékének százaléka.
// A 100 nem lazítja a döntést, a kisebb érték könnyíti a felső hang felismerését.
#define HGA_ADAPTIVE_RELAXATION_PERCENT 95

// Az automatikus hangoló normalizált csúcspontszámának küszöbe.
// Kisebb értékkel gyengébb jel is frekvenciajelöltté válhat.
#define HGA_AUTO_TUNE_SCORE_THRESHOLD 256UL

// Az alapértelmezett HGA22 alsó/nyugalmi frekvencia (Hz)
#define HGA_LOW_FREQUENCY_DEFAULT 1900

// Az alapértelmezett HGA22 frekvenciaeltolás (Hz)
#define HGA_HIGH_FREQUENCY_OFFSET_DEFAULT 340

// Az alapértelmezett HGA22 felső frekvencia (Hz)
// #define HGA_HIGH_FREQUENCY_DEFAULT (HGA_LOW_FREQUENCY_DEFAULT + HGA_HIGH_FREQUENCY_OFFSET_DEFAULT)

// Az AGC célhang-teljesítményének határai (a 40 mintás ablak négyzetösszegének egységében,
// a hang amplitúdója = sqrt(2 * érték / 40) ADC-lépés). Az alsó határ alatt nő, a felső fölött csökken az erősítés.
// 8000 ≈ 20, 16000 ≈ 28 lépés amplitúdó. Ez a sáv a tesztelt jelnél enged visszaszabályozást,
// de a korábbi beállításnál nagyobb erősítést tart meg; az ADC-levágást külön gyors védelem kezeli.
#define HGA_AGC_LOW_ENERGY 8000L
#define HGA_AGC_HIGH_ENERGY 16000L

// A Vcc mérésének intervalluma (ms)
#define HGA_VCC_MEASUREMENT_INTERVAL_MS (60 * 1000UL)

// A kijelző frissítésének intervalluma (ms)
#define HGA_DISPLAY_REFRESH_INTERVAL_MS (500UL)
