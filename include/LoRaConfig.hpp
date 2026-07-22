#pragma once

#include <cstddef>
#include <cstdint>

// Keep device- or deployment-specific changes out of version control. Copy
// local_config.example.hpp to local_config.hpp and override macros there.
#if defined(__has_include)
#if __has_include("local_config.hpp")
#include "local_config.hpp"
#endif
#endif

#if (defined(LORA_ROLE_SENDER) && defined(LORA_ROLE_RECEIVER)) || \
    (!defined(LORA_ROLE_SENDER) && !defined(LORA_ROLE_RECEIVER))
#error "Build exactly one of the sender or receiver PlatformIO environments"
#endif

// Radio selection and LoRa PHY. SX1276/RFM95-class 868 MHz hardware is the
// default. Set LORA_RADIO_SX1278 to 1 and choose a supported frequency for an
// SX1278/Ra-02-class module.
#ifndef LORA_RADIO_SX1278
#define LORA_RADIO_SX1278 0
#endif

#ifndef LORA_FREQUENCY_MHZ
#define LORA_FREQUENCY_MHZ 868.0F
#endif

#ifndef LORA_BANDWIDTH_KHZ
#define LORA_BANDWIDTH_KHZ 125.0F
#endif

#ifndef LORA_SPREADING_FACTOR
#define LORA_SPREADING_FACTOR 7U
#endif

#ifndef LORA_CODING_RATE
#define LORA_CODING_RATE 5U
#endif

#ifndef LORA_SYNC_WORD
#define LORA_SYNC_WORD 0x12U
#endif

#ifndef LORA_TX_POWER_DBM
#define LORA_TX_POWER_DBM 14
#endif

#ifndef LORA_PREAMBLE_LENGTH
#define LORA_PREAMBLE_LENGTH 8U
#endif

// A value of 10 permille is one percent; zero disables this simple limiter.
// Pacing is not a guarantee of compliance with rules for a particular place.
#ifndef LORA_DUTY_CYCLE_PERMILLE
#define LORA_DUTY_CYCLE_PERMILLE 10U
#endif

#ifndef LORA_ACK_TIMEOUT_MS
#define LORA_ACK_TIMEOUT_MS 6000U
#endif

#ifndef LORA_ACK_TURNAROUND_MS
#define LORA_ACK_TURNAROUND_MS 40U
#endif

#ifndef LORA_INTER_PACKET_GAP_MS
#define LORA_INTER_PACKET_GAP_MS 20U
#endif

// Application addressing and bounded transfer resources.
#ifndef SENDER_NODE_ID
#define SENDER_NODE_ID 1U
#endif

#ifndef RECEIVER_NODE_ID
#define RECEIVER_NODE_ID 2U
#endif

#ifndef IMAGE_MAX_BYTES
#define IMAGE_MAX_BYTES 8192U
#endif

#ifndef IMAGE_CHUNK_BYTES
#define IMAGE_CHUNK_BYTES 200U
#endif

#ifndef IMAGE_WINDOW_CHUNKS
#define IMAGE_WINDOW_CHUNKS 8U
#endif

#ifndef IMAGE_MAX_CONTROL_RETRIES
#define IMAGE_MAX_CONTROL_RETRIES 5U
#endif

#ifndef IMAGE_MAX_WINDOW_ROUNDS
#define IMAGE_MAX_WINDOW_ROUNDS 5U
#endif

// Camera defaults. The ESP32 camera driver's JPEG quality number increases as
// visual quality decreases and compression becomes stronger.
#ifndef CAMERA_CAPTURE_INTERVAL_MS
#define CAMERA_CAPTURE_INTERVAL_MS 1800000UL
#endif

#ifndef CAMERA_STARTUP_DELAY_MS
#define CAMERA_STARTUP_DELAY_MS 5000U
#endif

#ifndef CAMERA_JPEG_QUALITY
#define CAMERA_JPEG_QUALITY 30U
#endif

#ifndef CAMERA_SATURATION
#define CAMERA_SATURATION (-2)
#endif

