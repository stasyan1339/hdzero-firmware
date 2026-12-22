#!/bin/sh

TMP_DIR=/tmp/goggle_update
LOCK_DIR=/tmp/goggle_update.lock
PROGRESS=/tmp/progress_goggle
MODULE=/mnt/app/ko/w25q128.ko
GPIO=/sys/class/gpio
PACKAGE=$1
STAGE=
RESET_HELD=0
MODULE_LOADED=0
LEGACY_G2=0

fail() {
    printf 'Update failed: %s\n' "$*" >&2
    exit 1
}

cleanup_flash() {
    cleanup_status=0
    if [ "$RESET_HELD" -eq 1 ]; then
        printf '1\n' > "$GPIO/gpio224/value" || cleanup_status=1
        printf '0\n' > "$GPIO/gpio228/value" || cleanup_status=1
        RESET_HELD=0
        sleep 1
    fi
    if [ "$MODULE_LOADED" -eq 1 ]; then
        rmmod "$MODULE" || cleanup_status=1
        MODULE_LOADED=0
    fi
    return "$cleanup_status"
}

cleanup() {
    cleanup_flash || printf 'Update cleanup failed\n' >&2
    [ -z "$STAGE" ] || rm -rf "$STAGE"
    rmdir "$LOCK_DIR"
}

progress() {
    printf '%s\n' "$1" > "$PROGRESS" || return 1
    printf '%s\n' "$1"
}

if [ "$LEGACY_G2" -eq 1 ]; then
    PLATFORM=HDZGOGGLE2
else
    PLATFORM=$(cat /mnt/app/platform) || fail 'cannot read device model'
fi
case "$PLATFORM" in
    HDZGOGGLE) MODEL_PATTERN='HDZERO_GOGGLE-*.bin'; PREFIX=HDZGOGGLE ;;
    HDZGOGGLE2) MODEL_PATTERN='HDZERO_GOGGLE2*.bin'; PREFIX=HDZGOGGLE ;;
    HDZBOXPRO) MODEL_PATTERN='HDZERO_BOXPRO*.bin'; PREFIX=HDZBOXPRO ;;
    *) fail 'unknown device model' ;;
esac

if [ -z "$PACKAGE" ]; then
    set -- /mnt/extsd/$MODEL_PATTERN
    if [ ! -f "$1" ]; then
        echo skip
        exit 0
    fi
    if [ "$#" -ne 1 ]; then
        echo repeat
        exit 0
    fi
    PACKAGE=$1
fi

case "${PACKAGE##*/}" in
    $MODEL_PATTERN) ;;
    *) fail 'package does not match device model' ;;
esac
[ -f "$PACKAGE" ] && [ -r "$PACKAGE" ] || fail 'cannot open package'

for tool in tar md5sum mtd_debug cmp hdz_upgrade_app.sh; do
    command -v "$tool" >/dev/null 2>&1 || fail "missing tool: $tool"
done

mkdir "$LOCK_DIR" || fail 'another firmware update is active'
trap cleanup 0
trap 'exit 1' HUP INT TERM
progress 0 || fail 'cannot initialize progress'
STAGE=$(mktemp -d /tmp/goggle_preflight.XXXXXX) || fail 'cannot create staging area'

