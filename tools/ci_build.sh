#!/usr/bin/env bash
# Run only in the pinned ESP-IDF container; all gates are shared by every CI mode.
set -euo pipefail
if [[ -n "${FIXTURE:-}" ]]; then
  mkdir -p boards/ci-build-fixture
  cp "$FIXTURE" boards/ci-build-fixture/board.json
fi
if [[ "${CI_USE_CCACHE:-false}" == "true" ]] && command -v ccache >/dev/null; then
  export IDF_CCACHE_ENABLE=1
  export CCACHE_DIR=/ccache CCACHE_MAXSIZE=96M
  ccache --zero-stats || true
else
  export IDF_CCACHE_ENABLE=0
fi
args=(--board "${BOARD:-generic-$TARGET}" --memory "$VARIANT" --mode "$MODE" --preset "$PRESET")
if [[ -n "$DRIVERS" ]]; then args+=(--driver "$DRIVERS"); fi
if [[ -n "$FEATURES" ]]; then args+=(--feature "$FEATURES"); fi
python tools/build.py "${args[@]}" --validate --save-profile build/ci-profile.json
profile=build/ci-profile.json
if [[ "$CASE" == "minimal" ]]; then
  # Exercise the named catalog on both native targets without changing the
  # independent CI case identity or relaxing any existing size/link gate.
  configuration="${TARGET#esp32}-minimal"
  profile=build/ci-configuration.json
  python tools/build.py --configuration "$configuration" --validate --save-profile "$profile"
  python -c 'import json,sys; a,b=(json.load(open(p)) for p in sys.argv[1:]); b.pop("id"); assert a == b, "catalog differs from independent CI case"' build/ci-profile.json "$profile"
fi
out=$(python tools/build.py --profile "$profile" --print-build-dir)
if [[ "$CASE" == "minimal" ]]; then
  python tools/build.py --profile "$profile" --configure
fi
python tools/build.py --profile "$profile"
python -c 'import json,sys; assert json.load(open(sys.argv[1])) == json.load(open(sys.argv[2])), "generated build profile changed"' "$profile" "$out/build-profile.json"
grep -Fx "CONFIG_IDF_TARGET=\"$TARGET\"" "$out/sdkconfig"
if [[ "$CASE" == guition-* ]]; then
  python -m tools.verify_guition --case "$CASE"
fi
if [[ "$CASE" == "reference-psram" ]]; then
  grep -Fx "CONFIG_SPIRAM=y" "$out/sdkconfig"
  grep -Fx "CONFIG_SPIRAM_MODE_OCT=y" "$out/sdkconfig"
fi
if [[ "$CASE" == "power-psram" ]]; then
  grep -Fx "CONFIG_SPIRAM=y" "$out/sdkconfig"
  if [[ "$TARGET" == "esp32s3" ]]; then
    grep -Fx "CONFIG_SPIRAM_MODE_OCT=y" "$out/sdkconfig"
  else
    grep -Fx "CONFIG_SPIRAM_MODE_HEX=y" "$out/sdkconfig"
  fi
fi
if [[ "$CASE" == "spi" || "$CASE" == "reference-integrated" || "$CASE" == "storage-sdspi" || "$CASE" == "storage-combined" || "$CASE" == "storage-dual-sd" ]]; then
  grep -Fx "# CONFIG_SPI_MASTER_ISR_IN_IRAM is not set" "$out/sdkconfig"
fi
if [[ "$CASE" == "uart" || "$CASE" == "reference-integrated" ]]; then
  grep -Fx "CONFIG_RINGBUF_PLACE_FUNCTIONS_INTO_FLASH=y" "$out/sdkconfig"
  grep -Fx "CONFIG_RINGBUF_PLACE_ISR_FUNCTIONS_INTO_FLASH=y" "$out/sdkconfig"