// Receiver access point and stale-transfer cleanup.
#ifndef RECEIVER_WIFI_ENABLED
#define RECEIVER_WIFI_ENABLED 1
#endif

#ifndef RECEIVER_WIFI_SSID
#define RECEIVER_WIFI_SSID "LoRaImage-RX"
#endif

#ifndef RECEIVER_WIFI_PASSWORD
#define RECEIVER_WIFI_PASSWORD "loraimage"
#endif

#ifndef RECEIVER_SESSION_TIMEOUT_MS
#define RECEIVER_SESSION_TIMEOUT_MS 86400000UL
#endif

// Role-specific SPI buses and wiring. The sender uses the AI Thinker
// ESP32-CAM microSD pins; the receiver uses the ESP32's usual VSPI pins.
#if defined(LORA_ROLE_SENDER)
#ifndef LORA_SPI_HOST
#define LORA_SPI_HOST HSPI
#endif
#ifndef LORA_SPI_SCK_PIN
#define LORA_SPI_SCK_PIN 14
#endif
#ifndef LORA_SPI_MISO_PIN
#define LORA_SPI_MISO_PIN 12
#endif
#ifndef LORA_SPI_MOSI_PIN
#define LORA_SPI_MOSI_PIN 13
#endif
#ifndef LORA_CS_PIN
#define LORA_CS_PIN 15
#endif
#ifndef LORA_RESET_PIN
#define LORA_RESET_PIN 2
#endif
#ifndef LORA_DIO0_PIN
#define LORA_DIO0_PIN 4
#endif
#ifndef LORA_DIO1_PIN
#define LORA_DIO1_PIN (-1)
#endif
#else
#ifndef LORA_SPI_HOST
#define LORA_SPI_HOST VSPI
#endif
#ifndef LORA_SPI_SCK_PIN
#define LORA_SPI_SCK_PIN 18
#endif
#ifndef LORA_SPI_MISO_PIN
#define LORA_SPI_MISO_PIN 19
#endif
#ifndef LORA_SPI_MOSI_PIN
#define LORA_SPI_MOSI_PIN 23
#endif
#ifndef LORA_CS_PIN
#define LORA_CS_PIN 5
#endif
#ifndef LORA_RESET_PIN
#define LORA_RESET_PIN 14
#endif
#ifndef LORA_DIO0_PIN
#define LORA_DIO0_PIN 26
#endif
#ifndef LORA_DIO1_PIN
#define LORA_DIO1_PIN 33
#endif
#endif

