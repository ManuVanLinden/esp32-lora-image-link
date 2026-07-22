#pragma once

#include <Arduino.h>
#include <RadioLib.h>
#include <SPI.h>

#include <cstddef>
#include <cstdint>

#include "LoRaConfig.hpp"

namespace lit {

// Thin, blocking-TX/interrupt-RX wrapper around one SX127x radio. A firmware
// image is expected to construct exactly one RadioLink instance because the
// Arduino interrupt callback has process-wide storage.
class RadioLink {
 public:
  static constexpr int16_t kErrorNotInitialized = -32000;
  static constexpr int16_t kErrorInvalidArgument = -32001;
  static constexpr int16_t kErrorBufferTooSmall = -32002;
  static constexpr int16_t kErrorInvalidPacketLength = -32003;

  RadioLink();

  // Initializes the configured SPI bus and LoRa modem in explicit-header mode
  // with the PHY CRC enabled. The caller chooses when to enter receive mode.
  bool begin();

  // Performs a blocking transmission. Call startReceive() afterwards when the
  // protocol expects a reply.
  bool transmit(const uint8_t* data, size_t length);

  // Starts continuous reception and arms the DIO0 interrupt.
  bool startReceive();

  // Returns true only after copying one complete, CRC-valid radio packet into
  // data. False with lastError()==RADIOLIB_ERR_NONE means no packet is ready.
  // Reception is re-armed automatically after consuming an interrupt.
  bool pollReceive(uint8_t* data, size_t capacity, size_t& receivedLength);

  // Returns expected LoRa airtime in microseconds for an encoded radio packet,
  // or zero on invalid input/uninitialized hardware.
  uint32_t timeOnAirUs(size_t length);

  float lastRssi() const;
  float lastSnr() const;
  int16_t lastError() const;

  RadioLink(const RadioLink&) = delete;
  RadioLink& operator=(const RadioLink&) = delete;

 private:
  bool armReceive();

  SPIClass spi_;
  Module module_;
#if LORA_RADIO_SX1278
  SX1278 radio_;
#else
  SX1276 radio_;
#endif
  bool initialized_;
  bool receiving_;
  float lastRssi_;
  float lastSnr_;
  int16_t lastError_;
};

}  // namespace lit
