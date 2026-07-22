#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

namespace lit {

// LoRa Image Transfer protocol v1 wire format. All multibyte integers are
// little-endian; packets are encoded byte-by-byte and never by casting structs.
//
//   0..1   magic (0x4c, 0x49 / "LI")
//   2      version
//   3      packet type
//   4      flags (zero in v1)
//   5..6   source node
//   7..8   destination node
//   9..12  nonzero transfer id
//   13..14 sequence
//   15     payload length N
//   16..   N payload bytes
//   end-2  CRC-16/CCITT-FALSE, little-endian, over header and payload

inline constexpr std::uint8_t kMagic0 = 0x4c;
inline constexpr std::uint8_t kMagic1 = 0x49;
inline constexpr std::uint8_t kProtocolVersion = 1;
inline constexpr std::size_t kHeaderBytes = 16;
inline constexpr std::size_t kCrcBytes = 2;
inline constexpr std::size_t kEnvelopeBytes = kHeaderBytes + kCrcBytes;
inline constexpr std::size_t kMaxPayloadBytes = 200;
inline constexpr std::size_t kMaxPacketBytes = kEnvelopeBytes + kMaxPayloadBytes;
inline constexpr std::uint32_t kMaxImageBytes = 15U * 1024U;
inline constexpr std::uint16_t kMinChunkBytes = 32;
inline constexpr std::uint16_t kDefaultChunkBytes = 200;
inline constexpr std::uint16_t kMaxChunkBytes = 200;
inline constexpr std::uint8_t kWindowChunks = 8;
inline constexpr std::uint16_t kMaxFragments =
    static_cast<std::uint16_t>((kMaxImageBytes + kMinChunkBytes - 1U) / kMinChunkBytes);
inline constexpr std::uint16_t kNoSequence = 0xffff;
inline constexpr std::uint16_t kBroadcastNode = 0xffff;

static_assert(kMaxPacketBytes < 255U, "Protocol frames must stay below the SX127x packet limit");
static_assert(kMaxFragments < kNoSequence,
              "Valid fragment indexes must not collide with the sentinel");

enum class PacketType : std::uint8_t {
  Start = 0x01,
  StartAck = 0x02,
  Data = 0x03,
  Poll = 0x04,
  WindowAck = 0x05,
  Finish = 0x06,
  FinishAck = 0x07,
  Abort = 0x08,
};

struct PacketView {
  PacketType type{PacketType::Start};
  std::uint8_t flags{0};
  std::uint16_t sourceNode{0};
  std::uint16_t destinationNode{0};
  std::uint32_t transferId{0};
  std::uint16_t sequence{0};
  const std::uint8_t* payload{nullptr};
  std::uint8_t payloadLength{0};
};

enum class PacketError : std::uint8_t {
  Ok = 0,
  NullArgument,
  BufferTooSmall,
  PacketTooShort,
  PacketTooLong,
  BadMagic,
  UnsupportedVersion,
  UnknownType,
  UnsupportedFlags,
  InvalidTransferId,
  PayloadTooLarge,
  InvalidPayloadLength,
  LengthMismatch,
  CrcMismatch,
};

const char* packetErrorString(PacketError error) noexcept;
bool isKnownPacketType(PacketType type) noexcept;
bool isPayloadLengthValid(PacketType type, std::size_t length) noexcept;

PacketError encodePacket(const PacketView& packet, std::uint8_t* output, std::size_t capacity,
                         std::size_t& written) noexcept;
PacketError decodePacket(const std::uint8_t* wire, std::size_t length, PacketView& packet) noexcept;

std::uint16_t crc16CcittFalse(const std::uint8_t* data, std::size_t length) noexcept;
std::uint32_t crc32IsoHdlc(const std::uint8_t* data, std::size_t length) noexcept;

enum class ImageFormat : std::uint8_t {
  Jpeg = 1,
};

struct StartMetadata {
  std::uint8_t format{static_cast<std::uint8_t>(ImageFormat::Jpeg)};
  std::uint8_t quality{0};
  std::uint16_t width{0};
  std::uint16_t height{0};
  std::uint32_t imageBytes{0};
  std::uint32_t imageCrc32{0};
  std::uint16_t chunkBytes{kDefaultChunkBytes};
  std::uint16_t chunkCount{0};
};

inline constexpr std::size_t kStartMetadataBytes = 18;

enum class MetadataError : std::uint8_t {
  Ok = 0,
  UnsupportedFormat,
  InvalidDimensions,
  InvalidImageSize,
  InvalidChunkSize,
  InvalidChunkCount,
};

MetadataError validateMetadata(const StartMetadata& metadata) noexcept;
bool metadataEqual(const StartMetadata& lhs, const StartMetadata& rhs) noexcept;
bool encodeStartMetadata(const StartMetadata& metadata, std::uint8_t* output,
                         std::size_t capacity) noexcept;
bool decodeStartMetadata(const std::uint8_t* payload, std::size_t length,
                         StartMetadata& metadata) noexcept;

enum class StartStatus : std::uint8_t {
  Accepted = 0,
  Busy = 1,
  BadMetadata = 2,
  TooLarge = 3,
  NoMemory = 4,
  IdConflict = 5,
  AlreadyComplete = 6,
  StorageUnavailable = 7,
};

struct StartAck {
  StartStatus status{StartStatus::Accepted};
  std::uint8_t windowChunks{kWindowChunks};
  std::uint16_t maxChunkBytes{kMaxChunkBytes};
  std::uint32_t detail{0};
};

inline constexpr std::size_t kStartAckBytes = 8;
bool encodeStartAck(const StartAck& ack, std::uint8_t* output, std::size_t capacity) noexcept;
bool decodeStartAck(const std::uint8_t* payload, std::size_t length, StartAck& ack) noexcept;

enum class WindowStatus : std::uint8_t {
  Ok = 0,
  UnknownTransfer = 1,
  BadWindow = 2,
};

struct WindowAck {
  WindowStatus status{WindowStatus::Ok};
  std::uint8_t receivedBitmap{0};
};

inline constexpr std::size_t kWindowAckBytes = 2;
bool encodeWindowAck(const WindowAck& ack, std::uint8_t* output, std::size_t capacity) noexcept;
bool decodeWindowAck(const std::uint8_t* payload, std::size_t length, WindowAck& ack) noexcept;

enum class FinishStatus : std::uint8_t {
  Ok = 0,
  Missing = 1,
  BadImageCrc = 2,
  UnknownTransfer = 3,
  StorageError = 4,
};

struct FinishAck {
  FinishStatus status{FinishStatus::Ok};
  std::uint32_t computedImageCrc32{0};
};

inline constexpr std::size_t kFinishAckBytes = 5;
bool encodeFinishAck(const FinishAck& ack, std::uint8_t* output, std::size_t capacity) noexcept;
bool decodeFinishAck(const std::uint8_t* payload, std::size_t length, FinishAck& ack) noexcept;

enum class AbortReason : std::uint8_t {
  Unspecified = 0,
  RetryExhausted = 1,
  SenderRestarted = 2,
  ReceiverRejected = 3,
  ImageCrcMismatch = 4,
};

std::uint16_t chunkCountFor(std::uint32_t imageBytes, std::uint16_t chunkBytes) noexcept;
std::size_t expectedChunkLength(const StartMetadata& metadata, std::uint16_t sequence) noexcept;
bool isValidWindowBase(std::uint16_t base, std::uint16_t chunkCount) noexcept;
std::uint8_t expectedWindowMask(std::uint16_t base, std::uint16_t chunkCount) noexcept;

// Wrap-safe for Arduino/ESP32 millisecond counters when interval < 2^31 ms.
constexpr bool elapsedAtLeast(std::uint32_t now, std::uint32_t since,
                              std::uint32_t interval) noexcept {
  return static_cast<std::uint32_t>(now - since) >= interval;
}

enum class AssemblerError : std::uint8_t {
  Ok = 0,
  NullBuffer,
  BufferTooSmall,
  InvalidMetadata,
};

enum class FragmentResult : std::uint8_t {
  Stored = 0,
  Duplicate,
  NotStarted,
  NullData,
  SequenceOutOfRange,
  LengthMismatch,
};

enum class VerifyResult : std::uint8_t {
  Complete = 0,
  NotStarted,
  Incomplete,
  CrcMismatch,
};

// Reassembles into memory owned by the caller. The class performs no allocation;
// its only internal storage is the fragment-received bitmap.
class ImageAssembler {
 public:
  ImageAssembler() noexcept = default;

