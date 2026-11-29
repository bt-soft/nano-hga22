#pragma once

// Soros diagnosztika
#ifndef __DEBUG__
#define __DEBUG__
#endif

// A gyengébb jelhez (áthangolt  DCF-77 antennához) kísérletileg beállított Goertzel-energiaküszöb.
#define HGA_DECODER_ENERGY_THRESHOLD 100L

// Kísérleti automatikus IF-hangolás: 0 esetén a rögzített 1900/2240 Hz marad.
#ifndef HGA_AUTO_TUNE
#define HGA_AUTO_TUNE 1
#endif

// A Nano/ATmega328Psoros port sebessége.
#define HGA_SERIAL_BAUD 115200UL
