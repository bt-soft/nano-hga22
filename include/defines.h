#pragma once
/**
 * @file defines.h
 * @brief A HGA22-vevő firmware konfigurációs és definíciós fájlja.
 */

// Soros diagnosztika
#ifndef __DEBUG__
#define __DEBUG__
#endif

// A gyengébb jelhez (áthangolt  DCF-77 antennához)
// kísérletileg beállított Goertzel-energiaküszöb a gyengébb jelhez.
#define HGA_DECODER_ENERGY_THRESHOLD 30L

// Az automatikus hangoló normalizált csúcspontszámának küszöbe.
// Kisebb értékkel gyengébb jel is frekvenciajelöltté válhat.
#define HGA_AUTO_TUNE_SCORE_THRESHOLD 256UL

// Automatikus Goertzel hangolás: A Nano-k órajelének eltérése miatt
// a lekevert hangfrekvenciák eltérhetnek, ezért a Goertzel frekvenciák automatikusan hangolódnak.
// Az eredeti Nano már 1900/2240 Hz-en vett időtáviratot.
// A másiknál a firmware 2100/2440 Hz-re hangolt, és utána vett időtáviratot.
//
// Ez azt jelenti, hogy a két Nano valós órajele kismértékben eltérhet a névleges 16 MHz-től, és egymástól is.
// A firmware ezt az órajelet 120-szal osztva állítja elő a keverőjelet:
//         16 000 000 Hz / 120 ≈ 133 33.333 333 Hz
// Ha pl. az órajel 16 024 000 Hz lenne, a keverőjel kb. 133 533 Hz lenne — azaz 200 Hz-cel magasabb.
// A 24 000 Hz a 16 MHz-hez képest 0,15%, másképp 1500 ppm.
// A ppm azt jelenti, hogy „milliomodrész”: egymillióból 1500 rész.
//
// A HGA_AUTO_TUNE 0 esetén a rögzített 1900/2240 Hz marad.
#ifndef HGA_AUTO_TUNE
#define HGA_AUTO_TUNE 1
#endif

// A Nano/ATmega328Psoros port sebessége.
#define HGA_SERIAL_BAUD 115200UL
