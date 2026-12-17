#pragma once
#define USER_SETUP_INFO "MCU12 CYD ILI9341"
#define ILI9341_2_DRIVER
#define TFT_MISO 12
#define TFT_MOSI 13
#define TFT_SCLK 14
#define TFT_CS 15
#define TFT_DC 2
#define TFT_RST -1
#define TFT_BL 21
#define TFT_BACKLIGHT_ON HIGH
#define LOAD_GLCD
#define LOAD_FONT2
#define SPI_FREQUENCY 20000000
#define SPI_READ_FREQUENCY 12000000
// Leave USE_HSPI_PORT undefined: reserved for XPT2046 in this sketch.

