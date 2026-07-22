#pragma once

// Copy this file to local_config.hpp. The copy is ignored by Git and is loaded
// before the defaults in LoRaConfig.hpp. Uncomment only values you need to
// change, and flash matching radio, duty-cycle, and ACK-turnaround settings to
// both devices.

// Radio module and PHY. SX1278 modules normally target 433 MHz; SX1276/RFM95
// modules commonly target 868 or 915 MHz. Verify your exact board and local law.
// #define LORA_RADIO_SX1278 0
// #define LORA_FREQUENCY_MHZ 868.0F
// #define LORA_BANDWIDTH_KHZ 125.0F
// #define LORA_SPREADING_FACTOR 7U
// #define LORA_CODING_RATE 5U
// #define LORA_SYNC_WORD 0x12U
// #define LORA_TX_POWER_DBM 14
// #define LORA_PREAMBLE_LENGTH 8U
// #define LORA_DUTY_CYCLE_PERMILLE 10U

// Link timing and bounded retransmission.
// #define LORA_ACK_TIMEOUT_MS 6000U
// #define LORA_ACK_TURNAROUND_MS 40U
// #define LORA_INTER_PACKET_GAP_MS 20U
// #define IMAGE_MAX_CONTROL_RETRIES 5U
// #define IMAGE_MAX_WINDOW_ROUNDS 5U

// Addressing, compression budget, and fragment window.
// #define SENDER_NODE_ID 1U
// #define RECEIVER_NODE_ID 2U
// #define IMAGE_MAX_BYTES 8192U
// #define IMAGE_CHUNK_BYTES 200U
// #define IMAGE_WINDOW_CHUNKS 8U
// #define CAMERA_CAPTURE_INTERVAL_MS 1800000UL
// #define CAMERA_STARTUP_DELAY_MS 5000U
// #define CAMERA_JPEG_QUALITY 30U
// #define CAMERA_SATURATION (-2)  // OV2640 valid range: -2 through 2

// Change the password before using the receiver outside a controlled lab.
// WPA2 passwords must contain at least eight characters.
// #define RECEIVER_WIFI_ENABLED 1
// #define RECEIVER_WIFI_SSID "LoRaImage-RX"
// #define RECEIVER_WIFI_PASSWORD "replace-this-password"
// #define RECEIVER_SESSION_TIMEOUT_MS 86400000UL

// Role-specific pin overrides can live in the same local file because only the
// selected PlatformIO environment consumes its branch.
#if defined(LORA_ROLE_SENDER)
// #define LORA_SPI_HOST HSPI
// #define LORA_SPI_SCK_PIN 14
// #define LORA_SPI_MISO_PIN 12
// #define LORA_SPI_MOSI_PIN 13
// #define LORA_CS_PIN 15
// #define LORA_RESET_PIN 2
// #define LORA_DIO0_PIN 4
// #define LORA_DIO1_PIN (-1)
#elif defined(LORA_ROLE_RECEIVER)
// #define LORA_SPI_HOST VSPI
// #define LORA_SPI_SCK_PIN 18
// #define LORA_SPI_MISO_PIN 19
// #define LORA_SPI_MOSI_PIN 23
// #define LORA_CS_PIN 5
// #define LORA_RESET_PIN 14
// #define LORA_DIO0_PIN 26
// #define LORA_DIO1_PIN 33
#endif