namespace lit {
namespace config {

constexpr bool kUseSx1278 = LORA_RADIO_SX1278 != 0;
constexpr float kFrequencyMHz = LORA_FREQUENCY_MHZ;
constexpr float kBandwidthKHz = LORA_BANDWIDTH_KHZ;
constexpr uint8_t kSpreadingFactor = LORA_SPREADING_FACTOR;
constexpr uint8_t kCodingRate = LORA_CODING_RATE;
constexpr uint8_t kSyncWord = LORA_SYNC_WORD;
constexpr int8_t kTxPowerDbm = LORA_TX_POWER_DBM;
constexpr uint16_t kPreambleLength = LORA_PREAMBLE_LENGTH;

constexpr uint16_t kDutyCyclePermille = LORA_DUTY_CYCLE_PERMILLE;
constexpr uint32_t kAckTimeoutMs = LORA_ACK_TIMEOUT_MS;
constexpr uint32_t kAckTurnaroundMs = LORA_ACK_TURNAROUND_MS;
constexpr uint32_t kInterPacketGapMs = LORA_INTER_PACKET_GAP_MS;

constexpr uint16_t kSenderNodeId = SENDER_NODE_ID;
constexpr uint16_t kReceiverNodeId = RECEIVER_NODE_ID;
constexpr size_t kImageMaxBytes = IMAGE_MAX_BYTES;
constexpr size_t kImageChunkBytes = IMAGE_CHUNK_BYTES;
constexpr size_t kImageWindowChunks = IMAGE_WINDOW_CHUNKS;
constexpr uint8_t kImageMaxControlRetries = IMAGE_MAX_CONTROL_RETRIES;
constexpr uint8_t kImageMaxWindowRounds = IMAGE_MAX_WINDOW_ROUNDS;

constexpr uint32_t kCameraCaptureIntervalMs = CAMERA_CAPTURE_INTERVAL_MS;
constexpr uint32_t kCameraStartupDelayMs = CAMERA_STARTUP_DELAY_MS;
constexpr uint8_t kCameraJpegQuality = CAMERA_JPEG_QUALITY;
constexpr int8_t kCameraSaturation = CAMERA_SATURATION;

constexpr bool kReceiverWifiEnabled = RECEIVER_WIFI_ENABLED != 0;
constexpr const char* kReceiverWifiSsid = RECEIVER_WIFI_SSID;
constexpr const char* kReceiverWifiPassword = RECEIVER_WIFI_PASSWORD;
constexpr uint32_t kReceiverSessionTimeoutMs = RECEIVER_SESSION_TIMEOUT_MS;

constexpr int8_t kSpiSckPin = LORA_SPI_SCK_PIN;
constexpr int8_t kSpiMisoPin = LORA_SPI_MISO_PIN;
constexpr int8_t kSpiMosiPin = LORA_SPI_MOSI_PIN;
constexpr int8_t kChipSelectPin = LORA_CS_PIN;
constexpr int8_t kResetPin = LORA_RESET_PIN;
constexpr int8_t kDio0Pin = LORA_DIO0_PIN;
constexpr int8_t kDio1Pin = LORA_DIO1_PIN;

static_assert(kFrequencyMHz > 0.0F, "LoRa frequency must be positive");
static_assert(kBandwidthKHz > 0.0F, "LoRa bandwidth must be positive");
static_assert(kSpreadingFactor >= 7U && kSpreadingFactor <= 12U,
              "explicit-header protocol requires spreading factor [7, 12]");
static_assert(kCodingRate >= 5U && kCodingRate <= 8U,
              "LoRa coding-rate denominator must be in [5, 8]");
static_assert(kSyncWord != 0U, "LoRa sync word must be nonzero");
static_assert(kDutyCyclePermille <= 1000U, "Duty cycle cannot exceed 1000 permille");
static_assert(kAckTimeoutMs <= 0x7fffffffUL,
              "ACK timeout must remain below half the 32-bit millis range");
static_assert(kCameraCaptureIntervalMs <= 0x7fffffffUL,
              "capture interval must remain below half the 32-bit millis range");
static_assert(kCameraStartupDelayMs <= 0x7fffffffUL,
              "startup delay must remain below half the 32-bit millis range");
static_assert(kReceiverSessionTimeoutMs <= 0x7fffffffUL,
              "session timeout must remain below half the 32-bit millis range");
static_assert(kReceiverSessionTimeoutMs > 0U, "receiver session timeout must be positive");
static_assert(kSenderNodeId != kReceiverNodeId, "Sender and receiver node IDs must differ");
static_assert(kImageMaxBytes > 0U, "Image byte budget must be nonzero");
static_assert(kImageMaxBytes <= 15U * 1024U,
              "Image byte budget exceeds the protocol's 15 KiB maximum");
static_assert(kImageChunkBytes >= 32U && kImageChunkBytes <= 200U,
              "Protocol image chunks must contain between 32 and 200 bytes");
static_assert(kImageWindowChunks == 8U, "The wire protocol uses an eight-bit window bitmap");
static_assert(kImageMaxControlRetries > 0U, "At least one control-packet attempt is required");
static_assert(kImageMaxWindowRounds > 0U, "At least one data-window attempt is required");
static_assert(kCameraJpegQuality <= 63U, "ESP32 camera JPEG quality must be in [0, 63]");
static_assert(kCameraSaturation >= -2 && kCameraSaturation <= 2,
              "OV2640 saturation must be in [-2, 2]");

}  // namespace config
}  // namespace lit
