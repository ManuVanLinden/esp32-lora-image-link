#include <Arduino.h>
#include <FS.h>
#include <LittleFS.h>
#include <WebServer.h>
#include <WiFi.h>
#include <esp_partition.h>

#include <cstddef>
#include <cstdint>

#include <LoRaImageProtocol.hpp>

#include "../common/DutyCycleLimiter.hpp"
#include "../common/RadioLink.h"
#include "LoRaConfig.hpp"

namespace {

constexpr char kLatestImagePath[] = "/latest.jpg";
constexpr char kTemporaryImagePath[] = "/latest.tmp";
constexpr char kBackupImagePath[] = "/latest.bak";
constexpr char kFilesystemPartitionLabel[] = "spiffs";

static_assert(lit::config::kImageMaxBytes <= lit::kMaxImageBytes,
              "receiver image buffer exceeds protocol v1 maximum");

lit::RadioLink radio;
lit::DutyCycleLimiter dutyCycle(lit::config::kDutyCyclePermille);
lit::ImageAssembler assembler;
WebServer webServer(80);

std::uint8_t imageBuffer[lit::config::kImageMaxBytes]{};
std::uint8_t rxWire[lit::kMaxPacketBytes]{};
std::uint8_t txWire[lit::kMaxPacketBytes]{};

bool ready = false;
bool filesystemReady = false;
bool webServerReady = false;
std::uint16_t activeSource = 0;
std::uint32_t activeTransferId = 0;
std::uint32_t activeLastPacketMs = 0;

struct CompletedTransfer {
  bool valid{false};
  std::uint16_t source{0};
  std::uint32_t transferId{0};
  lit::StartMetadata metadata{};
};

struct PublishedImage {
  bool valid{false};
  std::uint32_t transferId{0};
  std::uint32_t imageBytes{0};
  std::uint32_t imageCrc32{0};
  std::uint16_t width{0};
  std::uint16_t height{0};
  std::uint32_t receivedAtMs{0};
  float rssi{0.0F};
  float snr{0.0F};
};

struct FailedFinish {
  bool valid{false};
  std::uint16_t source{0};
  std::uint32_t transferId{0};
  std::uint16_t sequence{0};
  lit::FinishAck ack{};
};

CompletedTransfer completed;
PublishedImage published;
FailedFinish failedFinish;

bool activeMatches(const lit::PacketView& packet) {
  return assembler.started() && packet.sourceNode == activeSource &&
         packet.transferId == activeTransferId;
}

bool completedMatches(const lit::PacketView& packet) {
  return completed.valid && packet.sourceNode == completed.source &&
         packet.transferId == completed.transferId;
}

bool failedFinishMatches(const lit::PacketView& packet) {
  return failedFinish.valid && packet.sourceNode == failedFinish.source &&
         packet.transferId == failedFinish.transferId;
}

void clearActiveTransfer() {
  assembler.reset();
  activeSource = 0;
  activeTransferId = 0;
  activeLastPacketMs = 0;
}

bool transmitResponse(lit::PacketType type, std::uint16_t destination, std::uint32_t transferId,
                      std::uint16_t sequence, const std::uint8_t* payload,
                      std::uint8_t payloadLength) {
  lit::PacketView response{};
  response.type = type;
  response.sourceNode = lit::config::kReceiverNodeId;
  response.destinationNode = destination;
  response.transferId = transferId;
  response.sequence = sequence;
  response.payload = payload;
  response.payloadLength = payloadLength;

  std::size_t wireLength = 0;
  const lit::PacketError encodeError =
      lit::encodePacket(response, txWire, sizeof(txWire), wireLength);
  if (encodeError != lit::PacketError::Ok) {
    Serial.printf("response encode failed: %s\n", lit::packetErrorString(encodeError));
    return false;
  }

  // Give the sender time to leave TX and arm DIO0 for reception.
  delay(lit::config::kAckTurnaroundMs);
  const std::uint64_t pacingMs = dutyCycle.remainingMs();
  if (pacingMs >= 1000U) {
    Serial.printf("ACK duty-cycle pacing: %llu s\n",
                  static_cast<unsigned long long>((pacingMs + 999U) / 1000U));
  }
  dutyCycle.waitForPermit();

  const std::uint32_t airtimeUs = radio.timeOnAirUs(wireLength);
  const bool sent = radio.transmit(txWire, wireLength);
  dutyCycle.recordTransmit(airtimeUs);
  if (!sent) {
    Serial.printf("response transmit failed: %d\n", radio.lastError());
  }
  if (!radio.startReceive()) {
    Serial.printf("receive re-arm failed: %d\n", radio.lastError());
    return false;
  }
  return sent;
}

void sendStartAck(const lit::PacketView& request, const lit::StartAck& ack) {
  std::uint8_t payload[lit::kStartAckBytes]{};
  if (lit::encodeStartAck(ack, payload, sizeof(payload))) {
    (void)transmitResponse(lit::PacketType::StartAck, request.sourceNode, request.transferId, 0U,
                           payload, sizeof(payload));
  }
}

void sendWindowAck(const lit::PacketView& request, const lit::WindowAck& ack) {
  std::uint8_t payload[lit::kWindowAckBytes]{};
  if (lit::encodeWindowAck(ack, payload, sizeof(payload))) {
    (void)transmitResponse(lit::PacketType::WindowAck, request.sourceNode, request.transferId,
                           request.sequence, payload, sizeof(payload));
  }
}

void sendFinishAck(const lit::PacketView& request, std::uint16_t sequence,
                   const lit::FinishAck& ack) {
  std::uint8_t payload[lit::kFinishAckBytes]{};
  if (lit::encodeFinishAck(ack, payload, sizeof(payload))) {
    (void)transmitResponse(lit::PacketType::FinishAck, request.sourceNode, request.transferId,
                           sequence, payload, sizeof(payload));
  }
}

bool writeLatestImage(const std::uint8_t* data, std::size_t length) {
  if (!filesystemReady || data == nullptr || length == 0U) {
    return false;
  }

  LittleFS.remove(kTemporaryImagePath);
  File output = LittleFS.open(kTemporaryImagePath, FILE_WRITE);
  if (!output) {
    Serial.println("could not open temporary image file");
    return false;
  }
  const std::size_t written = output.write(data, length);
  output.flush();
  output.close();
  if (written != length) {
    Serial.printf("short filesystem write: %u/%u bytes\n", static_cast<unsigned>(written),
                  static_cast<unsigned>(length));
    LittleFS.remove(kTemporaryImagePath);
    return false;
  }

  // LittleFS can atomically replace an existing file. Prefer that path so a
  // reset cannot create a window with no published image.
  if (LittleFS.rename(kTemporaryImagePath, kLatestImagePath)) {
    LittleFS.remove(kBackupImagePath);
    return true;
  }

  // Some FS implementations reject rename-over-existing. Preserve the last
  // complete image and use a recoverable two-rename fallback.
  LittleFS.remove(kBackupImagePath);
  const bool hadPrevious = LittleFS.exists(kLatestImagePath);
  if (hadPrevious && !LittleFS.rename(kLatestImagePath, kBackupImagePath)) {
    Serial.println("could not preserve the previous image");
    LittleFS.remove(kTemporaryImagePath);
    return false;
  }

  if (!LittleFS.rename(kTemporaryImagePath, kLatestImagePath)) {
    Serial.println("could not publish the new image");
    if (hadPrevious) {
      (void)LittleFS.rename(kBackupImagePath, kLatestImagePath);
    }
    LittleFS.remove(kTemporaryImagePath);
    return false;
  }
  LittleFS.remove(kBackupImagePath);
  return true;
}

bool storedJpegLooksComplete(const char* path, std::size_t& length) {
  length = 0U;
  File image = LittleFS.open(path, FILE_READ);
  if (!image) {
    return false;
  }

  const std::size_t fileLength = image.size();
  std::uint8_t first[2]{};
  std::uint8_t last[2]{};
  const bool sizeValid = fileLength >= 4U && fileLength <= lit::kMaxImageBytes;
  const bool firstRead = sizeValid && image.read(first, sizeof(first)) == sizeof(first);
  const bool lastRead = firstRead &&
                        image.seek(static_cast<std::uint32_t>(fileLength - 2U), SeekSet) &&
                        image.read(last, sizeof(last)) == sizeof(last);
  image.close();

  if (!lastRead || first[0] != 0xffU || first[1] != 0xd8U || last[0] != 0xffU || last[1] != 0xd9U) {
    return false;
  }
  length = fileLength;
  return true;
}

bool recoverLatestImage() {
  if (!filesystemReady) {
    return false;
  }

  std::size_t imageLength = 0U;
  if (storedJpegLooksComplete(kLatestImagePath, imageLength)) {
    LittleFS.remove(kTemporaryImagePath);
    LittleFS.remove(kBackupImagePath);
    published.valid = true;
    published.imageBytes = static_cast<std::uint32_t>(imageLength);
    return true;
  }

  std::size_t backupLength = 0U;
  if (storedJpegLooksComplete(kBackupImagePath, backupLength)) {
    if (LittleFS.exists(kLatestImagePath) && !LittleFS.remove(kLatestImagePath)) {
      Serial.println("could not remove an invalid latest image during recovery");
    } else if (LittleFS.rename(kBackupImagePath, kLatestImagePath)) {
      LittleFS.remove(kTemporaryImagePath);
      published.valid = true;
      published.imageBytes = static_cast<std::uint32_t>(backupLength);
      return true;
    } else {
      Serial.println("could not restore the previous image after interrupted publish");
    }
  }

  // A temporary file has not crossed the atomic publish boundary and is never
  // exposed, even if it contains a full JPEG.
  LittleFS.remove(kTemporaryImagePath);
  return false;
}

bool filesystemPartitionIsErased() {
  const esp_partition_t* partition = esp_partition_find_first(
      ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_DATA_SPIFFS, kFilesystemPartitionLabel);
  if (partition == nullptr) {
    Serial.println("LittleFS partition was not found");
    return false;
  }

  std::uint8_t block[256]{};
  for (std::size_t offset = 0U; offset < partition->size; offset += sizeof(block)) {
    const std::size_t remaining = partition->size - offset;
    const std::size_t bytes = remaining < sizeof(block) ? remaining : sizeof(block);
    if (esp_partition_read(partition, offset, block, bytes) != ESP_OK) {
      Serial.println("could not inspect the LittleFS partition");
      return false;
    }
    for (std::size_t i = 0U; i < bytes; ++i) {
      if (block[i] != 0xffU) {
        return false;
      }
    }
    yield();
  }
  return true;
}

bool mountFilesystemSafely() {
  if (LittleFS.begin(false)) {
    return true;
  }
  if (!filesystemPartitionIsErased()) {
    Serial.println("LittleFS mount failed; preserving the non-empty partition");
    return false;
  }

  Serial.println("initializing an erased LittleFS partition");
  if (!LittleFS.format()) {
    return false;
  }
  return LittleFS.begin(false);
}

void handleStart(const lit::PacketView& packet) {
  lit::StartAck ack{};
  ack.windowChunks = lit::kWindowChunks;
  ack.maxChunkBytes = lit::kMaxChunkBytes;

  lit::StartMetadata metadata{};
  if (packet.sequence != 0U ||
      !lit::decodeStartMetadata(packet.payload, packet.payloadLength, metadata) ||
      lit::validateMetadata(metadata) != lit::MetadataError::Ok) {
    ack.status = lit::StartStatus::BadMetadata;
    sendStartAck(packet, ack);
    return;
  }
  if (metadata.imageBytes > lit::config::kImageMaxBytes) {
    ack.status = lit::StartStatus::TooLarge;
    ack.detail = static_cast<std::uint32_t>(lit::config::kImageMaxBytes);
    sendStartAck(packet, ack);
    return;
  }
  if (!filesystemReady) {
    ack.status = lit::StartStatus::StorageUnavailable;
    sendStartAck(packet, ack);
    return;
  }

  if (completedMatches(packet)) {
    if (lit::metadataEqual(metadata, completed.metadata)) {
      ack.status = lit::StartStatus::AlreadyComplete;
      ack.detail = completed.metadata.imageCrc32;
    } else {
      ack.status = lit::StartStatus::IdConflict;
    }
    sendStartAck(packet, ack);
    return;
  }

  // A fresh START with the same identity explicitly retries a failed FINISH.
  if (failedFinishMatches(packet)) {
    failedFinish.valid = false;
  }

  if (assembler.started()) {
    if (activeMatches(packet)) {
      ack.status =
          assembler.matches(metadata) ? lit::StartStatus::Accepted : lit::StartStatus::IdConflict;
      if (ack.status == lit::StartStatus::Accepted) {
        activeLastPacketMs = millis();
      }
    } else {
      ack.status = lit::StartStatus::Busy;
      ack.detail = activeTransferId;
    }
    sendStartAck(packet, ack);
    return;
  }

  const lit::AssemblerError result = assembler.begin(metadata, imageBuffer, sizeof(imageBuffer));
  if (result != lit::AssemblerError::Ok) {
    ack.status = result == lit::AssemblerError::BufferTooSmall ? lit::StartStatus::TooLarge
                                                               : lit::StartStatus::NoMemory;
    sendStartAck(packet, ack);
    return;
  }

  activeSource = packet.sourceNode;
  activeTransferId = packet.transferId;
  activeLastPacketMs = millis();
  ack.status = lit::StartStatus::Accepted;
  Serial.printf("accepted transfer %08lx: %lu bytes, %u fragments, %ux%u\n",
                static_cast<unsigned long>(activeTransferId),
                static_cast<unsigned long>(metadata.imageBytes), metadata.chunkCount,
                metadata.width, metadata.height);
  sendStartAck(packet, ack);
}

void handleData(const lit::PacketView& packet) {
  if (!activeMatches(packet)) {
    return;
  }

  const lit::FragmentResult result =
      assembler.addFragment(packet.sequence, packet.payload, packet.payloadLength);
  if (result == lit::FragmentResult::Stored || result == lit::FragmentResult::Duplicate) {
    activeLastPacketMs = millis();
  }
}

void handlePoll(const lit::PacketView& packet) {
  lit::WindowAck ack{};
  if (!activeMatches(packet)) {
    ack.status = lit::WindowStatus::UnknownTransfer;
  } else if (!lit::isValidWindowBase(packet.sequence, assembler.metadata().chunkCount)) {
    ack.status = lit::WindowStatus::BadWindow;
  } else {
    ack.status = lit::WindowStatus::Ok;
    ack.receivedBitmap = assembler.windowBitmap(packet.sequence);
    activeLastPacketMs = millis();
    Serial.printf("window %u bitmap=0x%02x progress=%u/%u RSSI=%.1f SNR=%.1f\n", packet.sequence,
                  ack.receivedBitmap, assembler.receivedCount(), assembler.metadata().chunkCount,
                  radio.lastRssi(), radio.lastSnr());
  }
  sendWindowAck(packet, ack);
}

void handleFinish(const lit::PacketView& packet) {
  lit::FinishAck ack{};
  if (completedMatches(packet)) {
    ack.status = lit::FinishStatus::Ok;
    ack.computedImageCrc32 = completed.metadata.imageCrc32;
    sendFinishAck(packet, completed.metadata.chunkCount, ack);
    return;
  }
  if (failedFinishMatches(packet)) {
    sendFinishAck(packet, failedFinish.sequence, failedFinish.ack);
    return;
  }
  if (!activeMatches(packet)) {
    ack.status = lit::FinishStatus::UnknownTransfer;
    sendFinishAck(packet, packet.sequence, ack);
    return;
  }

  activeLastPacketMs = millis();
  if (packet.sequence != assembler.metadata().chunkCount || !assembler.complete()) {
    ack.status = lit::FinishStatus::Missing;
    sendFinishAck(packet, assembler.firstMissing(), ack);
    return;
  }

  ack.computedImageCrc32 = assembler.computedCrc32();
  if (assembler.verify() != lit::VerifyResult::Complete) {
    ack.status = lit::FinishStatus::BadImageCrc;
    failedFinish = {true, activeSource, activeTransferId, assembler.metadata().chunkCount, ack};
    const std::uint16_t sequence = failedFinish.sequence;
    clearActiveTransfer();
    sendFinishAck(packet, sequence, ack);
    return;
  }
  if (!writeLatestImage(assembler.data(), assembler.size())) {
    ack.status = lit::FinishStatus::StorageError;
    failedFinish = {true, activeSource, activeTransferId, assembler.metadata().chunkCount, ack};
    const std::uint16_t sequence = failedFinish.sequence;
    clearActiveTransfer();
    sendFinishAck(packet, sequence, ack);
    return;
  }

  const lit::StartMetadata metadata = assembler.metadata();
  completed.valid = true;
  completed.source = activeSource;
  completed.transferId = activeTransferId;
  completed.metadata = metadata;

  published.valid = true;
  published.transferId = activeTransferId;
  published.imageBytes = metadata.imageBytes;
  published.imageCrc32 = metadata.imageCrc32;
  published.width = metadata.width;
  published.height = metadata.height;
  published.receivedAtMs = millis();
  published.rssi = radio.lastRssi();
  published.snr = radio.lastSnr();

  const std::uint32_t finishedId = activeTransferId;
  failedFinish.valid = false;
  clearActiveTransfer();
  ack.status = lit::FinishStatus::Ok;
  Serial.printf("published transfer %08lx: %lu bytes, crc=%08lx\n",
                static_cast<unsigned long>(finishedId),
                static_cast<unsigned long>(metadata.imageBytes),
                static_cast<unsigned long>(metadata.imageCrc32));
  sendFinishAck(packet, metadata.chunkCount, ack);
}

void handleAbort(const lit::PacketView& packet) {
  if (failedFinishMatches(packet)) {
    failedFinish.valid = false;
  }
  if (!activeMatches(packet)) {
    return;
  }
  const std::uint8_t reason = packet.payload[0];
  Serial.printf("aborted transfer %08lx (reason %u)\n",
                static_cast<unsigned long>(activeTransferId), reason);
  clearActiveTransfer();
}

void handleRadioPacket() {
  std::size_t wireLength = 0;
  if (!radio.pollReceive(rxWire, sizeof(rxWire), wireLength)) {
    if (radio.lastError() != RADIOLIB_ERR_NONE) {
      Serial.printf("radio receive failed: %d\n", radio.lastError());
    }
    return;
  }

  lit::PacketView packet{};
  const lit::PacketError decodeError = lit::decodePacket(rxWire, wireLength, packet);
  if (decodeError != lit::PacketError::Ok) {
    return;
  }
  if (packet.destinationNode != lit::config::kReceiverNodeId ||
      packet.sourceNode != lit::config::kSenderNodeId) {
    return;
  }

  switch (packet.type) {
    case lit::PacketType::Start:
      handleStart(packet);
      break;
    case lit::PacketType::Data:
      handleData(packet);
      break;
    case lit::PacketType::Poll:
      handlePoll(packet);
      break;
    case lit::PacketType::Finish:
      handleFinish(packet);
      break;
    case lit::PacketType::Abort:
      handleAbort(packet);
      break;
    default:
      // A receiver ignores acknowledgements and unknown-direction controls.
      break;
  }
}

String receiverStatusJson() {
  char json[384];
  snprintf(json, sizeof(json),
           "{\"ready\":%s,\"active\":%s,\"activeTransferId\":%lu,"
           "\"receivedFragments\":%u,\"totalFragments\":%u,"
           "\"hasImage\":%s,\"transferId\":%lu,\"bytes\":%lu,"
           "\"width\":%u,\"height\":%u,\"crc32\":\"%08lx\","
           "\"rssi\":%.1f,\"snr\":%.1f}",
           ready ? "true" : "false", assembler.started() ? "true" : "false",
           static_cast<unsigned long>(activeTransferId),
           assembler.started() ? assembler.receivedCount() : 0U,
           assembler.started() ? assembler.metadata().chunkCount : 0U,
           published.valid ? "true" : "false", static_cast<unsigned long>(published.transferId),
           static_cast<unsigned long>(published.imageBytes), published.width, published.height,
           static_cast<unsigned long>(published.imageCrc32), published.rssi, published.snr);
  return String(json);
}

void configureWebServer() {
  webServer.on("/", HTTP_GET, []() {
    String page;
    page.reserve(1800);
    page += F("<!doctype html><html><head><meta charset=utf-8>");
    page += F("<meta name=viewport content='width=device-width,initial-scale=1'>");
    page += F("<meta http-equiv=refresh content=15><title>LoRa Image RX</title>");
    page +=
        F("<style>body{max-width:760px;margin:2rem auto;padding:0 1rem;"
          "font:16px system-ui;background:#101418;color:#e9eef2}"
          "img{max-width:100%;height:auto;image-rendering:auto;border:1px solid #53606a}"
          "code{color:#9dd9ff}.card{background:#192127;padding:1rem;border-radius:10px}</style>"
          "</head><body><h1>ESP32 LoRa Image Link</h1><div class=card>");
    if (published.valid) {
      page += F("<p>Latest validated image: <code>");
      if (published.width > 0U && published.height > 0U) {
        page += String(published.width);
        page += F(" × ");
        page += String(published.height);
        page += F(", ");
      }
      page += String(published.imageBytes);
      page += F(" bytes</code></p><img alt='Latest LoRa image' src='/latest.jpg?id=");
      page += String(published.transferId);
      page += F("'>");
    } else {
      page += F("<p>No complete image has been received yet.</p>");
    }
    page +=
        F("<p><a href='/latest.jpg'>JPEG</a> · <a href='/status.json'>status.json</a>"
          " · page refreshes every 15 seconds</p></div></body></html>");
    webServer.sendHeader("Cache-Control", "no-store");
    webServer.send(200, "text/html", page);
  });

  webServer.on("/status.json", HTTP_GET, []() {
    webServer.sendHeader("Cache-Control", "no-store");
    webServer.send(200, "application/json", receiverStatusJson());
  });

  webServer.on("/latest.jpg", HTTP_GET, []() {
    if (!filesystemReady || !published.valid || !LittleFS.exists(kLatestImagePath)) {
      webServer.send(404, "text/plain", "No complete image received yet.\n");
      return;
    }
    File image = LittleFS.open(kLatestImagePath, FILE_READ);
    if (!image) {
      webServer.send(500, "text/plain", "Could not open the image.\n");
      return;
    }
    webServer.sendHeader("Cache-Control", "no-store");
    webServer.streamFile(image, "image/jpeg");
    image.close();
  });

  webServer.onNotFound([]() { webServer.send(404, "text/plain", "Not found.\n"); });
  webServer.begin();
  webServerReady = true;
}

bool startAccessPoint() {
  WiFi.mode(WIFI_AP);
  if (!WiFi.softAP(lit::config::kReceiverWifiSsid, lit::config::kReceiverWifiPassword)) {
    Serial.println("Wi-Fi access point could not be started");
    return false;
  }
  configureWebServer();
  Serial.printf("Wi-Fi: SSID '%s', open http://%s/\n", lit::config::kReceiverWifiSsid,
                WiFi.softAPIP().toString().c_str());
  return true;
}

}  // namespace

