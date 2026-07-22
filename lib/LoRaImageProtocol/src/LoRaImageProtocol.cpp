#include "LoRaImageProtocol.hpp"

#include <algorithm>
#include <cstring>

namespace lit {
namespace {

std::uint16_t readU16(const std::uint8_t* input) noexcept {
  return static_cast<std::uint16_t>(input[0]) |
         static_cast<std::uint16_t>(static_cast<std::uint16_t>(input[1]) << 8U);
}

std::uint32_t readU32(const std::uint8_t* input) noexcept {
  return static_cast<std::uint32_t>(input[0]) | (static_cast<std::uint32_t>(input[1]) << 8U) |
         (static_cast<std::uint32_t>(input[2]) << 16U) |
         (static_cast<std::uint32_t>(input[3]) << 24U);
}

void writeU16(std::uint8_t* output, std::uint16_t value) noexcept {
  output[0] = static_cast<std::uint8_t>(value & 0xffU);
  output[1] = static_cast<std::uint8_t>((value >> 8U) & 0xffU);
}

void writeU32(std::uint8_t* output, std::uint32_t value) noexcept {
  output[0] = static_cast<std::uint8_t>(value & 0xffU);
  output[1] = static_cast<std::uint8_t>((value >> 8U) & 0xffU);
  output[2] = static_cast<std::uint8_t>((value >> 16U) & 0xffU);
  output[3] = static_cast<std::uint8_t>((value >> 24U) & 0xffU);
}

bool knownStartStatus(StartStatus status) noexcept {
  return static_cast<std::uint8_t>(status) <=
         static_cast<std::uint8_t>(StartStatus::StorageUnavailable);
}

bool knownWindowStatus(WindowStatus status) noexcept {
  return static_cast<std::uint8_t>(status) <= static_cast<std::uint8_t>(WindowStatus::BadWindow);
}

bool knownFinishStatus(FinishStatus status) noexcept {
  return static_cast<std::uint8_t>(status) <= static_cast<std::uint8_t>(FinishStatus::StorageError);
}

}  // namespace

const char* packetErrorString(PacketError error) noexcept {
  switch (error) {
    case PacketError::Ok:
      return "ok";
    case PacketError::NullArgument:
      return "null argument";
    case PacketError::BufferTooSmall:
      return "buffer too small";
    case PacketError::PacketTooShort:
      return "packet too short";
    case PacketError::PacketTooLong:
      return "packet too long";
    case PacketError::BadMagic:
      return "bad magic";
    case PacketError::UnsupportedVersion:
      return "unsupported version";
    case PacketError::UnknownType:
      return "unknown packet type";
    case PacketError::UnsupportedFlags:
      return "unsupported flags";
    case PacketError::InvalidTransferId:
      return "invalid transfer id";
    case PacketError::PayloadTooLarge:
      return "payload too large";
    case PacketError::InvalidPayloadLength:
      return "invalid payload length";
    case PacketError::LengthMismatch:
      return "wire length mismatch";
    case PacketError::CrcMismatch:
      return "CRC mismatch";
  }
  return "unknown error";
}

bool isKnownPacketType(PacketType type) noexcept {
  const auto value = static_cast<std::uint8_t>(type);
  return value >= static_cast<std::uint8_t>(PacketType::Start) &&
         value <= static_cast<std::uint8_t>(PacketType::Abort);
}

bool isPayloadLengthValid(PacketType type, std::size_t length) noexcept {
  switch (type) {
    case PacketType::Start:
      return length == kStartMetadataBytes;
    case PacketType::StartAck:
      return length == kStartAckBytes;
    case PacketType::Data:
      return length >= 1U && length <= kMaxPayloadBytes;
    case PacketType::Poll:
    case PacketType::Finish:
      return length == 0U;
    case PacketType::WindowAck:
      return length == kWindowAckBytes;
    case PacketType::FinishAck:
      return length == kFinishAckBytes;
    case PacketType::Abort:
      return length == 1U;
  }
  return false;
}

std::uint16_t crc16CcittFalse(const std::uint8_t* data, std::size_t length) noexcept {
  std::uint16_t crc = 0xffffU;
  if (data == nullptr && length != 0U) {
    return crc;
  }
  for (std::size_t i = 0; i < length; ++i) {
    crc ^= static_cast<std::uint16_t>(data[i]) << 8U;
    for (std::uint8_t bit = 0; bit < 8U; ++bit) {
      crc = (crc & 0x8000U) != 0U ? static_cast<std::uint16_t>((crc << 1U) ^ 0x1021U)
                                  : static_cast<std::uint16_t>(crc << 1U);
    }
  }
  return crc;
}

std::uint32_t crc32IsoHdlc(const std::uint8_t* data, std::size_t length) noexcept {
  std::uint32_t crc = 0xffffffffU;
  if (data == nullptr && length != 0U) {
    return crc ^ 0xffffffffU;
  }
  for (std::size_t i = 0; i < length; ++i) {
    crc ^= data[i];
    for (std::uint8_t bit = 0; bit < 8U; ++bit) {
      crc = (crc & 1U) != 0U ? (crc >> 1U) ^ 0xedb88320U : crc >> 1U;
    }
  }
  return crc ^ 0xffffffffU;
}

PacketError encodePacket(const PacketView& packet, std::uint8_t* output, std::size_t capacity,
                         std::size_t& written) noexcept {
  written = 0;
  if (output == nullptr || (packet.payload == nullptr && packet.payloadLength != 0U)) {
    return PacketError::NullArgument;
  }
  if (!isKnownPacketType(packet.type)) {
    return PacketError::UnknownType;
  }
  if (packet.flags != 0U) {
    return PacketError::UnsupportedFlags;
  }
  if (packet.transferId == 0U) {
    return PacketError::InvalidTransferId;
  }
  if (packet.payloadLength > kMaxPayloadBytes) {
    return PacketError::PayloadTooLarge;
  }
  if (!isPayloadLengthValid(packet.type, packet.payloadLength)) {
    return PacketError::InvalidPayloadLength;
  }

  const std::size_t total = kEnvelopeBytes + packet.payloadLength;
  if (capacity < total) {
    return PacketError::BufferTooSmall;
  }

  output[0] = kMagic0;
  output[1] = kMagic1;
  output[2] = kProtocolVersion;
  output[3] = static_cast<std::uint8_t>(packet.type);
  output[4] = packet.flags;
  writeU16(output + 5, packet.sourceNode);
  writeU16(output + 7, packet.destinationNode);
  writeU32(output + 9, packet.transferId);
  writeU16(output + 13, packet.sequence);
  output[15] = packet.payloadLength;
  if (packet.payloadLength != 0U) {
    std::memmove(output + kHeaderBytes, packet.payload, packet.payloadLength);
  }

  const auto crc = crc16CcittFalse(output, kHeaderBytes + packet.payloadLength);
  writeU16(output + kHeaderBytes + packet.payloadLength, crc);
  written = total;
  return PacketError::Ok;
}

PacketError decodePacket(const std::uint8_t* wire, std::size_t length,
                         PacketView& packet) noexcept {
  packet = PacketView{};
  if (wire == nullptr) {
    return PacketError::NullArgument;
  }
  if (length < kEnvelopeBytes) {
    return PacketError::PacketTooShort;
  }
  if (length > kMaxPacketBytes) {
    return PacketError::PacketTooLong;
  }
  if (wire[0] != kMagic0 || wire[1] != kMagic1) {
    return PacketError::BadMagic;
  }
  if (wire[2] != kProtocolVersion) {
    return PacketError::UnsupportedVersion;
  }

  const auto type = static_cast<PacketType>(wire[3]);
  if (!isKnownPacketType(type)) {
    return PacketError::UnknownType;
  }
  if (wire[4] != 0U) {
    return PacketError::UnsupportedFlags;
  }
  const std::uint32_t transferId = readU32(wire + 9);
  if (transferId == 0U) {
    return PacketError::InvalidTransferId;
  }

  const std::size_t payloadLength = wire[15];
  if (payloadLength > kMaxPayloadBytes) {
    return PacketError::PayloadTooLarge;
  }
  if (length != kEnvelopeBytes + payloadLength) {
    return PacketError::LengthMismatch;
  }
  if (!isPayloadLengthValid(type, payloadLength)) {
    return PacketError::InvalidPayloadLength;
  }

  const auto expectedCrc = crc16CcittFalse(wire, kHeaderBytes + payloadLength);
  const auto wireCrc = readU16(wire + kHeaderBytes + payloadLength);
  if (wireCrc != expectedCrc) {
    return PacketError::CrcMismatch;
  }

  packet.type = type;
  packet.flags = wire[4];
  packet.sourceNode = readU16(wire + 5);
  packet.destinationNode = readU16(wire + 7);
  packet.transferId = transferId;
  packet.sequence = readU16(wire + 13);
  packet.payload = wire + kHeaderBytes;
  packet.payloadLength = static_cast<std::uint8_t>(payloadLength);
  return PacketError::Ok;
}

std::uint16_t chunkCountFor(std::uint32_t imageBytes, std::uint16_t chunkBytes) noexcept {
  if (imageBytes == 0U || imageBytes > kMaxImageBytes || chunkBytes < kMinChunkBytes ||
      chunkBytes > kMaxChunkBytes) {
    return 0;
  }
  const std::uint32_t count = (imageBytes + static_cast<std::uint32_t>(chunkBytes) - 1U) /
                              static_cast<std::uint32_t>(chunkBytes);
  return count <= kMaxFragments ? static_cast<std::uint16_t>(count) : 0U;
}

MetadataError validateMetadata(const StartMetadata& metadata) noexcept {
  if (metadata.format != static_cast<std::uint8_t>(ImageFormat::Jpeg)) {
    return MetadataError::UnsupportedFormat;
  }
  if (metadata.width == 0U || metadata.height == 0U) {
    return MetadataError::InvalidDimensions;
  }
  if (metadata.imageBytes == 0U || metadata.imageBytes > kMaxImageBytes) {
    return MetadataError::InvalidImageSize;
  }
  if (metadata.chunkBytes < kMinChunkBytes || metadata.chunkBytes > kMaxChunkBytes) {
    return MetadataError::InvalidChunkSize;
  }
  const auto expected = chunkCountFor(metadata.imageBytes, metadata.chunkBytes);
  if (expected == 0U || metadata.chunkCount != expected) {
    return MetadataError::InvalidChunkCount;
  }
  return MetadataError::Ok;
}

bool metadataEqual(const StartMetadata& lhs, const StartMetadata& rhs) noexcept {
  return lhs.format == rhs.format && lhs.quality == rhs.quality && lhs.width == rhs.width &&
         lhs.height == rhs.height && lhs.imageBytes == rhs.imageBytes &&
         lhs.imageCrc32 == rhs.imageCrc32 && lhs.chunkBytes == rhs.chunkBytes &&
         lhs.chunkCount == rhs.chunkCount;
}

bool encodeStartMetadata(const StartMetadata& metadata, std::uint8_t* output,
                         std::size_t capacity) noexcept {
  if (output == nullptr || capacity < kStartMetadataBytes ||
      validateMetadata(metadata) != MetadataError::Ok) {
    return false;
  }
  output[0] = metadata.format;
  output[1] = metadata.quality;
  writeU16(output + 2, metadata.width);
  writeU16(output + 4, metadata.height);
  writeU32(output + 6, metadata.imageBytes);
  writeU32(output + 10, metadata.imageCrc32);
  writeU16(output + 14, metadata.chunkBytes);
  writeU16(output + 16, metadata.chunkCount);
  return true;
}

bool decodeStartMetadata(const std::uint8_t* payload, std::size_t length,
                         StartMetadata& metadata) noexcept {
  metadata = StartMetadata{};
  if (payload == nullptr || length != kStartMetadataBytes) {
    return false;
  }
  metadata.format = payload[0];
  metadata.quality = payload[1];
  metadata.width = readU16(payload + 2);
  metadata.height = readU16(payload + 4);
  metadata.imageBytes = readU32(payload + 6);
  metadata.imageCrc32 = readU32(payload + 10);
  metadata.chunkBytes = readU16(payload + 14);
  metadata.chunkCount = readU16(payload + 16);
  return validateMetadata(metadata) == MetadataError::Ok;
}

bool encodeStartAck(const StartAck& ack, std::uint8_t* output, std::size_t capacity) noexcept {
  if (output == nullptr || capacity < kStartAckBytes || !knownStartStatus(ack.status) ||
      ack.windowChunks != kWindowChunks || ack.maxChunkBytes < kMinChunkBytes ||
      ack.maxChunkBytes > kMaxChunkBytes) {
    return false;
  }
  output[0] = static_cast<std::uint8_t>(ack.status);
  output[1] = ack.windowChunks;
  writeU16(output + 2, ack.maxChunkBytes);
  writeU32(output + 4, ack.detail);
  return true;
}

bool decodeStartAck(const std::uint8_t* payload, std::size_t length, StartAck& ack) noexcept {
  ack = StartAck{};
  if (payload == nullptr || length != kStartAckBytes) {
    return false;
  }
  ack.status = static_cast<StartStatus>(payload[0]);
  ack.windowChunks = payload[1];
  ack.maxChunkBytes = readU16(payload + 2);
  ack.detail = readU32(payload + 4);
  return knownStartStatus(ack.status) && ack.windowChunks == kWindowChunks &&
         ack.maxChunkBytes >= kMinChunkBytes && ack.maxChunkBytes <= kMaxChunkBytes;
}

bool encodeWindowAck(const WindowAck& ack, std::uint8_t* output, std::size_t capacity) noexcept {
  if (output == nullptr || capacity < kWindowAckBytes || !knownWindowStatus(ack.status)) {
    return false;
  }
  output[0] = static_cast<std::uint8_t>(ack.status);
  output[1] = ack.receivedBitmap;
  return true;
}

bool decodeWindowAck(const std::uint8_t* payload, std::size_t length, WindowAck& ack) noexcept {
  ack = WindowAck{};
  if (payload == nullptr || length != kWindowAckBytes) {
    return false;
  }
  ack.status = static_cast<WindowStatus>(payload[0]);
  ack.receivedBitmap = payload[1];
  return knownWindowStatus(ack.status);
}

bool encodeFinishAck(const FinishAck& ack, std::uint8_t* output, std::size_t capacity) noexcept {
  if (output == nullptr || capacity < kFinishAckBytes || !knownFinishStatus(ack.status)) {
    return false;
  }
  output[0] = static_cast<std::uint8_t>(ack.status);
  writeU32(output + 1, ack.computedImageCrc32);
  return true;
}

bool decodeFinishAck(const std::uint8_t* payload, std::size_t length, FinishAck& ack) noexcept {
  ack = FinishAck{};
  if (payload == nullptr || length != kFinishAckBytes) {
    return false;
  }
  ack.status = static_cast<FinishStatus>(payload[0]);
  ack.computedImageCrc32 = readU32(payload + 1);
  return knownFinishStatus(ack.status);
}

std::size_t expectedChunkLength(const StartMetadata& metadata, std::uint16_t sequence) noexcept {
  if (validateMetadata(metadata) != MetadataError::Ok || sequence >= metadata.chunkCount) {
    return 0U;
  }
  if (sequence + 1U < metadata.chunkCount) {
    return metadata.chunkBytes;
  }
  const std::uint32_t offset = static_cast<std::uint32_t>(sequence) * metadata.chunkBytes;
  return static_cast<std::size_t>(metadata.imageBytes - offset);
}

bool isValidWindowBase(std::uint16_t base, std::uint16_t chunkCount) noexcept {
  return chunkCount != 0U && base < chunkCount && (base % kWindowChunks) == 0U;
}

std::uint8_t expectedWindowMask(std::uint16_t base, std::uint16_t chunkCount) noexcept {
  if (!isValidWindowBase(base, chunkCount)) {
    return 0U;
  }
  const auto remaining = static_cast<std::uint16_t>(chunkCount - base);
  if (remaining >= kWindowChunks) {
    return 0xffU;
  }
  return static_cast<std::uint8_t>((1U << remaining) - 1U);
}

AssemblerError ImageAssembler::begin(const StartMetadata& metadata, std::uint8_t* imageBuffer,
                                     std::size_t capacity) noexcept {
  reset();
  if (validateMetadata(metadata) != MetadataError::Ok) {
    return AssemblerError::InvalidMetadata;
  }
  if (imageBuffer == nullptr) {
    return AssemblerError::NullBuffer;
  }
  if (capacity < metadata.imageBytes) {
    return AssemblerError::BufferTooSmall;
  }
  metadata_ = metadata;
  buffer_ = imageBuffer;
  capacity_ = capacity;
  started_ = true;
  return AssemblerError::Ok;
}

void ImageAssembler::reset() noexcept {
  metadata_ = StartMetadata{};
  buffer_ = nullptr;
  capacity_ = 0;
  received_.fill(0U);
  receivedCount_ = 0;
  started_ = false;
}

bool ImageAssembler::matches(const StartMetadata& metadata) const noexcept {
  return started_ && metadataEqual(metadata_, metadata);
}

FragmentResult ImageAssembler::addFragment(std::uint16_t sequence, const std::uint8_t* data,
                                           std::size_t length) noexcept {
  if (!started_) {
    return FragmentResult::NotStarted;
  }
  if (sequence >= metadata_.chunkCount) {
    return FragmentResult::SequenceOutOfRange;
  }
  const auto expected = expectedChunkLength(metadata_, sequence);
  if (length != expected) {
    return FragmentResult::LengthMismatch;
  }
  if (data == nullptr) {
    return FragmentResult::NullData;
  }
  if (hasFragment(sequence)) {
    return FragmentResult::Duplicate;
  }

  const std::uint32_t offset = static_cast<std::uint32_t>(sequence) * metadata_.chunkBytes;
  if (offset > metadata_.imageBytes || length > metadata_.imageBytes - offset ||
      offset > capacity_ || length > capacity_ - offset) {
    return FragmentResult::LengthMismatch;
  }
  std::memcpy(buffer_ + offset, data, length);
  received_[sequence / 8U] |= static_cast<std::uint8_t>(1U << (sequence % 8U));
  ++receivedCount_;
  return FragmentResult::Stored;
}

bool ImageAssembler::hasFragment(std::uint16_t sequence) const noexcept {
  if (!started_ || sequence >= metadata_.chunkCount) {
    return false;
  }
  return (received_[sequence / 8U] & static_cast<std::uint8_t>(1U << (sequence % 8U))) != 0U;
}

std::uint8_t ImageAssembler::windowBitmap(std::uint16_t base) const noexcept {
  if (!started_ || !isValidWindowBase(base, metadata_.chunkCount)) {
    return 0U;
  }
  std::uint8_t result = 0U;
  for (std::uint8_t bit = 0; bit < kWindowChunks; ++bit) {
    const auto sequence = static_cast<std::uint16_t>(base + bit);
    if (sequence < metadata_.chunkCount && hasFragment(sequence)) {
      result |= static_cast<std::uint8_t>(1U << bit);
    }
  }
  return result;
}

std::uint16_t ImageAssembler::firstMissing() const noexcept {
  if (!started_) {
    return kNoSequence;
  }
  for (std::uint16_t sequence = 0; sequence < metadata_.chunkCount; ++sequence) {
    if (!hasFragment(sequence)) {
      return sequence;
    }
  }
  return kNoSequence;
}

bool ImageAssembler::complete() const noexcept {
  return started_ && receivedCount_ == metadata_.chunkCount;
}

std::uint32_t ImageAssembler::computedCrc32() const noexcept {
  if (!started_ || buffer_ == nullptr) {
    return 0U;
  }
  return crc32IsoHdlc(buffer_, metadata_.imageBytes);
}

VerifyResult ImageAssembler::verify() const noexcept {
  if (!started_) {
    return VerifyResult::NotStarted;
  }
  if (!complete()) {
    return VerifyResult::Incomplete;
  }
  return computedCrc32() == metadata_.imageCrc32 ? VerifyResult::Complete
                                                 : VerifyResult::CrcMismatch;
}

}  // namespace lit