fi
if [[ "$CASE" == "paired-sd-c6" || "$CASE" == "power-storage" || "$CASE" == storage-flash* || "$CASE" == storage-sd* || "$CASE" == "storage-combined" || "$CASE" == "storage-dual-sd" ]]; then
  grep -Fx "CONFIG_WL_SECTOR_SIZE_512=y" "$out/sdkconfig"
  grep -Fx "CONFIG_WL_SECTOR_MODE_SAFE=y" "$out/sdkconfig"
  grep -Fx "CONFIG_FATFS_LFN_HEAP=y" "$out/sdkconfig"
  grep -Fx "CONFIG_FATFS_VOLUME_COUNT=2" "$out/sdkconfig"
  grep -Fx "CONFIG_FATFS_FS_LOCK=4" "$out/sdkconfig"
  grep -Fx "CONFIG_FATFS_SECTOR_512=y" "$out/sdkconfig"
  grep -Fx "CONFIG_FATFS_API_ENCODING_UTF_8=y" "$out/sdkconfig"
  grep -Fx "# CONFIG_FATFS_PER_FILE_CACHE is not set" "$out/sdkconfig"
fi
if [[ "$CASE" == "network" || "$CASE" == "wifi-native" || "$CASE" == "wifi-hotspot" || "$CASE" == "connectivity-full" ]]; then
  grep -Fx "CONFIG_ESP_NETIF_SET_DNS_PER_DEFAULT_NETIF=y" "$out/sdkconfig"
  grep -Fx "# CONFIG_ESP_NETIF_REPORT_DATA_TRAFFIC is not set" "$out/sdkconfig"
fi
if [[ "$CASE" == "power-wifi" || "$CASE" == "wifi-native" || "$CASE" == "wifi-hotspot" || "$CASE" == "wifi-ble" || "$CASE" == "wifi-ethernet" || "$CASE" == "connectivity-full" || ( "$CASE" == "stage8-network-panel" && "$TARGET" == "esp32s3" ) ]]; then
  grep -Fx "# CONFIG_ESP_WIFI_NVS_ENABLED is not set" "$out/sdkconfig"
  if [[ "$CASE" == "wifi-hotspot" || "$CASE" == "wifi-ethernet" || "$CASE" == "connectivity-full" ]]; then
    grep -Fx "CONFIG_ESP_WIFI_SOFTAP_SUPPORT=y" "$out/sdkconfig"
  else
    grep -Fx "# CONFIG_ESP_WIFI_SOFTAP_SUPPORT is not set" "$out/sdkconfig"
  fi
  grep -Fx "CONFIG_ESP_WIFI_STATIC_RX_BUFFER_NUM=4" "$out/sdkconfig"
  grep -Fx "CONFIG_ESP_WIFI_DYNAMIC_RX_BUFFER_NUM=12" "$out/sdkconfig"
  grep -Fx "CONFIG_ESP_WIFI_DYNAMIC_TX_BUFFER_NUM=12" "$out/sdkconfig"
fi
if [[ "$CASE" == "ethernet-native" || "$CASE" == "power-ethernet" || ( "$CASE" == "stage8-network-panel" && "$TARGET" == "esp32p4" ) ]]; then
  grep -Fx "CONFIG_ETH_USE_ESP32_EMAC=y" "$out/sdkconfig"
  grep -Fx "# CONFIG_ETH_USE_SPI_ETHERNET is not set" "$out/sdkconfig"
fi
if [[ "$CASE" == "ethernet-spi" || "$CASE" == "wifi-ethernet" || "$CASE" == "connectivity-full" ]]; then
  grep -Fx "CONFIG_ETH_SPI_ETHERNET_W5500=y" "$out/sdkconfig"
fi
if [[ "$CASE" == "ble-native" || "$CASE" == "wifi-ble" || "$CASE" == "connectivity-full" ]]; then
  grep -Fx "CONFIG_BT_NIMBLE_ENABLED=y" "$out/sdkconfig"
  grep -Fx "CONFIG_BT_NIMBLE_ROLE_OBSERVER=y" "$out/sdkconfig"
  grep -Fx "CONFIG_BT_NIMBLE_ROLE_BROADCASTER=y" "$out/sdkconfig"
  grep -Fx "# CONFIG_BT_NIMBLE_ROLE_CENTRAL is not set" "$out/sdkconfig"
  grep -Fx "# CONFIG_BT_NIMBLE_ROLE_PERIPHERAL is not set" "$out/sdkconfig"
  if [[ "$CASE" == "wifi-ble" || "$CASE" == "connectivity-full" ]]; then
    grep -Fx "CONFIG_ESP_COEX_SW_COEXIST_ENABLE=y" "$out/sdkconfig"
  fi
