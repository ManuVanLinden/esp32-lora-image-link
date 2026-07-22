# Image transfer protocol

ESP32 LoRa Image Link uses a compact application protocol over raw SX127x LoRa packets. It is not a
LoRaWAN payload format and does not use LoRaWAN gateways, joins, frame counters, or encryption.

This document describes wire version 1. The protocol implementation and its native golden-frame tests
are authoritative if this document and code ever disagree.

## Goals

- transfer a bounded JPEG larger than one radio packet;
- recover efficiently from ordinary packet loss;
- tolerate duplicate and reordered packets;
- reject stale, malformed, and oversized traffic safely;
- avoid retransmitting fragments that the receiver already has; and
- detect an incomplete or corrupt assembled image before publishing it.

## Version 1 envelope

All multibyte integers are little-endian. A frame has exactly `18 + payloadLength` bytes; trailing bytes
are not permitted.

| Offset | Size | Field | Version 1 rule |
| ---: | ---: | --- | --- |
| 0 | 2 | Magic | Bytes `4c 49` (`LI`) |
| 2 | 1 | Version | `0x01` |
| 3 | 1 | Type | One of the frame types below |
| 4 | 1 | Flags | Must be zero in version 1 |
| 5 | 2 | Source node | Sender node ID |
| 7 | 2 | Destination node | Intended receiver node ID |
| 9 | 4 | Transfer ID | Nonzero identity for this image transfer |
| 13 | 2 | Sequence | Meaning depends on frame type |
| 15 | 1 | Payload length | `0..200` bytes |
| 16 | variable | Payload | Exactly `payloadLength` bytes |
| `16 + payloadLength` | 2 | Frame CRC | CRC-16/CCITT-FALSE, stored little-endian |

The frame CRC covers every byte from the magic through the final payload byte. The maximum version 1
frame is therefore 218 bytes, comfortably below the SX127x PHY payload ceiling. CRC-16/CCITT-FALSE is
used for application framing in addition to the radio's PHY CRC.

### Frame types

| Value | Name | Payload bytes | Purpose | Sequence meaning |
| ---: | --- | ---: | --- | --- |
| `0x01` | `START` | 18 | Announces a JPEG and its fragmentation | Zero |
| `0x02` | `START_ACK` | 8 | Accepts or rejects the transfer setup | Zero |
| `0x03` | `DATA` | 1–200 | Carries JPEG bytes | Fragment index |
| `0x04` | `POLL` | 0 | Requests the current window receipt state | Window base, multiple of 8 |
| `0x05` | `WINDOW_ACK` | 2 | Returns status and receipt bitmap | Window base, multiple of 8 |
| `0x06` | `FINISH` | 0 | Requests final validation/publication | Announced chunk count |
| `0x07` | `FINISH_ACK` | 5 | Reports the final transfer result | Chunk count, or first missing fragment |
| `0x08` | `ABORT` | 1 | Terminates an in-progress transfer | Zero |

Unknown types, unsupported versions, nonzero version 1 flags, invalid lengths, wrong node IDs, zero
transfer IDs, and bad frame CRCs are rejected without changing active transfer state.

### `START` payload

The version 1 `START` payload is exactly 18 bytes:

| Payload offset | Size | Field | Rule |
| ---: | ---: | --- | --- |
| 0 | 1 | Image format | `1` means JPEG |
| 1 | 1 | JPEG quality | Camera driver's numeric quality value |
| 2 | 2 | Width | Pixels |
| 4 | 2 | Height | Pixels |
| 6 | 4 | Image bytes | `1..15360` in version 1 |
| 10 | 4 | Image CRC | CRC-32/ISO-HDLC over the complete JPEG |
| 14 | 2 | Chunk bytes | `32..200`; default is 200 |
| 16 | 2 | Chunk count | Must equal `ceil(imageBytes / chunkBytes)` |

The receiver validates this payload before reserving or clearing image state. A rejected `START` does not
create an active transfer.

### Data and window payloads

A `DATA` payload contains only JPEG bytes. Its sequence is the zero-based fragment index. Every
non-final fragment contains exactly the announced chunk size; the final fragment contains exactly the
remaining image bytes.

`POLL` identifies a window by its base fragment index and carries no image data. `WINDOW_ACK` repeats that
base and carries a status byte followed by an eight-bit receipt bitmap. Bitmap bit `n` corresponds to
fragment `windowBase + n`; a set bit means that valid fragment is present.

### Control payloads

`START_ACK` is exactly eight bytes:

| Payload offset | Size | Field | Meaning |
| ---: | ---: | --- | --- |
| 0 | 1 | Status | See status table below |
| 1 | 1 | Window chunks | `8` in version 1 |
| 2 | 2 | Maximum chunk bytes | Receiver capacity; at most `200` |
| 4 | 4 | Detail | Status-specific little-endian value |

`START_ACK` status values are:

