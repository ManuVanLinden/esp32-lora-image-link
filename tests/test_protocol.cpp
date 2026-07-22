#include "LinkTiming.hpp"
#include "LoRaImageProtocol.hpp"

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstring>
#include <iostream>
#include <random>
#include <string>
#include <vector>

namespace {

int failures = 0;

#define CHECK(condition)                                                                    \
  do {                                                                                      \
    if (!(condition)) {                                                                     \
      std::cerr << __FILE__ << ':' << __LINE__ << ": CHECK failed: " << #condition << '\n'; \
      ++failures;                                                                           \
    }                                                                                       \
  } while (false)

#define CHECK_EQ(actual, expected)                                                 \
  do {                                                                             \
    const auto checkActual = (actual);                                             \
    const auto checkExpected = (expected);                                         \
    if (!(checkActual == checkExpected)) {                                         \
      std::cerr << __FILE__ << ':' << __LINE__ << ": CHECK_EQ failed: " << #actual \
                << " != " << #expected << '\n';                                    \
      ++failures;                                                                  \
    }                                                                              \
  } while (false)

lit::StartMetadata metadataFor(const std::vector<std::uint8_t>& image,
                               std::uint16_t chunkBytes = lit::kDefaultChunkBytes) {
  lit::StartMetadata metadata;
  metadata.format = static_cast<std::uint8_t>(lit::ImageFormat::Jpeg);
  metadata.quality = 18;
  metadata.width = 160;
  metadata.height = 120;
  metadata.imageBytes = static_cast<std::uint32_t>(image.size());
  metadata.imageCrc32 = lit::crc32IsoHdlc(image.data(), image.size());
  metadata.chunkBytes = chunkBytes;
  metadata.chunkCount = lit::chunkCountFor(metadata.imageBytes, chunkBytes);
  return metadata;
}

std::vector<std::uint8_t> deterministicImage(std::size_t size) {
  std::vector<std::uint8_t> image(size);
  for (std::size_t i = 0; i < image.size(); ++i) {
    image[i] = static_cast<std::uint8_t>((i * 73U + i / 7U + 0xa5U) & 0xffU);
  }
  if (size >= 4U) {
    image[0] = 0xff;
    image[1] = 0xd8;
    image[size - 2U] = 0xff;
    image[size - 1U] = 0xd9;
  }
  return image;
}

void testCrcVectors() {
  constexpr char kCheck[] = "123456789";
  const auto* bytes = reinterpret_cast<const std::uint8_t*>(kCheck);
  CHECK_EQ(lit::crc16CcittFalse(bytes, 9), 0x29b1U);
  CHECK_EQ(lit::crc32IsoHdlc(bytes, 9), 0xcbf43926U);
  CHECK_EQ(lit::crc16CcittFalse(nullptr, 0), 0xffffU);
  CHECK_EQ(lit::crc32IsoHdlc(nullptr, 0), 0U);
}

void testGoldenPacketAndLittleEndianLayout() {
  lit::PacketView poll;
  poll.type = lit::PacketType::Poll;
  poll.sourceNode = 0x1234;
  poll.destinationNode = 0xabcd;
  poll.transferId = 0x01020304;
  poll.sequence = 0x0010;

  std::array<std::uint8_t, lit::kMaxPacketBytes> encoded{};
  std::size_t written = 0;
  CHECK_EQ(lit::encodePacket(poll, encoded.data(), encoded.size(), written), lit::PacketError::Ok);
  CHECK_EQ(written, 18U);

  // Frozen v1 golden vector. u16/u32 values and the final CRC are little-endian.
  const std::array<std::uint8_t, 18> expected{0x4c, 0x49, 0x01, 0x04, 0x00, 0x34, 0x12, 0xcd, 0xab,
                                              0x04, 0x03, 0x02, 0x01, 0x10, 0x00, 0x00, 0x79, 0xde};
  CHECK(std::equal(expected.begin(), expected.end(), encoded.begin()));

  lit::PacketView decoded;
  CHECK_EQ(lit::decodePacket(encoded.data(), written, decoded), lit::PacketError::Ok);
  CHECK_EQ(decoded.type, lit::PacketType::Poll);
  CHECK_EQ(decoded.sourceNode, 0x1234U);
  CHECK_EQ(decoded.destinationNode, 0xabcdU);
  CHECK_EQ(decoded.transferId, 0x01020304U);
  CHECK_EQ(decoded.sequence, 0x0010U);
  CHECK_EQ(decoded.payloadLength, 0U);

  CHECK_EQ(lit::encodePacket(poll, encoded.data(), 17, written), lit::PacketError::BufferTooSmall);
  poll.transferId = 0;
  CHECK_EQ(lit::encodePacket(poll, encoded.data(), encoded.size(), written),
           lit::PacketError::InvalidTransferId);
}

void testPacketValidation() {
  const std::array<std::uint8_t, 18> golden{0x4c, 0x49, 0x01, 0x04, 0x00, 0x34, 0x12, 0xcd, 0xab,
                                            0x04, 0x03, 0x02, 0x01, 0x10, 0x00, 0x00, 0x79, 0xde};
  lit::PacketView decoded;

  CHECK_EQ(lit::decodePacket(nullptr, golden.size(), decoded), lit::PacketError::NullArgument);
  for (std::size_t length = 0; length < lit::kEnvelopeBytes; ++length) {
    CHECK_EQ(lit::decodePacket(golden.data(), length, decoded), lit::PacketError::PacketTooShort);
  }

  auto changed = golden;
  changed[0] ^= 1U;
  CHECK_EQ(lit::decodePacket(changed.data(), changed.size(), decoded), lit::PacketError::BadMagic);
  changed = golden;
  changed[2] = 2;
  CHECK_EQ(lit::decodePacket(changed.data(), changed.size(), decoded),
           lit::PacketError::UnsupportedVersion);
  changed = golden;
  changed[3] = 0xff;
  CHECK_EQ(lit::decodePacket(changed.data(), changed.size(), decoded),
           lit::PacketError::UnknownType);
  changed = golden;
  changed[4] = 1;
  CHECK_EQ(lit::decodePacket(changed.data(), changed.size(), decoded),
           lit::PacketError::UnsupportedFlags);
  changed = golden;
  std::fill(changed.begin() + 9, changed.begin() + 13, 0);
  CHECK_EQ(lit::decodePacket(changed.data(), changed.size(), decoded),
           lit::PacketError::InvalidTransferId);
  changed = golden;
  changed[13] ^= 0x40U;
  CHECK_EQ(lit::decodePacket(changed.data(), changed.size(), decoded),
           lit::PacketError::CrcMismatch);
  CHECK_EQ(lit::decodePacket(golden.data(), golden.size() - 1U, decoded),
           lit::PacketError::PacketTooShort);

  std::array<std::uint8_t, lit::kMaxPacketBytes + 1U> oversized{};
  std::copy(golden.begin(), golden.end(), oversized.begin());
  CHECK_EQ(lit::decodePacket(oversized.data(), oversized.size(), decoded),
           lit::PacketError::PacketTooLong);

  std::array<std::uint8_t, 19> wrongPollLength{};
  std::copy(golden.begin(), golden.begin() + 16, wrongPollLength.begin());
  wrongPollLength[15] = 1;
  CHECK_EQ(lit::decodePacket(wrongPollLength.data(), wrongPollLength.size(), decoded),
           lit::PacketError::InvalidPayloadLength);

  std::array<std::uint8_t, lit::kMaxPayloadBytes + 1U> tooMuch{};
  lit::PacketView data;
  data.type = lit::PacketType::Data;
  data.transferId = 1;
  data.payload = tooMuch.data();
  data.payloadLength = static_cast<std::uint8_t>(tooMuch.size());
  std::array<std::uint8_t, lit::kMaxPacketBytes> output{};
  std::size_t written = 0;
  CHECK_EQ(lit::encodePacket(data, output.data(), output.size(), written),
           lit::PacketError::PayloadTooLarge);
  data.payloadLength = 0;
  CHECK_EQ(lit::encodePacket(data, output.data(), output.size(), written),
           lit::PacketError::InvalidPayloadLength);

  data.payloadLength = static_cast<std::uint8_t>(lit::kMaxPayloadBytes);
  CHECK_EQ(lit::encodePacket(data, output.data(), output.size(), written), lit::PacketError::Ok);
  CHECK_EQ(written, lit::kMaxPacketBytes);
  CHECK_EQ(lit::decodePacket(output.data(), written, decoded), lit::PacketError::Ok);
  CHECK_EQ(decoded.payloadLength, lit::kMaxPayloadBytes);
}

void testMetadataAndFragmentMath() {
  auto image = deterministicImage(2048);
  const auto source = metadataFor(image, 200);
  CHECK_EQ(lit::validateMetadata(source), lit::MetadataError::Ok);
  CHECK_EQ(source.chunkCount, 11U);
  CHECK_EQ(lit::expectedChunkLength(source, 0), 200U);
  CHECK_EQ(lit::expectedChunkLength(source, 9), 200U);
  CHECK_EQ(lit::expectedChunkLength(source, 10), 48U);
  CHECK_EQ(lit::expectedChunkLength(source, 11), 0U);
  CHECK_EQ(lit::expectedWindowMask(0, source.chunkCount), 0xffU);
  CHECK_EQ(lit::expectedWindowMask(8, source.chunkCount), 0x07U);
  CHECK_EQ(lit::expectedWindowMask(1, source.chunkCount), 0U);

  std::array<std::uint8_t, lit::kStartMetadataBytes> wire{};
  CHECK(lit::encodeStartMetadata(source, wire.data(), wire.size()));
  CHECK_EQ(wire[0], 1U);
  CHECK_EQ(wire[2], 0xa0U);  // width 160, little-endian
  CHECK_EQ(wire[3], 0x00U);
  CHECK_EQ(wire[6], 0x00U);  // 2048 = 0x00000800, little-endian
  CHECK_EQ(wire[7], 0x08U);

  lit::StartMetadata decoded;
  CHECK(lit::decodeStartMetadata(wire.data(), wire.size(), decoded));
  CHECK(lit::metadataEqual(source, decoded));

  auto invalid = source;
  invalid.format = 9;
  CHECK_EQ(lit::validateMetadata(invalid), lit::MetadataError::UnsupportedFormat);
  invalid = source;
  invalid.width = 0;
  CHECK_EQ(lit::validateMetadata(invalid), lit::MetadataError::InvalidDimensions);
  invalid = source;
  invalid.imageBytes = lit::kMaxImageBytes + 1U;
  CHECK_EQ(lit::validateMetadata(invalid), lit::MetadataError::InvalidImageSize);
  invalid = source;
  invalid.chunkBytes = lit::kMinChunkBytes - 1U;
  CHECK_EQ(lit::validateMetadata(invalid), lit::MetadataError::InvalidChunkSize);
  invalid = source;
  ++invalid.chunkCount;
  CHECK_EQ(lit::validateMetadata(invalid), lit::MetadataError::InvalidChunkCount);

  CHECK_EQ(lit::chunkCountFor(200, 200), 1U);
  CHECK_EQ(lit::chunkCountFor(400, 200), 2U);
  CHECK_EQ(lit::chunkCountFor(lit::kMaxImageBytes, 200), 77U);
  CHECK_EQ(lit::chunkCountFor(lit::kMaxImageBytes, lit::kMinChunkBytes), lit::kMaxFragments);
  CHECK_EQ(lit::chunkCountFor(0, 200), 0U);
}

void testAckHelpers() {
  std::array<std::uint8_t, lit::kStartAckBytes> startWire{};
  lit::StartAck start{lit::StartStatus::Busy, lit::kWindowChunks, lit::kMaxChunkBytes, 0xdeadbeefU};
  CHECK(lit::encodeStartAck(start, startWire.data(), startWire.size()));
  CHECK_EQ(startWire[4], 0xefU);  // detail is little-endian
  lit::StartAck decodedStart;
  CHECK(lit::decodeStartAck(startWire.data(), startWire.size(), decodedStart));
  CHECK_EQ(decodedStart.status, lit::StartStatus::Busy);
  CHECK_EQ(decodedStart.detail, 0xdeadbeefU);
  start.status = lit::StartStatus::StorageUnavailable;
  CHECK(lit::encodeStartAck(start, startWire.data(), startWire.size()));
  CHECK(lit::decodeStartAck(startWire.data(), startWire.size(), decodedStart));
  CHECK_EQ(decodedStart.status, lit::StartStatus::StorageUnavailable);
  startWire[0] = 0xff;
  CHECK(!lit::decodeStartAck(startWire.data(), startWire.size(), decodedStart));

  std::array<std::uint8_t, lit::kWindowAckBytes> windowWire{};
  lit::WindowAck window{lit::WindowStatus::Ok, 0xa5};
  CHECK(lit::encodeWindowAck(window, windowWire.data(), windowWire.size()));
  lit::WindowAck decodedWindow;
  CHECK(lit::decodeWindowAck(windowWire.data(), windowWire.size(), decodedWindow));
  CHECK_EQ(decodedWindow.receivedBitmap, 0xa5U);

  std::array<std::uint8_t, lit::kFinishAckBytes> finishWire{};
  lit::FinishAck finish{lit::FinishStatus::StorageError, 0x11223344U};
  CHECK(lit::encodeFinishAck(finish, finishWire.data(), finishWire.size()));
  lit::FinishAck decodedFinish;
  CHECK(lit::decodeFinishAck(finishWire.data(), finishWire.size(), decodedFinish));
  CHECK_EQ(decodedFinish.status, lit::FinishStatus::StorageError);
  CHECK_EQ(decodedFinish.computedImageCrc32, 0x11223344U);
}

void testAssemblerBoundariesDuplicatesAndCrc() {
  const auto image = deterministicImage(2048);
  const auto metadata = metadataFor(image, 200);
  std::vector<std::uint8_t> output(image.size(), 0);
  lit::ImageAssembler assembler;

  CHECK_EQ(assembler.begin(metadata, nullptr, output.size()), lit::AssemblerError::NullBuffer);
  CHECK_EQ(assembler.begin(metadata, output.data(), output.size() - 1U),
           lit::AssemblerError::BufferTooSmall);
  CHECK_EQ(assembler.begin(metadata, output.data(), output.size()), lit::AssemblerError::Ok);
  CHECK(assembler.matches(metadata));
  CHECK_EQ(assembler.verify(), lit::VerifyResult::Incomplete);
  CHECK_EQ(assembler.firstMissing(), 0U);
  CHECK_EQ(assembler.addFragment(metadata.chunkCount, image.data(), 1),
           lit::FragmentResult::SequenceOutOfRange);
  CHECK_EQ(assembler.addFragment(0, image.data(), 199), lit::FragmentResult::LengthMismatch);
  CHECK_EQ(assembler.addFragment(0, nullptr, 200), lit::FragmentResult::NullData);

  // Store out of order, then ensure a conflicting duplicate cannot overwrite.
  for (std::uint16_t sequence = metadata.chunkCount; sequence-- > 0U;) {
    const auto length = lit::expectedChunkLength(metadata, sequence);
    const auto offset = static_cast<std::size_t>(sequence) * metadata.chunkBytes;
    CHECK_EQ(assembler.addFragment(sequence, image.data() + offset, length),
             lit::FragmentResult::Stored);
  }
  std::array<std::uint8_t, 200> different{};
  CHECK_EQ(assembler.addFragment(0, different.data(), different.size()),
           lit::FragmentResult::Duplicate);
  CHECK_EQ(output[0], image[0]);
  CHECK_EQ(assembler.receivedCount(), metadata.chunkCount);
  CHECK_EQ(assembler.firstMissing(), lit::kNoSequence);
  CHECK_EQ(assembler.windowBitmap(0), 0xffU);
  CHECK_EQ(assembler.windowBitmap(8), 0x07U);
  CHECK(assembler.complete());
  CHECK_EQ(assembler.verify(), lit::VerifyResult::Complete);
  CHECK(output == image);

  auto badMetadata = metadata;
  badMetadata.imageCrc32 ^= 1U;
  assembler.reset();
  std::fill(output.begin(), output.end(), 0);
  CHECK_EQ(assembler.begin(badMetadata, output.data(), output.size()), lit::AssemblerError::Ok);
  for (std::uint16_t sequence = 0; sequence < badMetadata.chunkCount; ++sequence) {
    const auto length = lit::expectedChunkLength(badMetadata, sequence);
    const auto offset = static_cast<std::size_t>(sequence) * badMetadata.chunkBytes;
    CHECK_EQ(assembler.addFragment(sequence, image.data() + offset, length),
             lit::FragmentResult::Stored);
  }
  CHECK_EQ(assembler.verify(), lit::VerifyResult::CrcMismatch);
}

void testSelectiveRepeatLossAndDuplicateSimulation() {
  const auto image = deterministicImage(4093);
  const auto metadata = metadataFor(image, 96);
  std::vector<std::uint8_t> output(image.size(), 0);
  lit::ImageAssembler receiver;
  CHECK_EQ(receiver.begin(metadata, output.data(), output.size()), lit::AssemblerError::Ok);

  std::vector<unsigned> transmissions(metadata.chunkCount, 0U);
  const std::array<std::uint16_t, 6> dropFirst{{2, 5, 11, 23, 32, 41}};
  unsigned pollTransmissions = 0;
  unsigned duplicateDeliveries = 0;

  for (std::uint16_t base = 0; base < metadata.chunkCount;
       base = static_cast<std::uint16_t>(base + lit::kWindowChunks)) {
    const std::uint8_t expected = lit::expectedWindowMask(base, metadata.chunkCount);
    std::uint8_t pending = expected;

    for (unsigned round = 0; pending != 0U && round < 5U; ++round) {
      std::vector<std::uint16_t> burst;
      for (std::uint8_t bit = 0; bit < lit::kWindowChunks; ++bit) {
        if ((pending & static_cast<std::uint8_t>(1U << bit)) != 0U) {
          burst.push_back(static_cast<std::uint16_t>(base + bit));
        }
      }
      std::reverse(burst.begin(), burst.end());  // deliberate reordering

      for (const auto sequence : burst) {
        ++transmissions[sequence];
        const bool drop =
            transmissions[sequence] == 1U &&
            std::find(dropFirst.begin(), dropFirst.end(), sequence) != dropFirst.end();
        if (drop) {
          continue;
        }

        const auto length = lit::expectedChunkLength(metadata, sequence);
        const auto offset = static_cast<std::size_t>(sequence) * metadata.chunkBytes;
        lit::PacketView data;
        data.type = lit::PacketType::Data;
        data.sourceNode = 7;
        data.destinationNode = 42;
        data.transferId = 0x76543210U;
        data.sequence = sequence;
        data.payload = image.data() + offset;
        data.payloadLength = static_cast<std::uint8_t>(length);

        std::array<std::uint8_t, lit::kMaxPacketBytes> wire{};
        std::size_t wireLength = 0;
        CHECK_EQ(lit::encodePacket(data, wire.data(), wire.size(), wireLength),
                 lit::PacketError::Ok);
        lit::PacketView decoded;
        CHECK_EQ(lit::decodePacket(wire.data(), wireLength, decoded), lit::PacketError::Ok);
        CHECK_EQ(receiver.addFragment(decoded.sequence, decoded.payload, decoded.payloadLength),
                 lit::FragmentResult::Stored);

        if ((sequence % 9U) == 0U) {
          ++duplicateDeliveries;
          CHECK_EQ(receiver.addFragment(decoded.sequence, decoded.payload, decoded.payloadLength),
                   lit::FragmentResult::Duplicate);
        }
      }

      bool ackReceived = false;
      for (unsigned pollAttempt = 0; pollAttempt < 3U && !ackReceived; ++pollAttempt) {
        ++pollTransmissions;
        lit::PacketView poll;
        poll.type = lit::PacketType::Poll;
        poll.sourceNode = 7;
        poll.destinationNode = 42;
        poll.transferId = 0x76543210U;
        poll.sequence = base;
        std::array<std::uint8_t, lit::kMaxPacketBytes> pollWire{};
        std::size_t pollLength = 0;
        CHECK_EQ(lit::encodePacket(poll, pollWire.data(), pollWire.size(), pollLength),
                 lit::PacketError::Ok);
        if (pollAttempt == 0U && base == 0U) {
          continue;  // lose one POLL; sender re-polls without resending DATA
        }
        lit::PacketView decodedPoll;
        CHECK_EQ(lit::decodePacket(pollWire.data(), pollLength, decodedPoll), lit::PacketError::Ok);

        lit::WindowAck ack{lit::WindowStatus::Ok, receiver.windowBitmap(decodedPoll.sequence)};
        std::array<std::uint8_t, lit::kWindowAckBytes> ackPayload{};
        CHECK(lit::encodeWindowAck(ack, ackPayload.data(), ackPayload.size()));
        lit::PacketView ackPacket;
        ackPacket.type = lit::PacketType::WindowAck;
        ackPacket.sourceNode = 42;
        ackPacket.destinationNode = 7;
        ackPacket.transferId = decodedPoll.transferId;
        ackPacket.sequence = decodedPoll.sequence;
        ackPacket.payload = ackPayload.data();
        ackPacket.payloadLength = static_cast<std::uint8_t>(ackPayload.size());
        std::array<std::uint8_t, lit::kMaxPacketBytes> ackWire{};
        std::size_t ackLength = 0;
        CHECK_EQ(lit::encodePacket(ackPacket, ackWire.data(), ackWire.size(), ackLength),
                 lit::PacketError::Ok);
        if (pollAttempt == 0U && base == 8U) {
          continue;  // lose one ACK; receiver answers duplicate POLL
        }
        lit::PacketView decodedAckPacket;
        CHECK_EQ(lit::decodePacket(ackWire.data(), ackLength, decodedAckPacket),
                 lit::PacketError::Ok);
        lit::WindowAck decodedAck;
        CHECK(lit::decodeWindowAck(decodedAckPacket.payload, decodedAckPacket.payloadLength,
                                   decodedAck));
        pending = static_cast<std::uint8_t>(expected &
                                            static_cast<std::uint8_t>(~decodedAck.receivedBitmap));
        ackReceived = true;
      }
      CHECK(ackReceived);
    }
    CHECK_EQ(pending, 0U);
  }

  CHECK(receiver.complete());
  CHECK_EQ(receiver.verify(), lit::VerifyResult::Complete);
  CHECK(output == image);
  CHECK(pollTransmissions > static_cast<unsigned>((metadata.chunkCount + 7U) / 8U));
  CHECK(duplicateDeliveries > 0U);
  for (std::uint16_t sequence = 0; sequence < metadata.chunkCount; ++sequence) {
    const bool wasDropped =
        std::find(dropFirst.begin(), dropFirst.end(), sequence) != dropFirst.end();
    CHECK_EQ(transmissions[sequence], wasDropped ? 2U : 1U);
  }
}

void testCorruptFrameDoesNotMutateAssembler() {
  const auto image = deterministicImage(300);
  const auto metadata = metadataFor(image, 100);
  std::vector<std::uint8_t> output(image.size(), 0);
  lit::ImageAssembler receiver;
  CHECK_EQ(receiver.begin(metadata, output.data(), output.size()), lit::AssemblerError::Ok);

  lit::PacketView data;
  data.type = lit::PacketType::Data;
  data.sourceNode = 1;
  data.destinationNode = 2;
  data.transferId = 1;
  data.sequence = 0;
  data.payload = image.data();
  data.payloadLength = 100;
  std::array<std::uint8_t, lit::kMaxPacketBytes> wire{};
  std::size_t length = 0;
  CHECK_EQ(lit::encodePacket(data, wire.data(), wire.size(), length), lit::PacketError::Ok);
  wire[lit::kHeaderBytes + 17U] ^= 0x80U;
  lit::PacketView decoded;
  CHECK_EQ(lit::decodePacket(wire.data(), length, decoded), lit::PacketError::CrcMismatch);
  CHECK_EQ(receiver.receivedCount(), 0U);
  CHECK_EQ(receiver.windowBitmap(0), 0U);
}

void testWrapSafeTimeAndParserFuzz() {
  const std::uint32_t since = 0xfffffff0U;
  CHECK(!lit::elapsedAtLeast(0x00000003U, since, 20U));
  CHECK(lit::elapsedAtLeast(0x00000004U, since, 20U));
  CHECK(lit::elapsedAtLeast(0x00000030U, since, 20U));

  std::mt19937 rng(0x4c495431U);
  std::uniform_int_distribution<int> byteDistribution(0, 255);
  std::uniform_int_distribution<int> lengthDistribution(0, 260);
  std::array<std::uint8_t, 260> bytes{};
  for (unsigned iteration = 0; iteration < 10000U; ++iteration) {
    const auto length = static_cast<std::size_t>(lengthDistribution(rng));
    for (std::size_t i = 0; i < length; ++i) {
      bytes[i] = static_cast<std::uint8_t>(byteDistribution(rng));
    }
    lit::PacketView decoded;
    const auto result = lit::decodePacket(bytes.data(), length, decoded);
    if (result == lit::PacketError::Ok) {
      CHECK(lit::isKnownPacketType(decoded.type));
      CHECK_EQ(length, lit::kEnvelopeBytes + static_cast<std::size_t>(decoded.payloadLength));
      CHECK(decoded.payloadLength <= lit::kMaxPayloadBytes);
      CHECK(decoded.transferId != 0U);
    }
  }
}

void testDutyCycleReplyTiming() {
  CHECK_EQ(lit::dutyCycleOffTimeUs(741400U, 10U), 73398600ULL);
  CHECK_EQ(lit::dutyCycleOffTimeUs(741400U, 0U), 0ULL);
  CHECK_EQ(lit::dutyCycleOffTimeUs(741400U, 1000U), 0ULL);

  // At a one-percent duty cycle, this representative slow-PHY ACK requires a
  // 75.18-second bound rather than the configured six-second minimum.
  CHECK_EQ(lit::deriveReplyTimeoutMs(741400U, 10U, 40U, 1000U, 6000U), 75180U);
  CHECK_EQ(lit::deriveReplyTimeoutMs(50000U, 1000U, 40U, 1000U, 6000U), 6000U);
  CHECK_EQ(lit::deriveReplyTimeoutMs(0xffffffffU, 1U, 0U, 0U, 0U), lit::kMaxWrapSafeDurationMs);
}

}  // namespace

int main() {
  testCrcVectors();
  testGoldenPacketAndLittleEndianLayout();
  testPacketValidation();
  testMetadataAndFragmentMath();
  testAckHelpers();
  testAssemblerBoundariesDuplicatesAndCrc();
  testSelectiveRepeatLossAndDuplicateSimulation();
  testCorruptFrameDoesNotMutateAssembler();
  testWrapSafeTimeAndParserFuzz();
  testDutyCycleReplyTiming();

  if (failures != 0) {
    std::cerr << failures << " test assertion(s) failed\n";
    return 1;
  }
  std::cout << "All LoRa image protocol tests passed\n";
  return 0;
}
