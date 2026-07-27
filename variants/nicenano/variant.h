#ifndef _VARIANT_NICENANO_
#define _VARIANT_NICENANO_

/** LED polarity */
#define LED_STATE_ON  1
#define LED_STATE_OFF 0

/** Master clock */
#define VARIANT_MCK (64000000ul)

#define USE_LFXO   // 32 kHz crystal (nicenano / supermini)

#include "WVariant.h"

#ifdef __cplusplus
extern "C" {
#endif

#define PINS_COUNT       48

/* ---- Port 0 --------------------------------------------------------- */
#define PIN_SERIAL1_TX   6   // P0.06 (silkscreen D1)
#define PIN_SERIAL1_RX   8   // P0.08 (silkscreen D0)
#define PIN_002          2   // P0.02
#define PIN_003          3   // P0.03  — not broken out on this board
#define PIN_004          4   // P0.04
#define PIN_005          5   // P0.05
#define PIN_006          6   // P0.06  ← WS2812B data line (Geckon), silkscreen D1
#define PIN_007          7   // P0.07
#define PIN_008          8   // P0.08
#define PIN_009          9   // P0.09
#define PIN_010         10   // P0.10
#define PIN_011         11   // P0.11
#define PIN_012         12   // P0.12
#define PIN_013         13   // P0.13
#define PIN_014         14   // P0.14
#define PIN_015         15   // P0.15  ← built-in LED
#define PIN_016         16   // P0.16
#define PIN_017         17   // P0.17
#define PIN_018         18   // P0.18
#define PIN_019         19   // P0.19
#define PIN_020         20   // P0.20
#define PIN_021         21   // P0.21
#define PIN_022         22   // P0.22
#define PIN_023         23   // P0.23
#define PIN_024         24   // P0.24
#define PIN_025         25   // P0.25
#define PIN_026         26   // P0.26
#define PIN_027         27   // P0.27
#define PIN_028         28   // P0.28
#define PIN_029         29   // P0.29
#define PIN_030         30   // P0.30
#define PIN_031         31   // P0.31

/* ---- Port 1 --------------------------------------------------------- */
#define PIN_100         32   // P1.00
#define PIN_101         33   // P1.01
#define PIN_102         34   // P1.02
#define PIN_103         35   // P1.03
#define PIN_104         36   // P1.04  SDA
#define PIN_105         37   // P1.05
#define PIN_106         38   // P1.06  SCL
#define PIN_107         39   // P1.07  SS
#define PIN_108         40   // P1.08
#define PIN_109         41   // P1.09
#define PIN_110         42   // P1.10
#define PIN_111         43   // P1.11  SCK
#define PIN_112         44   // P1.12
#define PIN_113         45   // P1.13  MOSI
#define PIN_114         46   // P1.14
#define PIN_115         47   // P1.15  MISO

/* ---- Special pins --------------------------------------------------- */
#ifndef LED_BUILTIN
#define LED_BUILTIN      PIN_015
#endif
#ifndef LED_BLUE
#define LED_BLUE         PIN_114   // placeholder for Bluefruit compile
#endif

/* ---- I2C / SPI ------------------------------------------------------ */
#define WIRE_INTERFACES_COUNT  1
#define PIN_WIRE_SDA    36
#define PIN_WIRE_SCL    38

#define SPI_INTERFACES_COUNT   1
#define PIN_SPI_MISO    47
#define PIN_SPI_MOSI    45
#define PIN_SPI_SCK     43

static const uint8_t MOSI = PIN_SPI_MOSI;
static const uint8_t MISO = PIN_SPI_MISO;
static const uint8_t SCK  = PIN_SPI_SCK;

#ifdef __cplusplus
}
#endif

#endif /* _VARIANT_NICENANO_ */
