#include <Arduino.h>
#include <esp_camera.h>
#include <esp_system.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>

#include <LoRaImageProtocol.hpp>

#include "../common/DutyCycleLimiter.hpp"
#include "../common/LinkTiming.hpp"
#include "../common/RadioLink.h"
#include "LoRaConfig.hpp"

namespace {

// AI Thinker ESP32-CAM / OV2640 pin map.
constexpr int kCameraPinPwdn = 32;
constexpr int kCameraPinReset = -1;
constexpr int kCameraPinXclk = 0;
constexpr int kCameraPinSiod = 26;
constexpr int kCameraPinSioc = 27;
constexpr int kCameraPinD7 = 35;
constexpr int kCameraPinD6 = 34;
constexpr int kCameraPinD5 = 39;
constexpr int kCameraPinD4 = 36;
constexpr int kCameraPinD3 = 21;
constexpr int kCameraPinD2 = 19;
constexpr int kCameraPinD1 = 18;
constexpr int kCameraPinD0 = 5;
constexpr int kCameraPinVsync = 25;
constexpr int kCameraPinHref = 23;
constexpr int kCameraPinPclk = 22;

lit::RadioLink radio;
lit::DutyCycleLimiter dutyCycle(lit::config::kDutyCyclePermille);
std::uint8_t txWire[lit::kMaxPacketBytes]{};
std::uint8_t rxWire[lit::kMaxPacketBytes]{};
bool ready = false;
bool firstCapturePending = true;
bool serialCaptureRequested = false;
std::uint32_t bootTimeMs = 0;
std::uint32_t lastCaptureFinishedMs = 0;

struct CapturedImage {
  camera_fb_t* frame{nullptr};
  std::uint8_t quality{0};
};

enum class StartResult : std::uint8_t {
  Accepted,
  AlreadyComplete,
  Failed,
};

enum class ExchangeResult : std::uint8_t {
  Ok,
  ReceiverRestarted,
  Failed,
};

std::uint8_t clampQuality(unsigned value) {
  return static_cast<std::uint8_t>(value > 63U ? 63U : value);
}

bool jpegLooksComplete(const camera_fb_t* frame) {
  return frame != nullptr && frame->format == PIXFORMAT_JPEG && frame->len >= 4U &&
         frame->buf[0] == 0xffU && frame->buf[1] == 0xd8U && frame->buf[frame->len - 2U] == 0xffU &&
         frame->buf[frame->len - 1U] == 0xd9U;
}

bool initCamera() {
  camera_config_t camera{};
  camera.ledc_channel = LEDC_CHANNEL_0;
  camera.ledc_timer = LEDC_TIMER_0;
  camera.pin_d0 = kCameraPinD0;
  camera.pin_d1 = kCameraPinD1;
  camera.pin_d2 = kCameraPinD2;
  camera.pin_d3 = kCameraPinD3;
  camera.pin_d4 = kCameraPinD4;
  camera.pin_d5 = kCameraPinD5;
  camera.pin_d6 = kCameraPinD6;
  camera.pin_d7 = kCameraPinD7;
  camera.pin_xclk = kCameraPinXclk;
  camera.pin_pclk = kCameraPinPclk;
  camera.pin_vsync = kCameraPinVsync;
  camera.pin_href = kCameraPinHref;
  camera.pin_sccb_sda = kCameraPinSiod;
  camera.pin_sccb_scl = kCameraPinSioc;
  camera.pin_pwdn = kCameraPinPwdn;
  camera.pin_reset = kCameraPinReset;
  camera.xclk_freq_hz = 20000000;
  camera.pixel_format = PIXFORMAT_JPEG;
  camera.frame_size = FRAMESIZE_QVGA;
  camera.jpeg_quality = lit::config::kCameraJpegQuality;
  camera.fb_count = 1;
  camera.grab_mode = CAMERA_GRAB_WHEN_EMPTY;
  camera.fb_location = psramFound() ? CAMERA_FB_IN_PSRAM : CAMERA_FB_IN_DRAM;

  const esp_err_t error = esp_camera_init(&camera);
  if (error != ESP_OK) {
    Serial.printf("camera init failed: 0x%lx\n", static_cast<unsigned long>(error));
    return false;
  }

  sensor_t* sensor = esp_camera_sensor_get();
  if (sensor == nullptr) {
    Serial.println("camera sensor was not found after initialization");
    return false;
  }
  sensor->set_saturation(sensor, lit::config::kCameraSaturation);
  Serial.printf("camera ready (PSRAM: %s, saturation: %d)\n", psramFound() ? "yes" : "no",
                lit::config::kCameraSaturation);
  return true;
}

CapturedImage captureWithinBudget() {
  struct CaptureProfile {
    framesize_t frameSize;
    std::uint8_t quality;
  };

  const unsigned base = lit::config::kCameraJpegQuality;
  const CaptureProfile profiles[] = {
      {FRAMESIZE_QVGA, clampQuality(base)},        {FRAMESIZE_QVGA, clampQuality(base + 10U)},
      {FRAMESIZE_QVGA, clampQuality(base + 20U)},  {FRAMESIZE_QVGA, 63U},
      {FRAMESIZE_QQVGA, clampQuality(base + 20U)}, {FRAMESIZE_QQVGA, 63U},
  };

  sensor_t* sensor = esp_camera_sensor_get();
  if (sensor == nullptr) {
    return {};
  }

  for (const CaptureProfile& profile : profiles) {
    sensor->set_framesize(sensor, profile.frameSize);
    sensor->set_quality(sensor, profile.quality);
    delay(100);

    camera_fb_t* frame = esp_camera_fb_get();
    if (!jpegLooksComplete(frame)) {
      Serial.println("camera returned an invalid JPEG; trying the next profile");
      if (frame != nullptr) {
        esp_camera_fb_return(frame);
      }
      continue;
    }

    Serial.printf("capture: %ux%u, quality=%u, %u bytes\n", static_cast<unsigned>(frame->width),
                  static_cast<unsigned>(frame->height), profile.quality,
                  static_cast<unsigned>(frame->len));
    if (frame->len <= lit::config::kImageMaxBytes && frame->len <= lit::kMaxImageBytes) {
      return {frame, profile.quality};
    }

    Serial.printf("capture exceeds the %u-byte budget; compressing more\n",
                  static_cast<unsigned>(lit::config::kImageMaxBytes));
    esp_camera_fb_return(frame);
  }

  Serial.println("no capture profile met the image byte budget");
  return {};
}

std::uint32_t newTransferId() {
  std::uint32_t id = 0;
  while (id == 0U) {
    id = esp_random();
  }
  return id;
}

std::uint32_t symbolTimeMsRoundedUp() {
  const float symbolMs =
      static_cast<float>(1UL << lit::config::kSpreadingFactor) / lit::config::kBandwidthKHz;
  return static_cast<std::uint32_t>(symbolMs) +
         (symbolMs > static_cast<std::uint32_t>(symbolMs) ? 1U : 0U);
}

std::uint32_t replyTimeoutMs() {
  // START_ACK is the longest v1 reply. Allow for both its airtime and the
  // receiver's worst-case remaining off-time after a previous ACK. Without
  // the latter, slow PHYs can time out deterministically under 1% pacing.
  constexpr std::size_t kLongestReplyBytes = lit::kEnvelopeBytes + lit::kStartAckBytes;
  const std::uint32_t airtimeUs = radio.timeOnAirUs(kLongestReplyBytes);
  const std::uint32_t marginMs = std::max<std::uint32_t>(1000U, 4U * symbolTimeMsRoundedUp());
  return lit::deriveReplyTimeoutMs(airtimeUs, lit::config::kDutyCyclePermille,
                                   lit::config::kAckTurnaroundMs, marginMs,
                                   lit::config::kAckTimeoutMs);
}

std::uint32_t interPacketGapMs() {
  return std::max(lit::config::kInterPacketGapMs, 2U * symbolTimeMsRoundedUp());
}

bool transmitPacket(lit::PacketType type, std::uint32_t transferId, std::uint16_t sequence,
                    const std::uint8_t* payload, std::uint8_t payloadLength, bool listenAfterward) {
  lit::PacketView packet{};
  packet.type = type;
  packet.sourceNode = lit::config::kSenderNodeId;
  packet.destinationNode = lit::config::kReceiverNodeId;
  packet.transferId = transferId;
  packet.sequence = sequence;
  packet.payload = payload;
  packet.payloadLength = payloadLength;

  std::size_t wireLength = 0;
  const lit::PacketError encodeError =
      lit::encodePacket(packet, txWire, sizeof(txWire), wireLength);
  if (encodeError != lit::PacketError::Ok) {
    Serial.printf("packet encode failed: %s\n", lit::packetErrorString(encodeError));
    return false;
  }

  const std::uint64_t pacingMs = dutyCycle.remainingMs();
  if (pacingMs >= 1000U) {
    Serial.printf("duty-cycle pacing: %llu s\n",
                  static_cast<unsigned long long>((pacingMs + 999U) / 1000U));
  }
  dutyCycle.waitForPermit();

  const std::uint32_t airtimeUs = radio.timeOnAirUs(wireLength);
  const bool sent = radio.transmit(txWire, wireLength);
  // A radio error can be reported after RF activity, so account for the packet
  // conservatively even when the operation did not return success.
  dutyCycle.recordTransmit(airtimeUs);
  if (!sent) {
    Serial.printf("radio transmit failed: %d\n", radio.lastError());
    return false;
  }

  if (listenAfterward && !radio.startReceive()) {
    Serial.printf("radio receive start failed: %d\n", radio.lastError());
    return false;
  }
  return true;
}

bool waitForReply(lit::PacketType expectedType, std::uint32_t transferId, std::uint16_t sequence,
                  lit::PacketView& reply) {
  const std::uint32_t started = millis();
  const std::uint32_t timeoutMs = replyTimeoutMs();
  while (!lit::elapsedAtLeast(millis(), started, timeoutMs)) {
    std::size_t wireLength = 0;
    if (!radio.pollReceive(rxWire, sizeof(rxWire), wireLength)) {
      if (radio.lastError() != RADIOLIB_ERR_NONE) {
        Serial.printf("radio receive failed: %d\n", radio.lastError());
        radio.startReceive();
      }
      delay(2);
      continue;
    }

    const lit::PacketError decodeError = lit::decodePacket(rxWire, wireLength, reply);
    const bool matches = decodeError == lit::PacketError::Ok && reply.type == expectedType &&
                         reply.sourceNode == lit::config::kReceiverNodeId &&
                         reply.destinationNode == lit::config::kSenderNodeId &&
                         reply.transferId == transferId &&
                         (sequence == lit::kNoSequence || reply.sequence == sequence);
    if (matches) {
      return true;
    }

    // Ignore malformed, stale, and unrelated frames without extending the
    // original timeout. pollReceive() has already rearmed the radio; starting
    // it again here could clear an IRQ that arrived in this narrow window.
  }
  return false;
}

void sendAbort(std::uint32_t transferId, lit::AbortReason reason) {
  const std::uint8_t payload[] = {static_cast<std::uint8_t>(reason)};
  (void)transmitPacket(lit::PacketType::Abort, transferId, 0U, payload, sizeof(payload), false);
}

StartResult exchangeStart(std::uint32_t transferId, const lit::StartMetadata& metadata) {
  std::uint8_t payload[lit::kStartMetadataBytes]{};
  if (!lit::encodeStartMetadata(metadata, payload, sizeof(payload))) {
    Serial.println("could not encode image metadata");
    return StartResult::Failed;
  }

  for (std::uint8_t attempt = 0; attempt < lit::config::kImageMaxControlRetries; ++attempt) {
    if (!transmitPacket(lit::PacketType::Start, transferId, 0U, payload, sizeof(payload), true)) {
      continue;
    }

    lit::PacketView reply{};
    if (!waitForReply(lit::PacketType::StartAck, transferId, 0U, reply)) {
      Serial.printf("START ACK timeout (%u/%u)\n", attempt + 1U,
                    lit::config::kImageMaxControlRetries);
      continue;
    }

    lit::StartAck ack{};
    if (!lit::decodeStartAck(reply.payload, reply.payloadLength, ack)) {
      continue;
    }
    switch (ack.status) {
      case lit::StartStatus::Accepted:
        if (ack.windowChunks != lit::kWindowChunks || metadata.chunkBytes > ack.maxChunkBytes) {
          Serial.println("receiver negotiated incompatible transfer limits");
          return StartResult::Failed;
        }
        return StartResult::Accepted;
      case lit::StartStatus::AlreadyComplete:
        if (ack.detail == metadata.imageCrc32) {
          return StartResult::AlreadyComplete;
        }
        return StartResult::Failed;
      case lit::StartStatus::Busy:
        Serial.printf("receiver is busy with transfer %08lx; aborting stale session\n",
                      static_cast<unsigned long>(ack.detail));
        if (ack.detail != 0U) {
          sendAbort(ack.detail, lit::AbortReason::SenderRestarted);
        }
        break;
      default:
        Serial.printf("receiver rejected START with status %u (detail=%lu)\n",
                      static_cast<unsigned>(ack.status), static_cast<unsigned long>(ack.detail));
        return StartResult::Failed;
    }
  }
  return StartResult::Failed;
}

ExchangeResult pollWindow(std::uint32_t transferId, std::uint16_t base,
                          std::uint8_t& receivedBitmap) {
  for (std::uint8_t attempt = 0; attempt < lit::config::kImageMaxControlRetries; ++attempt) {
    if (!transmitPacket(lit::PacketType::Poll, transferId, base, nullptr, 0U, true)) {
      continue;
    }

    lit::PacketView reply{};
    if (!waitForReply(lit::PacketType::WindowAck, transferId, base, reply)) {
      Serial.printf("window %u ACK timeout (%u/%u)\n", base, attempt + 1U,
                    lit::config::kImageMaxControlRetries);
      continue;
    }

    lit::WindowAck ack{};
    if (!lit::decodeWindowAck(reply.payload, reply.payloadLength, ack)) {
      continue;
    }
    if (ack.status == lit::WindowStatus::UnknownTransfer) {
      return ExchangeResult::ReceiverRestarted;
    }
    if (ack.status != lit::WindowStatus::Ok) {
      Serial.printf("receiver rejected window %u with status %u\n", base,
                    static_cast<unsigned>(ack.status));
      return ExchangeResult::Failed;
    }
    receivedBitmap = ack.receivedBitmap;
    return ExchangeResult::Ok;
  }
  return ExchangeResult::Failed;
}

ExchangeResult sendWindow(const std::uint8_t* image, const lit::StartMetadata& metadata,
                          std::uint32_t transferId, std::uint16_t base) {
  const std::uint8_t expected = lit::expectedWindowMask(base, metadata.chunkCount);
  std::uint8_t missing = expected;

  for (std::uint8_t round = 0; round < lit::config::kImageMaxWindowRounds; ++round) {
    for (std::uint8_t bit = 0; bit < lit::kWindowChunks; ++bit) {
      const std::uint8_t flag = static_cast<std::uint8_t>(1U << bit);
      if ((missing & flag) == 0U) {
        continue;
      }

      const std::uint16_t sequence = static_cast<std::uint16_t>(base + bit);
      const std::size_t payloadLength = lit::expectedChunkLength(metadata, sequence);
      const std::size_t offset = static_cast<std::size_t>(sequence) * metadata.chunkBytes;
      if (payloadLength == 0U || payloadLength > lit::kMaxPayloadBytes) {
        return ExchangeResult::Failed;
      }

      if (!transmitPacket(lit::PacketType::Data, transferId, sequence, image + offset,
                          static_cast<std::uint8_t>(payloadLength), false)) {
        Serial.printf("DATA %u failed; it remains missing\n", sequence);
      }
      delay(interPacketGapMs());
    }

    std::uint8_t received = 0U;
    const ExchangeResult pollResult = pollWindow(transferId, base, received);
    if (pollResult != ExchangeResult::Ok) {
      return pollResult;
    }
    missing = static_cast<std::uint8_t>(expected & ~received);
    Serial.printf("window %u: received=0x%02x expected=0x%02x round=%u\n", base, received, expected,
                  round + 1U);
    if (missing == 0U) {
      return ExchangeResult::Ok;
    }

    delay(100U + (esp_random() % 200U));
  }

  Serial.printf("window %u exhausted its retransmission budget\n", base);
  return ExchangeResult::Failed;
}

ExchangeResult exchangeFinish(std::uint32_t transferId, const lit::StartMetadata& metadata) {
  for (std::uint8_t attempt = 0; attempt < lit::config::kImageMaxControlRetries; ++attempt) {
    if (!transmitPacket(lit::PacketType::Finish, transferId, metadata.chunkCount, nullptr, 0U,
                        true)) {
      continue;
    }

    lit::PacketView reply{};
    if (!waitForReply(lit::PacketType::FinishAck, transferId, lit::kNoSequence, reply)) {
      Serial.printf("FINISH ACK timeout (%u/%u)\n", attempt + 1U,
                    lit::config::kImageMaxControlRetries);
      continue;
    }

    lit::FinishAck ack{};
    if (!lit::decodeFinishAck(reply.payload, reply.payloadLength, ack)) {
      continue;
    }
    if (ack.status == lit::FinishStatus::Ok && ack.computedImageCrc32 == metadata.imageCrc32) {
      if (reply.sequence != metadata.chunkCount) {
        continue;
      }
      return ExchangeResult::Ok;
    }
    if (ack.status == lit::FinishStatus::Missing ||
        ack.status == lit::FinishStatus::UnknownTransfer) {
      if (ack.status == lit::FinishStatus::Missing) {
        Serial.printf("receiver reports first missing fragment %u\n", reply.sequence);
      }
      return ExchangeResult::ReceiverRestarted;
    }

    Serial.printf("receiver rejected completed image: status=%u crc=%08lx\n",
                  static_cast<unsigned>(ack.status),
                  static_cast<unsigned long>(ack.computedImageCrc32));
    return ExchangeResult::Failed;
  }
  return ExchangeResult::Failed;
}

bool transferImage(const CapturedImage& capture) {
  const camera_fb_t* frame = capture.frame;
  lit::StartMetadata metadata{};
  metadata.format = static_cast<std::uint8_t>(lit::ImageFormat::Jpeg);
  metadata.quality = capture.quality;
  metadata.width = static_cast<std::uint16_t>(frame->width);
  metadata.height = static_cast<std::uint16_t>(frame->height);
  metadata.imageBytes = static_cast<std::uint32_t>(frame->len);
  metadata.imageCrc32 = lit::crc32IsoHdlc(frame->buf, frame->len);
  metadata.chunkBytes = static_cast<std::uint16_t>(lit::config::kImageChunkBytes);
  metadata.chunkCount = lit::chunkCountFor(metadata.imageBytes, metadata.chunkBytes);
  if (lit::validateMetadata(metadata) != lit::MetadataError::Ok) {
    Serial.println("captured image does not fit protocol bounds");
    return false;
  }

  const std::uint32_t transferId = newTransferId();
  Serial.printf("transfer %08lx: %lu bytes, %u fragments, crc=%08lx\n",
                static_cast<unsigned long>(transferId),
                static_cast<unsigned long>(metadata.imageBytes), metadata.chunkCount,
                static_cast<unsigned long>(metadata.imageCrc32));

  // A receiver can reboot during a long duty-cycle-paced transfer. Restart the
  // START/window exchange with the same id and metadata a bounded number of
  // times; duplicate DATA remains harmless.
  constexpr std::uint8_t kReceiverRestartAttempts = 2U;
  for (std::uint8_t restart = 0; restart <= kReceiverRestartAttempts; ++restart) {
    const StartResult start = exchangeStart(transferId, metadata);
    if (start == StartResult::AlreadyComplete) {
      Serial.println("receiver already has this completed image");
      return true;
    }
    if (start != StartResult::Accepted) {
      sendAbort(transferId, lit::AbortReason::ReceiverRejected);
      return false;
    }

    bool receiverRestarted = false;
    for (std::uint16_t base = 0; base < metadata.chunkCount;
         base = static_cast<std::uint16_t>(base + lit::kWindowChunks)) {
      const ExchangeResult result = sendWindow(frame->buf, metadata, transferId, base);
      if (result == ExchangeResult::ReceiverRestarted) {
        receiverRestarted = true;
        break;
      }
      if (result != ExchangeResult::Ok) {
        sendAbort(transferId, lit::AbortReason::RetryExhausted);
        return false;
      }
    }
    if (receiverRestarted) {
      Serial.println("receiver lost transfer state; restarting the session");
      continue;
    }

    const ExchangeResult finish = exchangeFinish(transferId, metadata);
    if (finish == ExchangeResult::Ok) {
      Serial.printf("transfer %08lx complete\n", static_cast<unsigned long>(transferId));
      return true;
    }
    if (finish != ExchangeResult::ReceiverRestarted) {
      sendAbort(transferId, lit::AbortReason::ImageCrcMismatch);
      return false;
    }
    Serial.println("receiver requested a session restart at FINISH");
  }

  sendAbort(transferId, lit::AbortReason::RetryExhausted);
  return false;
}

void captureAndTransfer() {
  CapturedImage capture = captureWithinBudget();
  if (capture.frame == nullptr) {
    return;
  }

  const bool success = transferImage(capture);
  esp_camera_fb_return(capture.frame);
  Serial.printf("image transfer %s\n", success ? "succeeded" : "failed");
}

void readSerialCommands() {
  while (Serial.available() > 0) {
    const char command = static_cast<char>(Serial.read());
    if (command == 'c' || command == 'C') {
      serialCaptureRequested = true;
    }
  }
}

}  // namespace