| Value | Name | Detail |
| ---: | --- | --- |
| 0 | `Accepted` | Zero |
| 1 | `Busy` | Active transfer ID |
| 2 | `BadMetadata` | Zero |
| 3 | `TooLarge` | Receiver image capacity when available, otherwise zero |
| 4 | `NoMemory` | Zero |
| 5 | `IdConflict` | Zero |
| 6 | `AlreadyComplete` | Completed image CRC-32 |
| 7 | `StorageUnavailable` | Zero |

`WINDOW_ACK` is exactly two bytes: a status byte followed by the received bitmap. Status `0` is `Ok`,
`1` is `UnknownTransfer`, and `2` is `BadWindow`.

`FINISH` has no payload. `FINISH_ACK` is exactly five bytes: a status byte followed by the receiver's
computed image CRC-32/ISO-HDLC as a little-endian 32-bit integer. Status `0` is `Ok`, `1` is `Missing`,
`2` is `BadImageCrc`, `3` is `UnknownTransfer`, and `4` is `StorageError`. For `Missing`, the envelope
sequence identifies the first missing fragment; otherwise it normally echoes the announced chunk count.

`ABORT` carries exactly one reason byte. Defined reasons are `0` unspecified, `1` retry exhausted, `2`
sender restarted, `3` receiver rejected, and `4` image CRC mismatch. It is best effort and idempotent. A
receiver frees state only when both the source node and transfer ID match the active transfer.

## Eight-fragment selective repeat

After a successful `START`/`START_ACK` exchange, fragments are divided into windows of eight. For each
window:

1. The sender transmits each fragment in the window once.
2. The receiver records valid fragments in an eight-bit bitmap.
3. The sender sends `POLL`, and the receiver returns `WINDOW_ACK` with its bitmap.
4. The sender retransmits only missing fragments.
5. Steps 2–4 repeat until all valid bits are set or the retry/transfer limit is reached.
6. The sender advances to the next window only after completing the current one.

After all windows are complete, the sender sends `FINISH`. The receiver verifies exact length and
CRC-32/ISO-HDLC before promoting the JPEG, then reports success or failure in `FINISH_ACK`. Either side
can use `ABORT` to discard the in-progress state.

The last window may contain fewer than eight real fragments. Bits beyond the announced fragment count
must be ignored or treated as already complete consistently; they must never cause an out-of-range read.

Acknowledgements can also be lost. Repeating a data fragment is harmless: the receiver validates its
identity and index, then marks the already-received bit without copying beyond the target range. A repeated
ACK is likewise harmless. An ACK for another transfer or window does not advance sender state.

## Transfer identity and lifecycle

Every image has an identity that changes across captures and boots sufficiently to distinguish delayed
packets from the current transfer. The receiver tracks only the active transfer and resets its bitmap and
length state when it accepts new metadata.

A receiver must not publish partial bytes. The previous valid JPEG remains available until the new image:

- supplies every announced fragment;
- produces exactly the announced encoded length; and
- passes the whole-image checksum.

On timeout, retry exhaustion, replacement by a newer accepted transfer, or checksum failure, the
in-progress image is discarded.

## Fragment sizing

An SX127x explicit-header packet can carry at most 255 payload bytes. Version 1 limits application payload
to 200 bytes and an entire encoded frame to 218 bytes. A JPEG is limited to 15,360 bytes. The receiver
must enforce that bound even if it has more memory available.

For fragment `i`, the receiver computes the target offset using checked arithmetic. Every packet must
satisfy all of the following before copying:

- supported protocol version and message type;
- correct network/link discriminator, if configured;
- current transfer identity;
- index less than the announced fragment count;
- payload length no greater than fragment capacity;
- offset and end within the announced image length and receiver allocation;
- a full-sized payload for non-final fragments; and
- the exact remaining byte count for the final fragment.

Do not trust a remote total length, fragment count, or payload length merely because the radio packet CRC
passed.

## Timing and retries

Timeouts must account for data and ACK time-on-air, plus any mandatory receiver transmit off-time, at the
configured spreading factor, bandwidth, coding rate, preamble, payload length, and duty-cycle setting. A
fixed short timeout that works at a fast setting can fail systematically at a slow setting. Add processing
margin and keep retry count and overall transfer duration bounded.

The receiver should enter receive mode promptly after transmitting an ACK. The sender should switch to
receive mode promptly after completing a window. If randomized backoff is added, keep it bounded and
include its airtime implications in tests.

## Integrity and security

SX127x packet CRC and the image checksum detect accidental damage. Neither authenticates the sender nor
prevents deliberate modification, observation, replay, or jamming. See [security.md](security.md).

## Versioning rules

Any change that alters serialization or message meaning increments the protocol version. Parsers reject
unsupported versions rather than guessing. Compatible additions should reserve and validate bits
explicitly; senders set reserved bits to zero and receivers reject or ignore them according to the frozen
version specification.

Native tests should preserve golden encoded frames once the first wire layout is released. They should
cover truncation, maximum sizes, endianness, invalid indices, duplicates, reordering, stale ACKs, missing
ACKs, final partial windows, checksum failure, and counter wraparound.