void setup() {
  Serial.begin(115200);
  delay(250);
  Serial.println("\nESP32 LoRa Image Link - receiver");
  Serial.printf("radio: %.3f MHz, BW %.1f kHz, SF%u, CR 4/%u\n", lit::config::kFrequencyMHz,
                lit::config::kBandwidthKHz, lit::config::kSpreadingFactor,
                lit::config::kCodingRate);

  filesystemReady = mountFilesystemSafely();
  if (!filesystemReady) {
    Serial.println("LittleFS mount failed; completed images cannot be published");
  } else if (recoverLatestImage()) {
    Serial.println("a previous latest.jpg is available");
  }

  if (lit::config::kReceiverWifiEnabled) {
    (void)startAccessPoint();
  }
  if (!radio.begin()) {
    Serial.printf("radio init failed: %d\n", radio.lastError());
    return;
  }
  if (!radio.startReceive()) {
    Serial.printf("radio receive start failed: %d\n", radio.lastError());
    return;
  }

  ready = true;
  Serial.println("receiver ready");
}

void loop() {
  if (!ready) {
    if (webServerReady) {
      webServer.handleClient();
    }
    delay(100);
    return;
  }

  handleRadioPacket();
  if (assembler.started() &&
      lit::elapsedAtLeast(millis(), activeLastPacketMs, lit::config::kReceiverSessionTimeoutMs)) {
    Serial.printf("transfer %08lx expired after inactivity\n",
                  static_cast<unsigned long>(activeTransferId));
    clearActiveTransfer();
  }
  if (webServerReady) {
    webServer.handleClient();
  }
  delay(2);
}
