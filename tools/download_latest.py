#!/usr/bin/env python3
"""Download the latest validated JPEG from the receiver access point."""

from __future__ import annotations

import argparse
import os
from pathlib import Path
import tempfile
from urllib.error import HTTPError, URLError
from urllib.request import Request, urlopen


def parse_args() -> argparse.Namespace:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument(
        "url",
        nargs="?",
        default="http://192.168.4.1/latest.jpg",
        help="receiver JPEG URL (default: %(default)s)",
    )
    parser.add_argument(
        "output",
        nargs="?",
        type=Path,
        default=Path("latest.jpg"),
        help="destination path (default: %(default)s)",
    )
    return parser.parse_args()


def main() -> int:
    args = parse_args()
    request = Request(args.url, headers={"User-Agent": "esp32-lora-image-link/1"})
    try:
        with urlopen(request, timeout=20) as response:
            payload = response.read()
    except HTTPError as exc:
        raise SystemExit(f"receiver returned HTTP {exc.code}: {exc.reason}") from exc
    except URLError as exc:
        raise SystemExit(f"could not reach receiver: {exc.reason}") from exc

    if len(payload) < 4 or not payload.startswith(b"\xff\xd8") or not payload.endswith(
        b"\xff\xd9"
    ):
        raise SystemExit("response is not a complete JPEG")

    args.output.parent.mkdir(parents=True, exist_ok=True)
    temporary_name: str | None = None
    try:
        with tempfile.NamedTemporaryFile(
            dir=args.output.parent, prefix=f".{args.output.name}.", delete=False
        ) as temporary:
            temporary.write(payload)
            temporary.flush()
            os.fsync(temporary.fileno())
            temporary_name = temporary.name
        os.replace(temporary_name, args.output)
    finally:
        if temporary_name and os.path.exists(temporary_name):
            os.unlink(temporary_name)

    print(f"saved {len(payload):,} bytes to {args.output}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
