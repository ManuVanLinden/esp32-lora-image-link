# Security policy

## Supported versions

Security fixes are made on the default branch. Until the project publishes its first stable release,
older tags are not guaranteed to receive fixes.

## Reporting a vulnerability

Please use GitHub's **Report a vulnerability** private reporting feature when it is available. If it is
not available, contact the repository owner privately through their GitHub profile. Do not include
private photographs, live credentials, precise device locations, or production radio keys in a report.

Include the affected revision, hardware, configuration, reproduction steps, expected impact, and any
suggested mitigation. Allow maintainers reasonable time to investigate before public disclosure.

## Security boundaries

The radio protocol is raw point-to-point LoRa, not LoRaWAN. The initial protocol provides framing,
reassembly, and accidental-corruption detection; it does **not** provide confidentiality,
authentication, authorization, or replay protection. Anyone with compatible radio equipment and the
same settings may be able to receive images, inject packets, replay traffic, or jam the link.

The receiver creates a local Wi-Fi access point and serves the latest valid JPEG. Treat that access
point as an untrusted network unless authentication is explicitly configured and verified. Do not expose
the receiver directly to the public Internet. A hidden SSID is not a security control.

CRC values detect transmission errors; they are not cryptographic signatures. Do not use this project
for surveillance, safety-critical monitoring, access control, or other applications where delayed,
missing, forged, or disclosed images could cause harm.

See [docs/security.md](docs/security.md) for deployment guidance and the threat model.
