#pragma once

// Soros diagnosztika
#ifndef __DEBUG__
#define __DEBUG__
#endif

// A gyengébb jelhez (áthangolt  DCF-77 antennához) kísérletileg beállított Goertzel-energiaküszöb.
#define HGA_DECODER_ENERGY_THRESHOLD 100L

// A Nano/ATmega328Psoros port sebessége.
#define HGA_SERIAL_BAUD 115200UL