fi
if [[ ",$EXPECT," == *,wifi-hosted,* ]]; then
  grep -Fx "CONFIG_ESP_HOSTED=y" "$out/sdkconfig"
  grep -Fx "CONFIG_ESP_HOSTED_HOST_SDIO_SLOT=1" "$out/sdkconfig"
  grep -Fx "CONFIG_ESP_HOSTED_HOST_SDIO_CLK_KHZ=20000" "$out/sdkconfig"
  grep -Fx "# CONFIG_ESP_HOSTED_AUTO_CALL_INIT_BEFORE_APP_MAIN is not set" "$out/sdkconfig"
  grep -Fx "# CONFIG_ESP_HOSTED_HOST_TRANSPORT_RESTART_ON_FAILURE is not set" "$out/sdkconfig"
fi
if [[ ",$EXPECT," == *,power,* ]]; then
  grep -Fx "CONFIG_PM_ENABLE=y" "$out/sdkconfig"
  for flag in PM_DFS_INIT_AUTO PM_PROFILING PM_TRACE PM_POWER_DOWN_CPU_IN_LIGHT_SLEEP PM_POWER_DOWN_PERIPHERAL_IN_LIGHT_SLEEP; do
    if grep -Fxq "CONFIG_${flag}=y" "$out/sdkconfig"; then
      echo "Unexpected startup/instrumentation PM flag: $flag"; exit 1
    fi
  done
elif grep -Fxq "CONFIG_PM_ENABLE=y" "$out/sdkconfig"; then
  echo "Unexpected native PM in build without power"; exit 1
fi
if [[ ",$EXPECT," == *,ota,* ]]; then
  grep -Fx "CONFIG_BOOTLOADER_APP_ROLLBACK_ENABLE=y" "$out/sdkconfig"
  if [[ ",$EXPECT," == *,storage-flash,* ]]; then
    grep -Fx 'CONFIG_PARTITION_TABLE_CUSTOM_FILENAME="partitions.ota-storage-flash.csv"' "$out/sdkconfig"
  else
    grep -Fx 'CONFIG_PARTITION_TABLE_CUSTOM_FILENAME="partitions.ota.csv"' "$out/sdkconfig"
  fi
fi
python -m tools.verify_composition "$out" --expect="$EXPECT" --mode="$MODE"
# Firmware lifecycle facade must not be linked by ordinary or staging-only builds.
python - "$out" "$EXPECT" <<'PY'
import json, pathlib, sys
built=set(json.loads((pathlib.Path(sys.argv[1])/"project_description.json").read_text())["build_components"])
selected=set(sys.argv[2].split(","))
if ("eg_firmware_common" in built) != bool({"ota-activation","ota-single"} & selected):
    raise SystemExit("unexpected firmware lifecycle facade membership")
PY
python tools/build.py --profile "$out/build-profile.json" --size 2>&1 | tee "$out/size.txt"
test -s "$out/artifacts.json"
python -m tools.verify_stage0 "$out" --case="$CASE"
if [[ ",$EXPECT," == *,firmware-update,* ]]; then
  grep -Fx "CONFIG_ESP_MAIN_TASK_STACK_SIZE=8192" "$out/sdkconfig"
fi
if [[ ",$EXPECT," == *,ota-single,* ]]; then
  grep -Fx "CONFIG_BOOTLOADER_APP_ROLLBACK_ENABLE=y" "$out/sdkconfig"
  if [[ ",$EXPECT," == *,firmware-recovery-https,* ]]; then
    grep -Fx 'CONFIG_PARTITION_TABLE_CUSTOM_FILENAME="partitions.ota-single-net.csv"' "$out/sdkconfig"
  else
    grep -Fx 'CONFIG_PARTITION_TABLE_CUSTOM_FILENAME="partitions.ota-single.csv"' "$out/sdkconfig"
  fi
  python -m tools.single_recovery build --app-build "$out" --allow-unprovisioned
  if [[ ",$EXPECT," != *,firmware-sd,* && ",$EXPECT," != *,firmware-recovery-https,* ]]; then
    python -m tools.single_recovery build --app-build "$out" --allow-unprovisioned --ci-sd
  fi
fi
wc -c "$out/espgeneric.bin"
printf "%s\n" "$out" > build/ci-output-dir.txt
if [[ "$IDF_CCACHE_ENABLE" == "1" ]]; then ccache --show-stats || true; fi
