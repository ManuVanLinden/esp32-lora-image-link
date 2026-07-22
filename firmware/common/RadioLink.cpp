#include "RadioLink.h"

namespace {

volatile bool packetReceived = false;
volatile bool receiveInterruptArmed = false;

void IRAM_ATTR onPacketReceived() {
  if (receiveInterruptArmed) {
    packetReceived = true;
  }
}

void clearPacketFlag() {
  noInterrupts();
  packetReceived = false;
  interrupts();
}

bool takePacketFlag() {
  noInterrupts();
  const bool wasSet = packetReceived;
  packetReceived = false;
  interrupts();
  return wasSet;
}

}  // namespace

namespace lit {

RadioLink::RadioLink()
    : spi_(LORA_SPI_HOST),
      module_(static_cast<uint32_t>(config::kChipSelectPin),
              static_cast<uint32_t>(config::kDio0Pin), static_cast<uint32_t>(config::kResetPin),
              static_cast<uint32_t>(config::kDio1Pin), spi_),
      radio_(&module_),
      initialized_(false),
      receiving_(false),
      lastRssi_(0.0F),
      lastSnr_(0.0F),
      lastError_(kErrorNotInitialized) {}

bool RadioLink::begin() {
  receiveInterruptArmed = false;
  clearPacketFlag();
  receiving_ = false;
  initialized_ = false;

  pinMode(config::kChipSelectPin, OUTPUT);
  digitalWrite(config::kChipSelectPin, HIGH);
  spi_.begin(config::kSpiSckPin, config::kSpiMisoPin, config::kSpiMosiPin, config::kChipSelectPin);

  ConfigLoRa_t radioConfig{};
  radioConfig.frequency = config::kFrequencyMHz;
  radioConfig.bandwidth = config::kBandwidthKHz;
  radioConfig.spreadingFactor = config::kSpreadingFactor;
  radioConfig.codingRate = config::kCodingRate;
  radioConfig.syncWord = config::kSyncWord;
  radioConfig.power = config::kTxPowerDbm;
  radioConfig.preambleLength = config::kPreambleLength;

  lastError_ = radio_.begin(radioConfig);
  if (lastError_ != RADIOLIB_ERR_NONE) {
    return false;
  }

  lastError_ = radio_.explicitHeader();
  if (lastError_ != RADIOLIB_ERR_NONE) {
    return false;
  }

  lastError_ = radio_.setCRC(true);
  if (lastError_ != RADIOLIB_ERR_NONE) {
    return false;
  }

  radio_.setPacketReceivedAction(onPacketReceived);
  initialized_ = true;
  lastError_ = RADIOLIB_ERR_NONE;
  return true;
}

bool RadioLink::transmit(const uint8_t* data, size_t length) {
  if (!initialized_) {
    lastError_ = kErrorNotInitialized;
    return false;
  }
  if (data == nullptr || length == 0U || length > RADIOLIB_SX127X_MAX_PACKET_LENGTH) {
    lastError_ = kErrorInvalidArgument;
    return false;
  }

  // DIO0 reports TxDone as well as RxDone. Ignore it while RadioLib performs
  // the blocking transmission so pollReceive() cannot mistake TxDone for data.
  receiveInterruptArmed = false;
  clearPacketFlag();
  receiving_ = false;

  lastError_ = radio_.transmit(data, length);
  return lastError_ == RADIOLIB_ERR_NONE;
}

bool RadioLink::armReceive() {
  clearPacketFlag();
  receiveInterruptArmed = true;
  lastError_ = radio_.startReceive();
  if (lastError_ != RADIOLIB_ERR_NONE) {
    receiveInterruptArmed = false;
    receiving_ = false;
    return false;
  }

  receiving_ = true;
  return true;
}

bool RadioLink::startReceive() {
  if (!initialized_) {
    lastError_ = kErrorNotInitialized;
    return false;
  }
  return armReceive();
}

bool RadioLink::pollReceive(uint8_t* data, size_t capacity, size_t& receivedLength) {
  receivedLength = 0U;
  if (!initialized_) {
    lastError_ = kErrorNotInitialized;
    return false;
  }

  // A transient re-arm failure after the previous packet must not leave the
  // link silently stuck in standby. Retry before inspecting the IRQ flag; a
  // persistent failure remains visible through lastError().
  if (!receiving_ && !armReceive()) {
    return false;
  }

  if (!takePacketFlag()) {
    lastError_ = RADIOLIB_ERR_NONE;
    return false;
  }

  receiveInterruptArmed = false;
  receiving_ = false;

  const size_t packetLength = radio_.getPacketLength();
  int16_t packetState = RADIOLIB_ERR_NONE;
  bool packetRead = false;

  if (packetLength == 0U || packetLength > RADIOLIB_SX127X_MAX_PACKET_LENGTH) {
    packetState = kErrorInvalidPacketLength;
  } else if (data == nullptr || capacity < packetLength) {
    // Drain the FIFO so a bad or oversized peer packet cannot poison the next
    // receive. The SX127x hardware payload limit bounds this stack allocation.
    uint8_t discard[RADIOLIB_SX127X_MAX_PACKET_LENGTH];
    const int16_t drainState = radio_.readData(discard, packetLength);
    packetState = drainState == RADIOLIB_ERR_NONE ? kErrorBufferTooSmall : drainState;
  } else {
    packetState = radio_.readData(data, packetLength);
    if (packetState == RADIOLIB_ERR_NONE) {
      receivedLength = packetLength;
      lastRssi_ = radio_.getRSSI();
      lastSnr_ = radio_.getSNR();
      packetRead = true;
    }
  }

  // Continuous receive is stopped while the FIFO is read. Re-arm immediately;
  // preserve a packet/read error, otherwise expose any re-arm failure.
  const bool rearmed = armReceive();
  const int16_t rearmState = lastError_;
  lastError_ = packetState != RADIOLIB_ERR_NONE ? packetState : rearmState;
  if (!rearmed && packetState == RADIOLIB_ERR_NONE) {
    lastError_ = rearmState;
  }

  return packetRead;
}

uint32_t RadioLink::timeOnAirUs(size_t length) {
  if (!initialized_) {
    lastError_ = kErrorNotInitialized;
    return 0U;
  }
  if (length == 0U || length > RADIOLIB_SX127X_MAX_PACKET_LENGTH) {
    lastError_ = kErrorInvalidArgument;
    return 0U;
  }

  const RadioLibTime_t airtime = radio_.getTimeOnAir(length);
  lastError_ = RADIOLIB_ERR_NONE;
  return static_cast<uint32_t>(airtime);
}

float RadioLink::lastRssi() const {
  return lastRssi_;
}

float RadioLink::lastSnr() const {
  return lastSnr_;
}

int16_t RadioLink::lastError() const {
  return lastError_;
}

}  // namespace lit
