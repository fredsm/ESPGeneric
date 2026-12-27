# Stage 1 validation and hardware qualification

Stage 1 source scope (1A–1X): versioned board bindings, resource-safe driver lifecycle,
native GPIO, I2C, SPI and UART transports, schematic-reviewed S3/P4 profiles,
capability reporting, cross-driver host regression and measured build gates.
It does not activate hardware automatically or establish an electrically qualified board.

## Acceptance matrix

| Gate | Verification |
| --- | --- |
| Board schema and routing | Host strict validation for both targets; unverified generic profiles deny all hardware claims. |
| Ownership | Synthetic failure injection plus simultaneous registered reference board bindings; all 12 claims, duplicate denial, independent buses, reverse teardown and reuse. |
| Native transport | Fake SDK tests of GPIO direction/polarity, I2C bounded transactions and cleanup, SPI retained-buffer timeout recovery, UART partial I/O and console protection. |
| Failure containment | Stale parent/client claims and abandoned callback transactions suppress unsafe cleanup; remaining claims are retained, affected bus is quarantined, manager dependencies are not stopped underneath a failed client. |
| Composition | Native ESP-IDF v5.5.2 on S3/P4: generic minimal, configurable, PSRAM preset, each transport alone, physical reference minimal and integrated, and S3 reference N16R8 minimal PSRAM. |
| Image integrity | Existing ELF symbols, component exclusions, partition map, SDK config, flash arguments, manifest digest and size checks. |
| Hardware | Pending actual board access and explicit physical tests. |

Run `python -m unittest discover -s tests -v`. CI uses the same tests with a host C compiler
and the pinned SDK container. The new native S3 board PSRAM case does not imply
the P4 reference board has a verified PSRAM variant. No test fixture should be flashed.

## Size review

The last Stage 1 integration build (commit 77aa4ea4ccf95b8c6d58a9be56f6cd44d4101f0a,
[CI run 52064383878](https://github.com/fredsm/ESPGeneric/actions/runs/52064383878))
recorded these bytes (binary / linked DIRAM, not free runtime heap):

| Target | Generic minimal | Reference minimal | Reference integrated |
| --- | ---: | ---: | ---: |
| S3 | 169104 / 48879 | 169264 / 48879 | 245200 / 52499 |
| P4 | 177120 / 66568 | 177328 / 66568 | 275216 / 72800 |

The physical profile itself added 160/208 binary bytes respectively and no
linked DIRAM. Integrated case ceilings are now those measured totals plus
8 KiB binary/image and 2 KiB linked DIRAM (image: S3 245083, P4 274906).
No other existing case ceiling changes. The new S3 PSRAM case inherits the
existing generic S3 PSRAM preset's measured proxy baseline and ceilings;
it is not an independent measurement until the first native case passes.
The budget catalog retains its original Stage 0 baseline for existing cases.
CI reports actual measurements on every run, with no automatic rebasing.

The common ownership checks add no global state or wrapper heap. Runtime
native SDK bus allocations and real peak stack/heap use must be measured
after deliberate hardware activation. Linked DIRAM is not that measurement.

## Physical qualification procedure (pending)

1. Before flash: match exact model and revision, flash mode/capacity, PSRAM
   variant, power and programmer routing against [reference boards](reference-boards.md).
   Generic profiles are compile/reference configurations, not universal flash images.
2. Review the artifact manifest, flash map and selected modules. Start with the
   matching minimal profile and no attached external circuits; verify console,
   cold/warm reset, normal and safe boot, and unchanged reserved GPIO behavior.
   Never assume a successful upload means peripheral wiring is correct.
3. Use a separately reviewed explicit hardware test owner, known compatible
   external circuits and appropriate voltage/ground. Validate GPIO input;
   check I2C pull-ups, addresses and bounded fault response; qualify SPI idle CS,
   actual rate and timeout drain; qualify UART framing, idle levels and partial I/O.
   The S3 header I2C has no registered fitted target; add a reviewed device
   declaration before addressing it. Do not scan or write to the P4 onboard codec
   blindly. Integrated firmware only links providers; it cannot serve as an
   automatic electrical test.
4. Repeat independent operations, open/close and contention, measure idle
   and active internal heap, largest free block, task stack high-water and
   native peripheral allocations. Check reset/power-cycle recovery after a
   deliberate, safely induced supported failure. Record the exact commit,
   board revision, external circuit and results.
5. Only mark the board physically qualified after recording those results.
   Do not infer other board revisions, PSRAM capacities or peripheral support.

## Deferred beyond Stage 1

No display, touch, storage, companion radio, audio, camera, Ethernet, USB class
or board peripheral driver is automatically enabled. No asynchronous scheduler,
DMA abstraction, interrupt-driven GPIO, generic scanning or runtime board
discovery was introduced. New services must select their transport at build
time, use logical device IDs, explicitly own readiness and respect the
single-owner-task and dependency-safe stop contracts.
