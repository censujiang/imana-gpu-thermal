# iMana GPU Thermal

> [!WARNING]
> **生产环境不可用 — 未经充分验证。**
>
> 本仓库仅保留用于实验研究与开发。BMC 传感器接入、旧版固件兼容性及完整温控保护均未经充分验证。请勿在生产环境部署、向生产 BMC 加载实验性传感器模块，或依赖本项目进行无人值守散热控制。
>
> 如需更简单的 iMana GPU 温度触发风扇加速方案，请参见 [iMana GPU Boost](https://github.com/censujiang/imana-gpu-boost)。部署前仍须验证硬件兼容性及实际散热效果，不可替代独立的温度保护机制。

[English](README.md) | **简体中文**

面向旧版 Huawei iMana 的实验性 GPU 混合温控项目。独立原创实现，非华为官方软件。

## 状态（0.1.0-alpha）

- Linux 原生 C/NVML 采集器：无需 Python、CUDA Toolkit 或 nvidia-smi 子进程。
- 可选 SFTP 心跳上传：固定目标 /tmp/imana-gpu-thermal.v1；校验 SSH 主机密钥，不修改固件。
- 独立 C 温控策略库及命令行模拟器：支持 ARMv5TE soft-float 交叉构建。
- **已实现 ARMv5TE 实验性只读 sensor_gpu.so 候选模块，但旧版 libc 兼容性、传感器注册和原生 cooling 接入尚未验证，不得直接加载到生产 BMC。** 参见 [BMC 插件说明](docs/bmc-plugin.md)。

现有原生功耗温控配置继续独立运行。本项目当前只采集、传输和模拟策略，不发送 IPMI 风扇控制命令。

## 快速安装（Ubuntu / Debian）

在 GPU 所在 Linux 主机或虚拟机中执行，不在 iMana 中执行。先确认 NVIDIA 驱动正常，nvidia-smi 能识别显卡。

```bash
curl -fsSL https://raw.githubusercontent.com/censujiang/imana-gpu-thermal/master/install.sh -o install.sh && sudo bash install.sh
```

无需手动安装 Git 或克隆仓库。安装器自动识别发行版，按需安装缺失依赖（包括 Git）、下载源码、编译客户端并配置 systemd。需要已有可用的 NVIDIA 驱动，不会自动安装或替换显卡驱动。支持使用 apt 和 systemd 的 Debian/Ubuntu 及其衍生发行版，其他发行版将明确提示暂不支持。

[直接下载 install.sh](https://raw.githubusercontent.com/censujiang/imana-gpu-thermal/master/install.sh) · [查看脚本源码](https://github.com/censujiang/imana-gpu-thermal/blob/master/install.sh)

如果没有 curl，可使用 wget：

```bash
wget -O install.sh https://raw.githubusercontent.com/censujiang/imana-gpu-thermal/master/install.sh && sudo bash install.sh
```

以 root 运行前建议先审阅下载的脚本。如果已下载源码或解压 Linux 发布包，可使用 `sudo bash install.sh --local`，无需再次克隆。

也可从 [Actions](https://github.com/censujiang/imana-gpu-thermal/actions) 下载成功构建的 artifact，或从 [Releases](https://github.com/censujiang/imana-gpu-thermal/releases) 下载已发布的 Linux amd64 压缩包（如有）。使用随包 SHA256SUMS 校验后解压，在解压目录执行 sudo bash install.sh --local。预编译文件需要兼容的 glibc；不兼容时从源码构建。ARM 包不是 Ubuntu 客户端。

安装器第一步选择语言：1 = English（默认，直接回车），2 = 简体中文。随后选择 GPU 序号（默认 0）、采样间隔（默认 2 秒）、是否上报 SFTP（默认否）、是否开机自启并立即启动（默认是）。

启用 SFTP 前需独立验证 SSH 主机密钥 SHA256 十六进制指纹，并确认 BMC /tmp 位于 RAM、空间充足且支持原子覆盖重命名。密码默认以星号显示（Ctrl+T 切换明文与隐藏），保存在 root 专用 0600 文件中，由 systemd LoadCredential 传给服务，不进入命令行或环境变量。安装器支持密码认证；公钥认证见下文手动配置。

脚本自动安装依赖、创建低权限服务账户、验证真实 NVML 访问；选择 SFTP 时测试五次上传，再替换服务配置。预检失败不会替换旧配置。重新配置 SFTP 时安装器会临时停止旧服务，避免同时上传。

### 服务管理

```bash
sudo systemctl status gpu-telemetry
sudo journalctl -u gpu-telemetry -f
sudo systemctl enable --now gpu-telemetry
sudo systemctl disable --now gpu-telemetry
```

重复执行上方一键安装命令，选择语言后进入管理菜单。检测到已有安装时，可选 **1）更新（默认）**：只替换程序，保留配置、凭据、运行状态和开机自启设置；**2）重新安装 / 配置**：重新选择各项参数；**3）卸载**：确认后停止并禁用服务，移除本项目程序、服务配置和凭据；**0）退出**。本地源码目录可先 git pull，再运行 sudo bash install.sh --local。更新前验证 NVML，新程序启动失败时尝试恢复旧程序。重新配置 SFTP 时会临时停止旧服务，预检失败则恢复原服务。配置位于 /etc/imana-gpu-thermal/，程序位于 /usr/local/bin/gpu-telemetry。心跳会记入 journal，按需设置日志保留策略。

### 卸载 Linux 客户端

在安装器菜单选择 3 即可，也可以手动执行以下命令：

```bash
sudo systemctl disable --now gpu-telemetry
sudo rm -f /usr/local/bin/gpu-telemetry /etc/systemd/system/gpu-telemetry.service
sudo rm -f /etc/systemd/system/gpu-telemetry.service.d/10-credentials.conf
sudo rm -f /etc/imana-gpu-thermal/telemetry.env /etc/imana-gpu-thermal/bmc-password
sudo systemctl daemon-reload
```

专用账户和系统依赖保留；BMC 不受修改，但可能保留最后一条心跳，未来读取端必须判定过期。

## 手动构建

Ubuntu / Debian:

    sudo apt install build-essential pkg-config libssh2-1-dev
    make
    make test

NVIDIA 驱动提供 libnvidia-ml.so.1。采集器动态加载它，使用 GPU index 0（可通过 --gpu 指定）。

    ./build/gpu-telemetry --count 10

输出每两秒一条心跳，格式见 docs/protocol.md。使用 --interval 设定秒数，--count 0 持续运行。退出或采集失败时不产生新的有效心跳。

## SFTP 上报（实验性）

先确认目标 BMC 的 /tmp 确实在 RAM 文件系统、空间充足，且 SFTP 允许同目录原子覆盖重命名。不要将每两秒写入的遥测文件放在 Flash 上。首次测试建议只用 --count 5。

先通过已有、可信 SSH 主机密钥获得其原始公钥 SHA256 十六进制摘要（不是 OpenSSH 的 base64 表示）。例如在已验证的 known_hosts 中找到对应主机及算法的一行，将第三列 base64 解码，再计算 sha256sum。不要直接信任未经独立验证的 ssh-keyscan 结果。

    ./build/gpu-telemetry --host BMC_HOST --user BMC_USER --hostkey-sha256 HEX64 --password-file /run/credentials/bmc-password --ram-confirmed --count 5

或者使用 --key /path/to/private_key（未加密的专用 SSH 密钥；BMC 必须原生支持公钥认证），可选 --pubkey /path/to/public_key。密码文件应由服务管理器或管理员安全提供，权限 0600 或更严，不要提交到 Git。客户端拒绝未经验证的主机密钥，不自动降低 SSH 算法安全性。旧版 iMana SSH 兼容性、SFTP 原子覆盖和资源消耗仍需实测。建议 libssh2 1.11.1 或更新版本以支持 OpenSSH POSIX rename 扩展。只使用一个上传客户端；不支持多写入者。

若 SFTP 失败，程序退出，systemd 可限速重试。旧心跳应由未来 BMC 适配器判断过期。当前没有 BMC 读取程序，不能凭上传成功认定温控有效。

## 策略

默认采用更保守的 max(温度需求, 功耗需求)，不是允许温度上报覆盖功耗保护。

| 整机功耗 | GPU 策略需求 |
|---|---:|
| <180 W | 30% |
| 180–219 W | 60% |
| 220–259 W | 80% |
| >=260 W | 100% |

| 核心温度 | GPU 策略需求 |
|---|---:|
| <35°C | 30% |
| 35–39°C | 45% |
| 40–44°C | 60% |
| 45–49°C | 80% |
| >=50°C | 100% |

首次启动及未知显卡状态保守保护；连续三个不同且新鲜的有效样本进入温度模式，10 秒无有效新样本回退到功耗。升速立即、降速在候选需求连续保持较低 60 秒后才允许。未知功耗时请求 100%。不检测到显卡时不贡献额外 GPU 散热需求。所有百分比是请求值而非真实 PWM；原厂其它保护须取最大值。

    ./build/policy-demo
    # stdin: monotonic_s presence power_w temperature_c fresh_sample
    # presence: 0=absent, 1=present, -1=unknown; power/temp=-1 unknown
    # fresh_sample=1 only for a distinct, validated and recent heartbeat
    # e.g.:
    # 0 1 160 -1 0
    # 1 1 180 36 1
    # 3 1 180 36 1
    # 5 1 180 36 1

仅用于离线模拟。真实散热必须在硬件上验证，特别是被动散热显卡和单电源机器。此项目不关闭保护、不修改 CPLD、FPGA、BMC 固件、GPU 功耗上限或持久化模式。

## systemd

参考 packaging/gpu-telemetry.service 和 packaging/gpu-telemetry.env.example。先仅本地采集，再手动验证 SFTP。服务默认以专用低权限用户运行；需允许其读取 NVIDIA 设备节点（组权限按实际系统配置）。仅在明确验证 RAM 路径及 SSH 兼容性后配置上报。

## CI / release

GitHub Actions 在 master push / PR 上编译 amd64、测试策略和模拟 NVML、检查安装脚本语法、交叉编译 ARMv5TE 策略库/模拟器及实验性传感器模块，记录 ELF 依赖并上传构建产物。推送 v* 标签时创建预发布版。ARM Linux 交叉构建产物并不保证旧版 iMana libc/内核或插件 ABI 兼容。不要上传原厂文件或真实设备标识到公开仓库。

## BMC 集成路线

1. 在 RAM 路径验证 SFTP 心跳传输和覆盖语义。
2. 通过厂商允许的扩展接口验证模块 ABI、加载位置、SDR 注册、失败处理及重启后恢复。
3. 新增独立 GPU Cooling Demand 传感器；不复用/伪造原有传感器。
4. 原厂 Auto 合并其它散热策略；测试掉线、断电、GPU 移除、异常功耗、温度突升及冷却延迟。

未完成上述验证前，不提供 BMC 自动安装或固件替换脚本。Linux 安装器不涉及 BMC 固件。
