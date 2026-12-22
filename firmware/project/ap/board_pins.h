#pragma once
/* PCB1, 2026-12-12 Layout B. Numbers are SoC GPIOs, not module pads. */
enum {
    PIN_EPD_SCK=2, PIN_EPD_CS=3, PIN_EPD_MOSI=4, PIN_EPD_DC=5,
    PIN_EPD_RST=6, PIN_EPD_BUSY=7, PIN_TF_EN=8, PIN_USB_PRESENT_N=9,
    PIN_UART_RX=10, PIN_UART_TX=11, PIN_SD_CLK=14, PIN_SD_CMD=15,
    PIN_SD_D0=16, PIN_NFC_CSN=17, PIN_NFC_IRQ=18, PIN_BUZZ_PWM=19,
    PIN_I2C_SCL=20, PIN_I2C_SDA=21, PIN_IMU_INT=22, PIN_LEFT=23,
    PIN_RIGHT=24, PIN_KEY=25, PIN_POWER_GOOD=27, PIN_VBAT=28,
    PIN_AMP_EN=29, PIN_LED_R=40, PIN_LED_B=41, PIN_LED_G=42,
    PIN_CHARGE_N=43, PIN_EPD_EN=48, PIN_TF_CD=49
};
#define BADGE_SAMPLE_MS 300000u
#define BADGE_MIN_REFRESH_MS 30000u
/* Foreground observations do not advance the five-minute history ring. */
#define BADGE_USB_LIVE_MS 6000u
#define BADGE_BAT_LIVE_MS 15000u
#define BADGE_CHARGE_SETTLE_MS 160u
/* BUSY release is always checked before another transfer. */
#ifndef BADGE_KEY_REFRESH_MS
#define BADGE_KEY_REFRESH_MS 0u
#endif
#define BADGE_EPD_MIN_MV 2500u
#define BADGE_SCAN_MIN_MV 3400u
#define BADGE_IMU_I2C_ADDRESS 0x6Bu
#include "build_variant.h"