void setup() {
  Serial.begin(115200);
  delay(250);
  Serial.println("\nESP32 LoRa Image Link - sender");
  Serial.printf("radio: %.3f MHz, BW %.1f kHz, SF%u, CR 4/%u\n", lit::config::kFrequencyMHz,
                lit::config::kBandwidthKHz, lit::config::kSpreadingFactor,
                lit::config::kCodingRate);
  Serial.printf("image budget: %u bytes; duty-cycle pacing: %.1f%%\n",
                static_cast<unsigned>(lit::config::kImageMaxBytes),
                lit::config::kDutyCyclePermille / 10.0F);

  if (!initCamera()) {
    return;
  }
  if (!radio.begin()) {
    Serial.printf("radio init failed: %d\n", radio.lastError());
    return;
  }
  if (!radio.startReceive()) {
    Serial.printf("radio initial receive failed: %d\n", radio.lastError());
    return;
  }

  bootTimeMs = millis();
  lastCaptureFinishedMs = bootTimeMs;
  ready = true;
  Serial.println("ready; send 'c' over serial for an on-demand capture");
}

void loop() {
  if (!ready) {
    delay(1000);
    return;
  }

  readSerialCommands();
  const std::uint32_t now = millis();
  const bool startupDue = firstCapturePending &&
                          lit::elapsedAtLeast(now, bootTimeMs, lit::config::kCameraStartupDelayMs);
  const bool intervalDue =
      !firstCapturePending && lit::config::kCameraCaptureIntervalMs > 0U &&
      lit::elapsedAtLeast(now, lastCaptureFinishedMs, lit::config::kCameraCaptureIntervalMs);
  if (startupDue || intervalDue || serialCaptureRequested) {
    firstCapturePending = false;
    serialCaptureRequested = false;
    captureAndTransfer();
    lastCaptureFinishedMs = millis();
  }

  delay(10);
}
