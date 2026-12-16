#pragma once
// ============================================================================
//  Companion Robot V6 - GPIO map (ESP32-S3 Zero)
//  This is the REAL wiring of the robot. Do not change it without rewiring.
// ============================================================================

// I2C bus shared by SSD1306 OLED and SHT3X
constexpr int PIN_I2C_SDA = 2;
constexpr int PIN_I2C_SCL = 1;

// Shared I2S bus: INMP441 microphone (RX) + HW-792 / MAX98357A amplifier (TX)
constexpr int PIN_I2S_BCLK = 8;   // INMP441 SCK + HW-792 BCLK
constexpr int PIN_I2S_WS   = 7;   // INMP441 WS  + HW-792 LRC
constexpr int PIN_I2S_DOUT = 9;   // HW-792 DIN
constexpr int PIN_I2S_DIN  = 3;   // INMP441 SD. Verified working. GPIO3 is a strapping pin (JTAG source select):
                                  // INMP441 SD is high-Z at power-up, so it should not disturb boot - verify cold boot.

// HW-139 touch module digital output
constexpr int PIN_TOUCH = 6;

// Dual DC motor driver (IN1..IN4)
constexpr int PIN_M1A = 13;  // IN1  motor A
constexpr int PIN_M1B = 12;  // IN2  motor A
constexpr int PIN_M2A = 11;  // IN3  motor B
constexpr int PIN_M2B = 10;  // IN4  motor B

// GPIO4, GPIO5: reserved, not used
