# Security and privacy

ESP32 LoRa Image Link is designed to demonstrate constrained image transport, not to protect sensitive
imagery. Its initial raw-LoRa protocol is unauthenticated and unencrypted.

## Threat model

Assume that someone within radio range can:

- receive and reconstruct transmitted JPEGs;
- identify when captures occur and estimate traffic volume;
- replay previously recorded packets;
- forge metadata, data, or acknowledgements;
- prevent delivery through interference or deliberate jamming; and
- trigger parser paths with malformed packets.

Assume that anyone who joins the receiver's Wi-Fi can retrieve the latest image and status. Serial exposes
operational metadata, and physical access may also allow the stored image or firmware to be extracted.

The protocol CRCs and complete-image checksum protect against accidental corruption. They are not
message authentication codes and do not prove who sent an image.

## Safe use

- Transmit only images whose disclosure is acceptable.
- Obtain consent and comply with privacy, surveillance, and camera-placement laws.
- Do not aim the camera into private property or public areas without a lawful purpose.
- Use a unique, strong Wi-Fi AP password if the firmware supports WPA2 or stronger authentication.
- Keep the receiver on an isolated local network; do not port-forward it or bridge it directly to the
  public Internet.
- Treat serial logs and saved JPEGs as sensitive data. Restrict filesystem permissions and define a
  retention policy.
- Remove credentials and private images before posting logs or bug reports.
- Protect physical access to the ESP32 devices, programming headers, and configuration storage.
- Do not use the link for safety, security, emergency response, or access-control decisions.

An SSID that is not advertised is still discoverable and is not an authentication mechanism. Likewise, a
custom LoRa sync word is a traffic discriminator, not a secret.

## Parser and memory safety requirements

Radio packets and web requests are untrusted input. Firmware must:

- validate message version, type, lengths, fragment indices, window indices, and transfer identity;
- use checked arithmetic before calculating offsets or allocation sizes;
- enforce a compile-time or configured maximum image size;
- reject inconsistent final-fragment lengths;
- publish a JPEG only after exact-length and complete-image checksum validation;
- bound retries, receive timeouts, request sizes, and concurrent clients;
- avoid returning pointers to a latest-image buffer while it is being replaced; and
- reset transfer state cleanly after timeout, checksum failure, or a device restart.

Fuzzing and native malformed-frame tests are encouraged. A packet passing the SX127x PHY CRC is not
trusted merely because the radio considered it intact.

## Wi-Fi receiver

The access point and HTTP service increase the attack surface beyond the LoRa parser. Keep the service
minimal, avoid dynamic path traversal, send correct content lengths, and cap simultaneous clients and
socket timeouts. The web interface should serve only a fully validated latest image; it must never expose
an in-progress buffer.

Do not hard-code a project-wide production password. A checked-in example credential is public even if
the repository later deletes it. Local overrides must remain untracked.

## Adding cryptography later

Encryption is a protocol design change, not a small obfuscation patch. A future secure mode should use a
well-reviewed authenticated-encryption construction, a documented key-provisioning and rotation process,
unique nonces that remain safe across resets, authenticated protocol metadata, and replay handling.

Do not invent a cipher, reuse a nonce with the same key, use CRC as authentication, or claim security
because payload bytes have been XORed or base64-encoded. Cryptographic overhead must be included in
fragment sizing and airtime estimates.

## Reporting vulnerabilities

Follow the private process in the repository root [SECURITY.md](../SECURITY.md). Do not demonstrate a
radio or web vulnerability against equipment you do not own or have explicit permission to test.
