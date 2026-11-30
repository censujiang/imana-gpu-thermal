# iMana GPU Thermal

> [!WARNING]
> **NOT FOR PRODUCTION USE — INSUFFICIENTLY VALIDATED.**
>
> This repository is retained for experimental research and development only. Its BMC sensor integration, legacy firmware compatibility and end-to-end thermal protection have not been sufficiently verified. Do not deploy it in production, load the experimental sensor module on a production BMC, or rely on it for unattended cooling.
>
> For the simpler temperature-triggered iMana fan boost approach, see [iMana GPU Boost](https://github.com/censujiang/imana-gpu-boost). Verify hardware compatibility and cooling behavior before deployment; it is not a substitute for independent thermal protection.

**English** | [简体中文](README.zh-CN.md)

Experimental hybrid GPU thermal management for legacy Huawei iMana. Independent project, not affiliated with Huawei.

## Status (0.1.0-alpha)

- Native C/NVML collector for Linux, without Python, CUDA Toolkit or nvidia-smi subprocesses.
- Optional SFTP heartbeat to /tmp/imana-gpu-thermal.v1 with pinned SSH host key.
- Standalone C policy and simulator, cross-built for ARMv5TE soft-float.
- **An experimental read-only sensor_gpu.so ABI candidate is now built for ARMv5TE. Native registration, legacy libc compatibility and cooling integration are not verified; do not load it on a production BMC.** See [BMC plugin notes](docs/bmc-plugin.md).

Existing power-based cooling remains independent. This client collects, reports and simulates; it does not issue fan-control commands or modify GPU power limits, persistence mode or firmware.

## Quick installation (Ubuntu / Debian)

Run on the Linux host or VM that owns the GPU, not on iMana. First verify that the NVIDIA driver works and nvidia-smi detects the GPU.

```bash
curl -fsSL https://raw.githubusercontent.com/censujiang/imana-gpu-thermal/master/install.sh -o install.sh && sudo bash install.sh
```

No manual Git installation or clone is needed. The installer detects the distribution, installs only missing dependencies (including Git when required), downloads the source, builds the client and configures systemd. An existing NVIDIA driver is required; it will not install or replace the driver. Debian/Ubuntu and apt-based derivatives with systemd are supported; other distributions are rejected with an explanation.

[Download install.sh directly](https://raw.githubusercontent.com/censujiang/imana-gpu-thermal/master/install.sh) · [Review the script](https://github.com/censujiang/imana-gpu-thermal/blob/master/install.sh)

If curl is not installed, use wget instead:

```bash
wget -O install.sh https://raw.githubusercontent.com/censujiang/imana-gpu-thermal/master/install.sh && sudo bash install.sh
```

Review the downloaded script before running it as root. To install from a previously downloaded source tree or extracted Linux release archive without cloning, use `sudo bash install.sh --local`.

Alternatively, download a successful artifact from [Actions](https://github.com/censujiang/imana-gpu-thermal/actions) or a published Linux amd64 archive from [Releases](https://github.com/censujiang/imana-gpu-thermal/releases), when available. Verify the archive against SHA256SUMS, extract it and run sudo bash install.sh --local in that directory. Prebuilt binaries require compatible glibc; build from source otherwise. The ARM archive is not the Ubuntu client.

First choose the language: 1 = English (default, press Enter), 2 = Simplified Chinese. Then select GPU index (default 0), interval (default 2 seconds), SFTP upload (default no), and boot autostart with immediate startup (default yes).

Before enabling SFTP, independently verify the SSH host key SHA256 hex fingerprint and confirm the BMC /tmp is RAM-backed, has adequate space and supports atomic overwrite rename. Password entry is masked with asterisks (Ctrl+T toggles visibility); the password is stored in a root-only 0600 file and passed through systemd LoadCredential, not through arguments or environment variables. The installer supports password authentication; for key authentication see manual configuration below.

The installer installs dependencies, creates a dedicated unprivileged account and validates actual NVML access. If SFTP is selected it tests five heartbeats before replacing the service configuration. A failed preflight does not replace existing configuration. During SFTP reconfiguration, the installer temporarily stops an active old service to avoid concurrent writers.

### Service management

```bash
sudo systemctl status gpu-telemetry
sudo journalctl -u gpu-telemetry -f
sudo systemctl enable --now gpu-telemetry
sudo systemctl disable --now gpu-telemetry
```

Repeat the quick installation command to open the management menu (after language selection). An existing installation offers **1) Update (default)** — replace only the executable, keeping configuration, credentials, running state and boot settings; **2) Reinstall / reconfigure** — choose settings again; **3) Uninstall** — stop/disable the service and remove the executable, project-owned service configuration and stored credentials after confirmation; **0) Exit**. For a local checkout, run git pull and sudo bash install.sh --local. Updates preflight NVML and attempt to restore the previous executable if startup fails. Reconfiguration temporarily stops an active uploader during the SFTP preflight and restarts it if that preflight fails. Configuration is in /etc/imana-gpu-thermal/ and the executable is /usr/local/bin/gpu-telemetry. Each heartbeat is logged to the journal; configure retention as needed.

