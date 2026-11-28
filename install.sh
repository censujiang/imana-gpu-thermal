#!/usr/bin/env bash
set -Eeuo pipefail
umask 077
printf '%s\n' 'Language / 语言: 1) English (default)  2) 简体中文'
read -r -p 'Select / 选择 [1]: ' lang
case "$lang" in ''|1|en) lang=en;; 2|zh) lang=zh;; *) exit 2;; esac
say() { if [[ $lang == zh ]]; then printf '%s\n' "$2"; else printf '%s\n' "$1"; fi; }
die() { say "$1" "$2" >&2; exit 1; }
ask() {
    local name=$1 en=$2 zh=$3 default=$4 value prompt
    if [[ $lang == zh ]]; then prompt=$zh; else prompt=$en; fi
    read -r -p "$prompt [$default]: " value
    printf -v "$name" '%s' "${value:-$default}"
}
yesno() {
    local answer
    ask answer "$1" "$2" "$3"
    case "$answer" in y|Y|yes|YES) return 0;; n|N|no|NO) return 1;; *) die 'Enter y or n.' '请输入 y 或 n。';; esac
}
[[ $EUID == 0 ]] || die 'Review this script, then run sudo bash install.sh.' '审阅脚本后执行 sudo bash install.sh。'
[[ -d /run/systemd/system ]] && command -v apt-get >/dev/null || die 'Requires Debian/Ubuntu with running systemd.' '需要运行 systemd 的 Debian/Ubuntu。'
base=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)
conf=/etc/imana-gpu-thermal
unit=gpu-telemetry.service
unitdir=/etc/systemd/system
drop="$unitdir/$unit.d/10-credentials.conf"
account=gpu-telemetry
target=/usr/local/bin/gpu-telemetry
stage=$(mktemp -d)
checkdir=
trap 'rm -rf -- "$stage"; if [[ -n $checkdir ]]; then rm -rf -- "$checkdir"; fi' EXIT
trap 'exit 130' INT
trap 'exit 143' TERM
say 'Experimental telemetry client only; no BMC plugin or fan control.' '仅安装实验性遥测客户端，不安装 BMC 插件或控制风扇。'
if [[ -e $target || -e $unitdir/$unit || -e $conf/telemetry.env ]]; then
    yesno 'Existing installation found. Upgrade/reconfigure?' '检测到已有安装，是否升级或重新配置？' n || exit 0
