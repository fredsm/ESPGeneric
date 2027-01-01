# Phase 13M–13O | Adaptive workloads

The [firmware catalog](../profiles/firmware-configurations.json) has two offline examples. Run these commands in the ESP-IDF v5.5.2 environment.

```sh
python tools/build.py --configuration devkitc-s3-adaptive-demo
python tools/build.py --configuration guition-p4-adaptive-demo
python -m unittest discover -s tests -p test_adaptive_workloads.py
```

Existing configurations keep their partition maps and service defaults unless they opt in. The two demos enable PSRAM and exercise the same providers. Guition PSRAM still needs physical qualification.

## 13M | Partition planning

Only the flash map must be decided before provisioning. The planner reads the exact board capacity and selected modules. Each factory or A/B slot must fit `resources.flash.application_bytes` plus `growth_bytes`, rounded up to 64 KiB. The preferred percentage uses total flash per slot, rounded down to that alignment. The planner caps it by `max_slot_bytes`, available space and the 3 MiB A/B transport limit. The built image must still leave the requested growth margin.

The first app starts at 0x10000. After the apps, reserve 12 KiB for settings and 8 KiB for A/B metadata when applicable. Internal FAT receives the remainder with a 1 MiB minimum. Single-slot recovery maintains the existing recovery and application offsets and rejects incompatible requests.

Both 16 MiB examples yield two 2,490,368-byte slots and 11,710,464 bytes for FAT before filesystem overhead. Inspect the generated composition, partition CSV, binary table and artifact manifest in the build directory. Changed partition geometry changes OTA compatibility. The build utility blocks direct flashing of planned layouts. Moving data or settings requires a separately reviewed provisioning or migration procedure.

## 13N | FAT storage

Direct categories use [runtime bounds](stage-13g-i.md). Categories with named members stay in the arbitration tables for individual consumers. Use direct rules for these service limits.

| Setting under resources | Runtime behavior in the demos |
| --- | --- |
| storage.volume | Count existing allocated clusters. Reserve 128 KiB per volume, then allow 85% of usable capacity up to 16 MiB. |
| storage.transfer | Split a request of up to 4,096 bytes into 2,048-byte operations, reducing to 512 bytes under pressure. |
| storage.cache | Keep up to 1,024 bytes from a recent read in one optional window per fixed volume. Removable media and writable handles bypass it. |
| handles.files | Admit three of four shared file or directory handles, reducing new admissions to a total of one under pressure. |

Growth checks include cluster rounding and directory expansion. Truncation checks room for a complete maximum record before opening. This conservative check can reject a smaller replacement. Quota failures preserve existing records. There is no automatic deletion, formatting or guarantee of atomic replacement on power failure. Cache allocation failure falls back to ordinary reads. Pressure on a subsequent read, owner close and successful detach discard the window.

## 13O | Cooperative scheduling

The demos admit six of eight FIFO events and two tool slots. [Shared resource pressure](stage-13s-u.md) from low internal heap or fragmentation reduces new tool admissions to one. Existing work keeps its slots.

`cpu.slice_us` bounds each dispatch or pump cooperatively. The demos allow 2,000 microseconds and set `cpu.max_batch` to six. Event dispatch adjusts the batch after measuring elapsed time and tracks high water, drops and time yields. Tool steps rotate first choice between foreground and background. A callback or an event's subscriber group can exceed the window. The scheduler checks between units of work. Static queue storage, task stacks, priorities and watchdog settings remain unchanged.

## Offline evidence and limits

Host tests cover synthetic 4, 8, 16 and 32 MiB layouts, growth and recovery rejection, compatibility, low-space replacement, transfer sizes, repeated reads, missing media and 32 remounts. A simulated 2,100 microsecond cost forces a yield after one unit. Two continuously due tools each ran 500 steps in 1,000 pumps. The separate SD/C6 harness exercises simultaneous traffic using simulated devices.

Native builds check composition and image geometry. Device latency, watchdog behavior, real FAT capacity, wear, card replacement and live radio coexistence still require board testing. [13P–13R](stage-13.md) cover rendering, networking, updates and individual tool integration.
