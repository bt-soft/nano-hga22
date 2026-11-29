#pragma once

// Soros diagnosztika
#ifndef __DEBUG__
#define __DEBUG__
#endif

// A gyengébb jelhez (áthangolt  DCF-77 antennához) kísérletileg beállított Goertzel-energiaküszöb.
#define HGA_DECODER_ENERGY_THRESHOLD 100L

// A Nano/ATmega328Psoros port sebessége.
#define HGA_SERIAL_BAUD 115200UL

// Az áttervezett hardver lábkiosztása.
#define HGA_AGC_PIN 5

// Az AGC 250 ms-nyi, 8 kHz-es ADC-mintából számított csúcstól csúcsig terjedő szintje.
#define HGA_AGC_WINDOW_SAMPLES 2000U

// Az AGC szint minimum értéke, ekkor kezd növekedni az AGC.
#define HGA_AGC_LEVEL_MIN 40U
// Az AGC szint maximum értéke, ekkor kezd csökkenni az AGC.
#define HGA_AGC_LEVEL_MAX 56U

#define HGA_AGC_RAIL_MARGIN 8U

#define HGA_AGC_INCREASE_STEP 4U
#define HGA_AGC_DECREASE_STEP 16U

#define HGA_AGC_CLIP_STEP 64U
