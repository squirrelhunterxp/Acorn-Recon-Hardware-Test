// ============================================================================
//  Config.h  -  Acorn Recon Hardware Test  -  by Squirrel Hunter XP
//  Version and pins. Nothing to fill in: Wi-Fi is set up from your phone.
// ============================================================================
#pragma once

#define TEST_VERSION "v1.0 Beta 1"

// ---- Pins (from Waveshare's board_config/pin_config.h + docs) --------------
#define LCD_SDIO0   4
#define LCD_SDIO1   5
#define LCD_SDIO2   6
#define LCD_SDIO3   7
#define LCD_SCLK   11
#define LCD_CS     12
#define LCD_RESET   8
#define LCD_WIDTH 410
#define LCD_HEIGHT 502
#define LCD_COL_OFFSET 22

#define I2C_SDA    15
#define I2C_SCL    14
#define TP_INT     38
#define TP_RESET    9
#define IMU_INT    21
#define RTC_INT    39

#define BTN_BOOT    0     // LOW when pressed
#define BTN_PWR    10     // SYS_OUT: HIGH while PWR is pressed

#define SD_CLK      2
#define SD_CMD      1
#define SD_D0       3

#define I2S_MCLK   16
#define I2S_BCLK   41
#define I2S_WS     45
#define I2S_DOUT   40     // to ES8311 (speaker)
#define I2S_DIN    42     // from ES7210 (mics)
#define PA_ENABLE  46     // speaker amplifier

// ---- I2C addresses ----------------------------------------------------------
#define ADDR_TOUCH   0x38   // FT3168
#define ADDR_PMU     0x34   // AXP2101
#define ADDR_IMU     0x6B   // QMI8658 (0x6A on some boards - we try both)
#define ADDR_IMU_ALT 0x6A
#define ADDR_RTC     0x51   // PCF85063
#define ADDR_DAC     0x18   // ES8311
#define ADDR_ADC     0x40   // ES7210 (we also try 0x41-0x43)
