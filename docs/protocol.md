# Telemetry v1

ASCII, exactly one newline-terminated record, maximum 256 bytes:

    IMGT1 GPU-uuid session_hex sequence unix_seconds temperature_c gpu_milliwatts utilization_pct graphics_mhz pstate

The session ID is 16 random bytes in lowercase hex; sequence increases from 1 per process. The GPU UUID is returned by NVML. A reader must reject malformed, unexpected UUID, repeated or out-of-order records, nonfinite/invalid data, and stale data. Unix time is diagnostic; freshness must use local monotonic receipt of distinct validated heartbeats, with a clock-skew/initial-age check or a fresh session handshake at startup. A preexisting file at boot is not a fresh sample. Never refresh the watchdog just because the same file can be read repeatedly. Keep at most one authorized sender per target.

SFTP writes a same-directory temporary file with mode 0600 and prefers the OpenSSH posix-rename extension (libssh2 1.11.1 or newer) for atomic overwrite rename. When unavailable, the standard rename is attempted only with overwrite/atomic flags; the server must be independently verified. Failure must not remove the previous sample or fall back to a non-atomic truncation. If a server cannot support the requested rename semantics, do not use it for live fan control. Verify the server's actual behavior, not merely the library return code.

An experimental read-only BMC adapter is implemented; see [BMC plugin notes](bmc-plugin.md). Native registration and safe cooling integration are not verified. The policy library takes a validated fresh-sample flag; it does not itself authenticate or parse the telemetry file. Keep raw power sensor units separate from watts; this project's policy API expects watts.
