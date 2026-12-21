#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$(realpath "$0")")"
go=deploy/robots/go2
cfg=$go/config/config.yaml
sdk=${SDK_ROOT:-/usr/local}
arch=$(uname -m)
case "$arch" in
  aarch64) ort=onnxruntime-linux-aarch64-gpu-1.16.0 ;;
  x86_64) ort=onnxruntime-linux-x64-1.23.2 ;;
  *) exit 2 ;;
esac
check(){
  sha256sum -c SHA256SUMS
  python3 - "$cfg" <<'PY'
import sys, yaml
from pathlib import Path
cfg=yaml.safe_load(Path(sys.argv[1]).read_text())['FSM']['Velocity']
for key, model in [('up', '31K'), ('down', '75K')]:
    if cfg['policy_dir_'+key] != '../../../models/'+model:
        sys.exit(f'Expected {key} + Start to select {model}')
    print(f'{key} + Start -> {model}')
if any(cfg['policy_dir_'+key] is not None for key in ('left','right')) or cfg['fixed_command']['enabled'] is not False:
    sys.exit('Disable fixed commands and left/right policy slots first')
PY
}
network(){
  iface=${2:?Specify the wired interface}
  [[ "$iface" != lo && "$iface" =~ ^[a-zA-Z0-9_.-]+$ && -d "/sys/class/net/$iface" && ! -d "/sys/class/net/$iface/wireless" ]]
  ip -4 -o addr show dev "$iface" scope global | grep 'inet '
  unset CYCLONEDDS_URI
}
case "${1:-help}" in
  check) check ;;
  build-readonly)
    mkdir -p build
    inc="$sdk/include"
    lib="$sdk/lib"
    if [[ -d "$sdk/thirdparty" ]]; then
      inc="$sdk/thirdparty/include"
      lib="$sdk/thirdparty/lib/$arch"
    fi
    for tool in observe check_mode; do
      g++ -std=c++17 -pthread -I"$sdk/include" -I"$inc" -I"$inc/ddscxx" "tools/$tool.cpp" \
        -L"$sdk/lib/$arch" -L"$sdk/lib" -L"$lib" -lunitree_sdk2 -lddscxx -lddsc \
        "-Wl,--disable-new-dtags,-rpath,$lib:$sdk/lib" -o "build/$tool"
    done ;;
  observe) network "$@"; exec build/observe "$iface" ;;
  check-mode) network "$@"; exec build/check_mode "$iface" ;;
  release-mode) network "$@"; exec build/check_mode "$iface" --release ;;
  build)
    check
    ort_dir=${ORT_ROOT:-"$PWD/deploy/thirdparty/$ort"}
    cmake -S "$go" -B "$go/build" -DCMAKE_BUILD_TYPE=Release -DORT_ROOT="$ort_dir"
    cmake --build "$go/build" -j2 ;;
  start)
    check
    network "$@"
    [[ -t 0 && -x "$go/build/go2_ctrl" ]] || exit 2
    echo 'Motor control, NOT a diagnostic. Read README and complete bench tests first.'
    read -r -p "Confirm exclusive robot control: type REAL-$iface: " ok
    [[ "$ok" == "REAL-$iface" ]] || exit 2
    export GO2_CONFIRMED_IFACE="$iface"
    exec "$go/build/go2_ctrl" --network "$iface" ;;
  *) echo 'bash real.sh check | build-readonly | observe IFACE | check-mode IFACE | release-mode IFACE | build | start IFACE' ;;
esac