# Only the three expected flat members are accepted. Extract each to a known path.
manifest=$(tar -tf "$PACKAGE") || fail 'cannot read outer archive'
rx_member= va_member= app_member=
while IFS= read -r member; do
    case "$member" in
        */*) fail 'unexpected archive path' ;;
        "$PREFIX"_RX*.bin) [ -z "$rx_member" ] || fail 'duplicate RX image'; rx_member=$member ;;
        "$PREFIX"_VA*.bin) [ -z "$va_member" ] || fail 'duplicate FPGA image'; va_member=$member ;;
        hdzgoggle_app_ota*.tar) [ -z "$app_member" ] || fail 'duplicate application archive'; app_member=$member ;;
        *) fail 'unexpected archive member' ;;
    esac
done <<EOF
$manifest
EOF
[ -n "$rx_member" ] && [ -n "$va_member" ] && [ -n "$app_member" ] || fail 'missing firmware component'

RX="$STAGE/${PREFIX}_RX.bin"
VA="$STAGE/${PREFIX}_VA.bin"
APP="$STAGE/hdzgoggle_app_ota.tar"
tar -xOf "$PACKAGE" "$rx_member" > "$RX" || fail 'cannot extract RX image'
tar -xOf "$PACKAGE" "$va_member" > "$VA" || fail 'cannot extract FPGA image'
tar -xOf "$PACKAGE" "$app_member" > "$APP" || fail 'cannot extract application archive'

app_manifest=$(tar -tf "$APP") || fail 'cannot read application archive'
case "$app_manifest" in
    'app.fex
app.fex.md5'|'app.fex.md5
app.fex') ;;
    *) fail 'unexpected application archive members' ;;
esac
tar -xOf "$APP" app.fex > "$STAGE/app.fex" || fail 'cannot extract application image'
expected=$(tar -xOf "$APP" app.fex.md5) || fail 'cannot read application checksum'
actual=$(md5sum "$STAGE/app.fex") || fail 'cannot calculate application checksum'
[ "${actual%% *}" = "$expected" ] || fail 'application checksum mismatch'

size_limit() {
    image_size=$(wc -c < "$1") || return 1
    [ "$image_size" -gt 0 ] && [ "$image_size" -le "$2" ]
}
RX_LIMIT=1048576
[ "$LEGACY_G2" -ne 1 ] || RX_LIMIT=65536
VA_LIMIT=16777216
[ "$PLATFORM" != HDZGOGGLE2 ] || VA_LIMIT=8388608
size_limit "$RX" "$RX_LIMIT" || fail 'invalid RX image size'
RX_SIZE=$image_size
size_limit "$VA" "$VA_LIMIT" || fail 'invalid FPGA image size'
VA_SIZE=$image_size
size_limit "$STAGE/app.fex" 8388608 || fail 'invalid application image size'
rm "$STAGE/app.fex" || fail 'cannot remove validation copy'

# The system application installer reads this fixed directory.
rm -rf "$TMP_DIR" && mv "$STAGE" "$TMP_DIR" || fail 'cannot prepare application installer directory'
STAGE=
RX="$TMP_DIR/${PREFIX}_RX.bin"
VA="$TMP_DIR/${PREFIX}_VA.bin"

set_gpio() {
    printf '%s\n' "$2" > "$GPIO/gpio$1/$3"
}

prepare_flash() {
    for pin in 224 228 258; do
        if [ ! -f "$GPIO/gpio$pin/direction" ]; then
            printf '%s\n' "$pin" > "$GPIO/export" || return 1
        fi
        set_gpio "$pin" out direction || return 1
    done
    RESET_HELD=1
    set_gpio 224 0 value && set_gpio 228 1 value || return 1
    if [ "$1" = fpga ]; then
        set_gpio 258 1 value || return 1
    fi
    insmod "$MODULE" || return 1
    MODULE_LOADED=1
}

verify_partition() {
    partition_info=$(mtd_debug info "$1") || return 1
    partition_size=$(printf '%s\n' "$partition_info" | awk '$1 == "mtd.size" && $2 == "=" {print $3; exit}')
    case "$partition_size" in ''|*[!0-9]*) return 1 ;; esac
    if [ "$LEGACY_G2" -eq 1 ] && [ "$2" -eq 65536 ]; then
        [ "$partition_size" -ge "$2" ]
    else
        [ "$partition_size" -eq "$2" ]
    fi
}

write_verify() {
    mtd_debug write "$1" "$2" "$3" "$4" || return 1
    mtd_debug read "$1" "$2" "$3" "$TMP_DIR/readback.bin" || return 1
    cmp -s "$4" "$TMP_DIR/readback.bin" || return 1
    rm "$TMP_DIR/readback.bin"
}

cp -f /mnt/app/setting.ini /mnt/UDISK/ || echo 'Warning: settings backup failed' >&2
i2cset -y 3 0x49 0x10 0xff || echo 'Warning: HDMI disable failed' >&2
progress 1 || fail 'cannot report RX progress'
prepare_flash rx || fail 'cannot initialize RX flash'
verify_partition /dev/mtd8 "$RX_LIMIT" && verify_partition /dev/mtd9 "$RX_LIMIT" ||
    fail 'unexpected RX partition layout'
for device in /dev/mtd8 /dev/mtd9; do
    mtd_debug erase "$device" 0 "$RX_LIMIT" || fail "cannot erase RX $device"
    write_verify "$device" 0 "$RX_SIZE" "$RX" || fail "RX write or readback failed on $device"
    [ "$device" != /dev/mtd8 ] || sleep 1
done
cleanup_flash || fail 'cannot release RX flash'

progress 6 || fail 'cannot report FPGA progress'
prepare_flash fpga || fail 'cannot initialize FPGA flash'
verify_partition /dev/mtd10 16777216 || fail 'unexpected FPGA partition layout'
mtd_debug erase /dev/mtd10 0 16777216 || fail 'cannot erase FPGA'
write_verify /dev/mtd10 0 "$VA_SIZE" "$VA" || fail 'FPGA write or readback failed'
if [ "$PLATFORM" = HDZGOGGLE2 ]; then
    write_verify /dev/mtd10 8388608 "$VA_SIZE" "$VA" ||
        fail 'secondary FPGA write or readback failed'
fi
cleanup_flash || fail 'cannot release FPGA flash'

progress 45 || fail 'cannot report application progress'
hdz_upgrade_app.sh || fail 'application installer failed'
progress 100 || fail 'cannot report update completion'
echo 'all done'
