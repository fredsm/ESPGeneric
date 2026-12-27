# Stage 1 — board profiles and hardware abstraction

## 1A–1C: schema, validation and native bindings

- **1A:** Add v2 schema with physical identity, routing reference, logical GPIO/I2C/SPI/UART devices and controller declarations. Preserve v1.
- **1B:** Validate exact fields, target-specific native controller limits, ownership conflicts, safe pin eligibility, directions, device addresses, rates, driver identifiers and references on the host.
- **1C:** Generate immutable named interface/device records and resource masks, exposing a small C lookup API. No allocation, new task, JSON parser or hardware initialization. Unverified profiles remain default-deny.

The standard native build selection remains unchanged. Synthetic fixtures exercise both targets without claiming actual board routing. The default generic reference boards continue using v1. Real driver lifecycle and board qualification remain later Stage 1 work.

## Verification

Run `python -m unittest discover -s tests -v` and the existing native CI matrix for ESP32-S3 and ESP32-P4. Synthetic host C tests compile and exercise the same board component with populated and empty tables. Native builds and size checks are separate from testing physical wiring; do not flash synthetic fixtures.

See [board profile design](board-profiles.md) and [architecture](architecture.md).
