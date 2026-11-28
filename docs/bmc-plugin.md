# Experimental BMC sensor plugin

**Do not install or load this module into the production BMC yet.** It is a read-only ABI candidate, not a fan controller.

## Observations from the reference platform

Local inspection of the original ARM EABI5 sensor modules showed six chip_sm_* exports. The temperature read callback receives a chip pointer and two integer arguments (function and offset). Reference temperature modules return a numeric reading in r0 and use 0x8000 as the invalid-read sentinel. The original bmcipmi executable also contains dynamic lookup strings for these six exports.

This is partial ABI evidence, not a vendor SDK. Callback serialization, structure semantics, registration, native scaling, sensor failure handling and configuration loading must be confirmed before activation. The module deliberately does not dereference the opaque chip pointer and supports only function 0, offset 0.

The reference root filesystem is read-only cramfs. The native executable contains the format %s/product%04d.conf and /conf; no supported persistent product-configuration override has been established. A writable RAM or flash directory alone does not provide a loader entry point. Do not remount, replace or patch the vendor root filesystem or bypass the management shell.

## Implementation

- Read-only heartbeat file /tmp/imana-gpu-thermal.v1, maximum 256 bytes, regular file, no symlink, no group/other permissions.
- Expected GPU UUID from /data/imana-gpu-thermal/gpu.uuid (root-owned regular file, not group/other writable). It must contain exactly the expected GPU UUID, optionally followed by LF. No device-specific UUID is shipped.
- Strict ASCII parser and bounds, session identity and increasing sequence, three distinct advances after an initial baseline. Local /proc/uptime determines a ten-second timeout. Sender timestamp is checked for nondecreasing order, not used as the local watchdog clock.
- A duplicate does not refresh the watchdog. A stale or new session needs requalification. Missing/invalid/foreign data returns 0x8000, not a fake cool temperature.
- Concurrent reads fail closed instead of blocking. No hardware writes, no network connection, no manual fan mode, no Flash writes.
- Trusted single uploader is assumed; session IDs and sequence numbers are not a cryptographic anti-replay protocol. File ownership, authorized sender, initial-age/session validation and stale fallback must be verified in integration.

## Build and offline tests

    make sensor
    make test

The native test checks strict parsing, heartbeat timeout, qualification and exported symbol presence. CI also cross-builds the ARMv5TE soft-float candidate sensor_gpu.so and records ELF attributes, dynamic dependencies and symbol versions. The reference loader and libc are ARM EABI5, glibc 2.8 (GLIBC_2.4–2.8). The initial CI artifact imported __fstat64_time64@GLIBC_2.34. The ARM adapter now obtains file mode and UID using the kernel fstat64 ABI via libc syscall(), avoiding modern time64 structures. CI rejects newer glibc symbol versions and exercises the ARM metadata adapter under QEMU. This does not establish actual old-kernel behavior, complete loader compatibility or vendor callback semantics. The artifact is experimental regardless of CI status.

## Before BMC deployment

1. Inspect the device's actual libc and loader versions and compare imported symbol versions.
2. Verify a supported module/configuration registration mechanism and correct SDR scaling/failure behavior.
3. Verify plugin read in an isolated harness before allowing native cooling to consume the sensor. No automated install is provided.
4. Keep the already working native power strategy unchanged until temperature input and all failure cases are verified. Never substitute 0x8000 with a plausible cold reading.
