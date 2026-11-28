# iMana GPU Thermal

面向旧版 Huawei iMana 的实验性 GPU 混合温控项目。独立原创实现，非华为官方软件。

## 状态（0.1.0-alpha）

- Linux 原生 C/NVML 采集器：无需 Python、CUDA Toolkit 或 nvidia-smi 子进程。
- 可选 SFTP 心跳上传：固定目标 /tmp/imana-gpu-thermal.v1；校验 SSH 主机密钥，不修改固件。
- 独立 C 温控策略库及命令行模拟器：支持 ARMv5TE soft-float 交叉构建。
- **尚未实现 iMana 原厂传感器插件 ABI、传感器注册和原生 cooling 接入。ARM 产物不是可直接安装的 BMC 驱动。**

现有原生功耗温控配置继续独立运行。本项目当前只采集、传输和模拟策略，不发送 IPMI 风扇控制命令。

## 构建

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

或者使用 --key /path/to/private_key（未加密的专用 SSH 密钥；BMC 必须原生支持公钥认证），可选 --pubkey /path/to/public_key。密码文件应由服务管理器或管理员安全提供，权限 0600 或更严，不要提交到 Git。客户端拒绝未经验证的主机密钥，不自动降低 SSH 算法安全性。旧版 iMana SSH 兼容性、SFTP 原子覆盖和资源消耗仍需实测。只使用一个上传客户端；不支持多写入者。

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

GitHub Actions 在 master push / PR 上编译 amd64、测试策略和模拟 NVML、交叉编译 ARMv5TE 策略库/模拟器并上传构建产物。推送 v* 标签时创建预发布版。ARM Linux 交叉构建产物并不保证旧版 iMana libc/内核或插件 ABI 兼容。不要上传原厂文件或真实设备标识到公开仓库。

## BMC 集成路线

1. 在 RAM 路径验证 SFTP 心跳传输和覆盖语义。
2. 通过厂商允许的扩展接口验证模块 ABI、加载位置、SDR 注册、失败处理及重启后恢复。
3. 新增独立 GPU Cooling Demand 传感器；不复用/伪造原有传感器。
4. 原厂 Auto 合并其它散热策略；测试掉线、断电、GPU 移除、异常功耗、温度突升及冷却延迟。

未完成上述验证前，不提供自动安装或固件替换脚本。
