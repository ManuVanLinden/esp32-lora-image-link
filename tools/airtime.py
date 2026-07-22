#!/usr/bin/env python3
"""Estimate ESP32 LoRa Image Link airtime without third-party packages.

This is a planning aid, not a regulatory compliance calculator. Regional rules
can also include dwell-time, listen-before-talk, channel, and power limits.
"""

from __future__ import annotations

import argparse
import math
from dataclasses import dataclass


PROTOCOL_ENVELOPE_BYTES = 18
START_PAYLOAD_BYTES = 18
START_ACK_PAYLOAD_BYTES = 8
WINDOW_ACK_PAYLOAD_BYTES = 2
FINISH_ACK_PAYLOAD_BYTES = 5


@dataclass(frozen=True)
class RadioProfile:
    bandwidth_hz: int
    spreading_factor: int
    coding_rate_denominator: int
    preamble_symbols: int


def lora_airtime_seconds(payload_bytes: int, profile: RadioProfile) -> float:
    """Return explicit-header LoRa packet airtime with PHY CRC enabled."""
    if not 0 <= payload_bytes <= 255:
        raise ValueError("payload must be between 0 and 255 bytes")
    if profile.spreading_factor not in range(7, 13):
        raise ValueError("spreading factor must be from 7 through 12")
    if profile.coding_rate_denominator not in range(5, 9):
        raise ValueError("coding rate must be 5, 6, 7, or 8 (meaning 4/5..4/8)")

    sf = profile.spreading_factor
    symbol_seconds = (2**sf) / profile.bandwidth_hz
    low_data_rate_optimization = 1 if symbol_seconds >= 0.016 else 0
    coding_rate_index = profile.coding_rate_denominator - 4

    numerator = 8 * payload_bytes - 4 * sf + 28 + 16  # explicit header + CRC
    denominator = 4 * (sf - 2 * low_data_rate_optimization)
    payload_blocks = max(math.ceil(numerator / denominator), 0)
    payload_symbols = 8 + payload_blocks * (coding_rate_index + 4)
    preamble_symbols = profile.preamble_symbols + 4.25
    return (preamble_symbols + payload_symbols) * symbol_seconds


def frame_airtime(payload_bytes: int, profile: RadioProfile) -> float:
    return lora_airtime_seconds(PROTOCOL_ENVELOPE_BYTES + payload_bytes, profile)


def estimate_transfer(
    image_bytes: int, chunk_bytes: int, window_chunks: int, profile: RadioProfile
) -> tuple[int, int, float, float]:
    if image_bytes <= 0:
        raise ValueError("image size must be positive")
    if not 32 <= chunk_bytes <= 200:
        raise ValueError("chunk size must be between 32 and 200 bytes")
    if not 1 <= window_chunks <= 8:
        raise ValueError("window size must be between 1 and 8 chunks")

    chunk_count = math.ceil(image_bytes / chunk_bytes)
    window_count = math.ceil(chunk_count / window_chunks)

    sender_airtime = frame_airtime(START_PAYLOAD_BYTES, profile)
    receiver_airtime = frame_airtime(START_ACK_PAYLOAD_BYTES, profile)

    remaining = image_bytes
    for _ in range(chunk_count):
        size = min(remaining, chunk_bytes)
        sender_airtime += frame_airtime(size, profile)
        remaining -= size

    sender_airtime += window_count * frame_airtime(0, profile)  # POLL
    receiver_airtime += window_count * frame_airtime(WINDOW_ACK_PAYLOAD_BYTES, profile)
    sender_airtime += frame_airtime(0, profile)  # FINISH
    receiver_airtime += frame_airtime(FINISH_ACK_PAYLOAD_BYTES, profile)
    return chunk_count, window_count, sender_airtime, receiver_airtime


def format_duration(seconds: float) -> str:
    if seconds < 60:
        return f"{seconds:.2f} s"
    if seconds < 3600:
        return f"{seconds / 60:.2f} min"
    return f"{seconds / 3600:.2f} h"


def parse_args() -> argparse.Namespace:
    parser = argparse.ArgumentParser(
        description="Estimate ideal LoRa airtime for one image transfer."
    )
    parser.add_argument("image_bytes", type=int, help="compressed JPEG size")
    parser.add_argument("--chunk", type=int, default=200, help="DATA bytes (32..200)")
    parser.add_argument("--window", type=int, default=8, help="chunks per ACK window (1..8)")
    parser.add_argument("--bandwidth", type=int, default=125_000, help="bandwidth in Hz")
    parser.add_argument("--sf", type=int, default=7, help="spreading factor (7..12)")
    parser.add_argument(
        "--coding-rate", type=int, default=5, help="denominator in 4/5..4/8"
    )
    parser.add_argument("--preamble", type=int, default=8, help="preamble symbols")
    parser.add_argument(
        "--duty-cycle",
        type=float,
        default=1.0,
        help="percent used for a simple sender lower bound (default: 1.0)",
    )
    return parser.parse_args()


def main() -> int:
    args = parse_args()
    if not 0 < args.duty_cycle <= 100:
        raise SystemExit("--duty-cycle must be greater than 0 and at most 100")

    profile = RadioProfile(
        bandwidth_hz=args.bandwidth,
        spreading_factor=args.sf,
        coding_rate_denominator=args.coding_rate,
        preamble_symbols=args.preamble,
    )
    chunks, windows, sender, receiver = estimate_transfer(
        args.image_bytes, args.chunk, args.window, profile
    )
    duty_lower_bound = sender / (args.duty_cycle / 100.0)

    print(f"Image:              {args.image_bytes:,} bytes")
    print(f"Fragments/windows:  {chunks} / {windows}")
    print(f"Sender RF airtime:  {format_duration(sender)}")
    print(f"Receiver RF airtime:{format_duration(receiver):>12}")
    print(f"Total RF airtime:   {format_duration(sender + receiver)}")
    print(
        f"Sender {args.duty_cycle:g}% lower bound: "
        f"{format_duration(duty_lower_bound)}"
    )
    print("Retries, processing gaps, interference, and regional rules add time.")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