  AssemblerError begin(const StartMetadata& metadata, std::uint8_t* imageBuffer,
                       std::size_t capacity) noexcept;
  void reset() noexcept;

  bool started() const noexcept { return started_; }
  bool matches(const StartMetadata& metadata) const noexcept;
  FragmentResult addFragment(std::uint16_t sequence, const std::uint8_t* data,
                             std::size_t length) noexcept;
  bool hasFragment(std::uint16_t sequence) const noexcept;
  std::uint8_t windowBitmap(std::uint16_t base) const noexcept;
  std::uint16_t firstMissing() const noexcept;
  std::uint16_t receivedCount() const noexcept { return receivedCount_; }
  bool complete() const noexcept;
  std::uint32_t computedCrc32() const noexcept;
  VerifyResult verify() const noexcept;

  const StartMetadata& metadata() const noexcept { return metadata_; }
  std::uint8_t* data() noexcept { return buffer_; }
  const std::uint8_t* data() const noexcept { return buffer_; }
  std::size_t size() const noexcept {
    return started_ ? static_cast<std::size_t>(metadata_.imageBytes) : 0U;
  }

 private:
  static constexpr std::size_t kBitmapBytes = (kMaxFragments + 7U) / 8U;

  StartMetadata metadata_{};
  std::uint8_t* buffer_{nullptr};
  std::size_t capacity_{0};
  std::array<std::uint8_t, kBitmapBytes> received_{};
  std::uint16_t receivedCount_{0};
  bool started_{false};
};

}  // namespace lit