fi
ask gpu 'GPU index' 'GPU 序号' 0
ask interval 'Sampling interval (seconds)' '采样间隔（秒）' 2
[[ $gpu =~ ^[0-9]{1,4}$ ]] && (( 10#$gpu <= 1024 )) || die 'Invalid GPU index.' 'GPU 序号无效。'
[[ $interval =~ ^[0-9]{1,4}$ ]] && (( 10#$interval >= 1 && 10#$interval <= 3600 )) || die 'Invalid interval (1-3600).' '采样间隔无效（1–3600）。'
gpu=$((10#$gpu))
interval=$((10#$interval))
args=(--gpu "$gpu" --interval "$interval")
remote=0
if yesno 'Enable experimental SFTP upload?' '是否启用实验性 SFTP 上报？' n; then
    yesno 'Confirmed BMC /tmp is RAM-backed, has space and supports atomic overwrite rename?' '已确认 BMC /tmp 位于 RAM、空间充足且支持原子覆盖重命名？' n || die 'Verify these conditions first.' '请先验证上述条件。'
    if systemctl is-active --quiet "$unit"; then
        die "Stop existing uploader first: systemctl stop $unit" "请先停止旧服务：systemctl stop $unit"
    fi
    ask host 'BMC IP or DNS name' 'BMC IP 或域名' ''
    ask user 'BMC SSH username' 'BMC SSH 用户名' root
    ask pin 'Independently verified host key SHA256 (64 hex digits)' '独立核验的主机密钥 SHA256（64 位十六进制）' ''
    [[ $host =~ ^[a-zA-Z0-9][a-zA-Z0-9.:-]{0,252}$ ]] || die 'Invalid host.' '地址无效。'
    [[ $user =~ ^[a-zA-Z0-9_][a-zA-Z0-9_.-]{0,63}$ ]] || die 'Invalid username.' '用户名无效。'
    [[ $pin =~ ^[a-fA-F0-9]{64}$ ]] || die 'Invalid fingerprint.' '指纹无效。'
    if [[ $lang == zh ]]; then read -r -s -p 'BMC 密码（不回显）：' password
    else read -r -s -p 'BMC password (hidden): ' password; fi
    printf '\n'
    [[ -n $password ]] || die 'Empty password.' '密码不能为空。'
    printf '%s' "$password" > "$stage/bmc-password"
    unset password
    (( $(wc -c < "$stage/bmc-password") <= 512 )) || die 'Password too long.' '密码过长。'
    args+=(--host "$host" --user "$user" --hostkey-sha256 "$pin" --ram-confirmed)
    remote=1
fi
autostart=0
if yesno 'Enable boot autostart and start now? (No stops/disables service)' '启用开机自启并立即启动？（否将停止并禁用服务）' y; then autostart=1; fi
say 'Installing dependencies...' '正在安装依赖……'
apt-get update
if [[ -f $base/Makefile && -f $base/src/gpu_telemetry.c ]]; then
    apt-get install -y build-essential pkg-config libssh2-1-dev
    make -C "$base" BUILD="$stage/build" -j2 all
    binary="$stage/build/gpu-telemetry"
elif [[ -f $base/gpu-telemetry ]]; then
    if apt-cache show libssh2-1t64 >/dev/null 2>&1; then apt-get install -y libssh2-1t64
    else apt-get install -y libssh2-1; fi
    binary="$base/gpu-telemetry"
else
    die 'Run from source checkout or extracted Linux release archive.' '请在源码目录或解压后的 Linux 构建包执行。'
fi
[[ -f $base/packaging/$unit ]] || die 'Missing unit file.' '缺少服务文件。'
if ! getent passwd "$account" >/dev/null; then
    useradd --system --user-group --no-create-home --shell /usr/sbin/nologin "$account"
fi
shell=$(getent passwd "$account" | cut -d: -f7)
[[ $(id -u "$account") != 0 && ( $shell == */nologin || $shell == */false ) ]] || die 'Service user must be a dedicated non-login account.' '服务账户必须是专用非登录账户。'
getent group "$account" >/dev/null || die 'Missing service group.' '缺少服务账户组。'
for group in video render; do
    if getent group "$group" >/dev/null; then usermod -aG "$group" "$account"; fi
done
checkdir=$(mktemp -d /run/imana-gpu-check.XXXXXXXX)
chmod 0755 "$checkdir"
install -m 0755 "$binary" "$checkdir/gpu-telemetry"
say 'Testing NVML as service user...' '正在以服务账户测试 NVML……'
runuser -u "$account" -- "$checkdir/gpu-telemetry" --gpu "$gpu" --count 1 || die 'NVML test failed; check driver and device permissions.' 'NVML 测试失败，请检查驱动和设备权限。'
if (( remote )); then
    say 'Testing five SFTP heartbeats...' '正在测试五次 SFTP 心跳……'
    checkunit="imana-gpu-check-$$.service"
    systemd-run --quiet --wait --pipe --collect --unit="$checkunit" \
        --property="User=$account" --property="Group=$account" \
        --property="LoadCredential=bmc-password:$stage/bmc-password" \
        --property=RuntimeMaxSec=90 \
        "$checkdir/gpu-telemetry" "${args[@]}" --interval 2 --count 5 \
        --password-file "/run/credentials/$checkunit/bmc-password" \
        || die 'SFTP preflight failed; existing configuration not replaced.' 'SFTP 预检失败，未替换已有配置。'
fi
systemctl stop "$unit" 2>/dev/null || true
install -d -m 0755 /usr/local/bin "$unitdir/$unit.d"
install -d -m 0700 "$conf"
install -m 0755 "$binary" "$target"
install -m 0644 "$base/packaging/$unit" "$unitdir/$unit"
if (( remote )); then
    install -m 0600 "$stage/bmc-password" "$conf/bmc-password"
    printf '[Service]\nLoadCredential=bmc-password:%s/bmc-password\n' "$conf" > "$stage/drop-in"
    install -m 0644 "$stage/drop-in" "$drop"
    args+=(--password-file "/run/credentials/$unit/bmc-password")
else
    rm -f -- "$drop" "$conf/bmc-password"
fi
printf 'TELEMETRY_ARGS="%s"\n' "${args[*]}" > "$stage/telemetry.env"
install -m 0600 "$stage/telemetry.env" "$conf/telemetry.env"
systemctl daemon-reload
systemctl reset-failed "$unit" 2>/dev/null || true
if (( autostart )); then
    systemctl enable --now "$unit"
    sleep 2
    systemctl is-active --quiet "$unit" || die "Startup failed; journalctl -u $unit" "启动失败，请检查 journalctl -u $unit"
    say 'Installed; boot autostart enabled.' '安装完成，已启用开机自启。'
else
    systemctl disable --now "$unit"
    say 'Installed; autostart disabled.' '安装完成，未启用开机自启。'
fi
printf '%s\n' "systemctl status $unit" "journalctl -u $unit -f"