### Uninstall Linux client

Select option 3 in the installer menu. The following manual commands are also available:

```bash
sudo systemctl disable --now gpu-telemetry
sudo rm -f /usr/local/bin/gpu-telemetry /etc/systemd/system/gpu-telemetry.service
sudo rm -f /etc/systemd/system/gpu-telemetry.service.d/10-credentials.conf
sudo rm -f /etc/imana-gpu-thermal/telemetry.env /etc/imana-gpu-thermal/bmc-password
sudo systemctl daemon-reload
```

The dedicated account and system dependencies are retained. No BMC changes are made, but the last heartbeat may remain; a future reader must detect its expiry.

## Manual build

```bash
sudo apt install build-essential pkg-config libssh2-1-dev
make
make test
./build/gpu-telemetry --count 10
```

The NVIDIA driver provides libnvidia-ml.so.1, loaded dynamically. Choose the GPU with --gpu; --interval sets seconds and --count 0 runs continuously. See [protocol](docs/protocol.md). No new valid heartbeat is produced on exit or sampling failure.

## Experimental SFTP

Confirm RAM backing, space and atomic overwrite semantics before upload. Never write frequent heartbeats to flash. Test with --count 5 first.

Use the SHA256 hex digest of an independently trusted SSH public-key blob, not OpenSSH's base64 fingerprint: decode the third field of a verified known_hosts entry from base64, then hash it with sha256sum. Match the algorithm negotiated by libssh2. Never trust unverified ssh-keyscan output.

```bash
./build/gpu-telemetry --host BMC_HOST --user BMC_USER \
  --hostkey-sha256 HEX64 --password-file /path/to/protected-password \
  --ram-confirmed --count 5
```

Alternatively use --key /path/to/private_key and optionally --pubkey /path/to/public_key (dedicated unencrypted key; server must support public-key authentication). Keep credentials out of Git and use password file mode 0600 or stricter. For manual systemd configuration, use a key readable by the service account outside its protected home, or LoadCredential. See [unit](packaging/gpu-telemetry.service) and [example](packaging/gpu-telemetry.env.example).

The client rejects unverified host keys and does not automatically weaken SSH algorithms. Legacy iMana SSH, rename semantics and resource usage require real hardware verification. libssh2 1.11.1 or newer is recommended for the OpenSSH POSIX rename extension; unsupported servers may reject repeated uploads. Only one uploader per target is supported. On SFTP failure the client exits; systemd retries with limits. Successful uploads do not prove fan control.

## Policy

The policy takes max(temperature demand, power demand), never overriding power protection with a lower temperature request.

| System power | GPU cooling demand |
|---|---:|
| Below 180 W | 30% |
| 180–219 W | 60% |
| 220–259 W | 80% |
| 260 W or above | 100% |

| GPU temperature | GPU cooling demand |
|---|---:|
| Below 35°C | 30% |
| 35–39°C | 45% |
| 40–44°C | 60% |
| 45–49°C | 80% |
| 50°C or above | 100% |

Conservative startup and unknown-device handling. Three distinct fresh samples qualify telemetry mode; after ten seconds without a fresh sample, fall back to power. Increase immediately, decrease after a lower demand persists for sixty seconds. Unknown power requests 100%. Confirmed GPU absence contributes no extra demand. Percentages are requests, not actual PWM; native cooling must preserve the maximum of all applicable protections.

```bash
./build/policy-demo
# stdin: monotonic_s presence power_w temperature_c fresh_sample
# presence: 0 absent, 1 present, -1 unknown; power/temp=-1 unknown
# fresh_sample=1 only for a distinct validated recent heartbeat
# 0 1 160 -1 0
# 1 1 180 36 1
# 3 1 180 36 1
# 5 1 180 36 1
```

Offline simulation only. Real cooling requires hardware validation, especially for passive GPUs and single-PSU machines. No protection is disabled and no CPLD, FPGA or firmware is modified.

## CI and releases

GitHub Actions builds amd64, tests policy and mock NVML, checks installer shell syntax, cross-builds the ARMv5TE policy and experimental sensor candidate, records ELF metadata and uploads artifacts for master pushes and PRs. A v* tag creates a prerelease. The ARM build does not establish compatibility with legacy iMana libc, kernel or plugin ABI. Do not upload vendor files or real device identifiers to the public repository.

## BMC integration roadmap

1. Verify heartbeat transfer and overwrite semantics on a RAM-backed path.
2. Verify module ABI, loading, SDR registration, failures and restart behavior via supported vendor extension mechanisms.
3. Add an independent GPU Cooling Demand sensor without spoofing existing sensors.
4. Integrate native Auto cooling while retaining other protections; test link loss, reboot, GPU removal, abnormal power, rapid heating and delayed cooldown.

No automatic BMC installation or firmware replacement is provided before these steps are verified.
