#!/bin/sh
# Samsung NX2000 Leica M11-P Overlay Boot Script (Option B - Clean Unmount Safe)
# Does NOT kill di-camera-app, does NOT write NAND, and keeps ZERO open handles on /mnt/mmc!

PATH=/usr/sbin:/usr/bin:/sbin:/bin
export PATH DISPLAY=:0
cd / || exit 1

# Close all ~50 hardware/DSP/lens/pipe FDs inherited from di-camera-app (fd 3..127)
# while preserving ash's own autoexec.sh script fd so di-camera-app shutdown NEVER hangs!
for _fd in /proc/$$/fd/*; do
    _n="${_fd##*/}"
    case "$_n" in ''|*[!0-9]*) continue ;; esac
    [ "$_n" -le 2 ] && continue
    _t=$(readlink "$_fd" 2>/dev/null)
    case "$_t" in *autoexec*) continue ;; esac
    eval "exec ${_n}>&-" 2>/dev/null || :
done

LOCK="/tmp/m11_boot.lock"
[ -f "$LOCK" ] && exit 0
touch "$LOCK"

LOG="/tmp/M11-BOOT.TXT"
echo "=== NX2000 M11-P Option B Boot ===" > "$LOG"
date >> "$LOG" 2>&1

wifi_log=/tmp/m11-wifi.log
wifi_state=/tmp/m11-wifi.state
card_log=/mnt/mmc/M11-WIFI.TXT
# Stage standalone Leica FOTOS HTTP daemon to /tmp BEFORE backgrounding so /mnt/mmc stays 100% unpinned!
FOTOSD_SD="/mnt/mmc/leica_fotosd"
FOTOSD_TMP="/tmp/leica_fotosd"
if [ -f "$FOTOSD_SD" ]; then
    cp "$FOTOSD_SD" "$FOTOSD_TMP" 2>>"$LOG"
    chmod 755 "$FOTOSD_TMP" 2>>"$LOG"
fi

# Create reusable /tmp/m11_wifi_up.sh used on BOTH cold boot and suspend-resume wake!
cat > /tmp/m11_wifi_up.sh <<'WEOF'
#!/bin/sh
PATH=/usr/sbin:/usr/bin:/sbin:/bin
export PATH
cd / || exit 1
for _fd in /proc/$$/fd/*; do
    _n="${_fd##*/}"
    case "$_n" in ''|*[!0-9]*) continue ;; esac
    [ "$_n" -le 2 ] && continue
    _t=$(readlink "$_fd" 2>/dev/null)
    case "$_t" in *m11_wifi_up*) continue ;; esac
    eval "exec ${_n}>&-" 2>/dev/null || :
done
mode="$1"
wifi_log=/tmp/m11-wifi.log
wifi_state=/tmp/m11-wifi.state
card_log=/mnt/mmc/M11-WIFI.TXT
FOTOSD_TMP="/tmp/leica_fotosd"
printf '%s\n' 'STARTING' > "$wifi_state"
printf '%s\n' '[wifi] starting NX2000-ESP32 hotspot' > "$wifi_log"
[ "$mode" != "resume" ] && cp "$wifi_log" "$card_log" 2>/dev/null || :

(
    set -e
    umask 077
    report_result() {
        result=$?
        trap - EXIT
        if [ "$result" -eq 0 ]; then
            printf '%s\n' 'READY' > "$wifi_state"
            echo '[wifi] MultiNX ready: NX2000-ESP32 at 192.168.0.1 (Telnet 23, HTTP 80)'
        else
            printf '%s\n' 'FAILED' > "$wifi_state"
            echo "[wifi] MultiNX startup failed (exit $result)"
        fi
        if [ "$mode" != "resume" ] || [ "$result" -ne 0 ]; then
            cp "$wifi_log" "$card_log" 2>/dev/null || :
        fi
        exit "$result"
    }
    trap report_result EXIT

    [ "$mode" = "resume" ] && sleep 1
    killall -SIGTERM leica_fotosd inetd udhcpd hostapd 2>/dev/null || :
    rm -f /var/run/hostapd.pid /var/run/udhcpd.pid 2>/dev/null || :

    cat > /tmp/hostapd.conf <<'EOF'
interface=wlan0
driver=nl80211
ctrl_interface=/var/run/hostapd
ssid=NX2000-ESP32
hw_mode=g
channel=6
wpa=2
wpa_passphrase=NxEsp32-783264
wpa_key_mgmt=WPA-PSK
rsn_pairwise=CCMP
EOF

    cat > /tmp/dhcpd.conf <<'EOF'
start 192.168.0.30
end 192.168.0.40
interface wlan0
max_leases 10
lease_file /tmp/nx2000-ap.leases
pidfile /var/run/udhcpd.pid
option subnet 255.255.255.0
option router 192.168.0.1
EOF

    : > /tmp/nx2000-ap.leases
    echo "[wifi] starting access point ($mode)"
    rfkill unblock wlan || :
    if [ "$mode" = "resume" ] && ! ifconfig wlan0 >/dev/null 2>&1; then
        rfkill block wlan || :
        usleep 250000 || :
        rfkill unblock wlan || :
    fi
    timeout -t 25 /usr/bin/wlan.sh start_softap 00 0x406a
    ifconfig wlan0 192.168.0.1 netmask 255.255.255.0 up
    echo "[wifi] starting DHCP"
    /usr/sbin/udhcpd /tmp/dhcpd.conf
    usleep 200000 || :
    pidof hostapd >/dev/null 2>&1
    pidof udhcpd >/dev/null 2>&1 || :

    # MultiNX uses the NX2000 BusyBox inetd Telnet shell and HTTP photo listing.
    mkdir -p /dev/pts
    if ! grep -q ' /dev/pts ' /proc/mounts; then
        mount -t devpts none /dev/pts
    fi
    printf '%s\n' '192.168.0.1:23 stream tcp nowait root telnet telnetd -i -l /bin/bash' \
        > /tmp/nx2000-multinx.inetd
    echo "[wifi] starting MultiNX Telnet (:23) + standalone Leica FOTOS HTTP (:80)"
    inetd /tmp/nx2000-multinx.inetd
    if [ -x "$FOTOSD_TMP" ]; then
        "$FOTOSD_TMP"
    else
        httpd -p 192.168.0.1:80 -h /mnt/mmc
    fi
) </dev/null >> "$wifi_log" 2>&1 &
exit 0
WEOF
chmod 755 /tmp/m11_wifi_up.sh 2>>"$LOG"
/tmp/m11_wifi_up.sh boot </dev/null >/dev/null 2>&1 &

# Mount clean LiveView .edj + clean nx_style.edj (transparent button_circle for invisible [MF+] hitbox)
# + lightweight (~10 KB) transparent [MF+] & Leica EVF PNGs SYNCHRONOUSLY from RAM (/tmp)
# BEFORE di-camera-app loads/caches them!
EDJ_SD="/mnt/mmc/slp_edc_liveview.edj"
EDJ_TMP="/tmp/slp_edc_liveview.edj"
EDJ_DST="/usr/share/edje/di-camera-app-nx2000/slp_edc_liveview.edj"
if [ -f "$EDJ_SD" ] && [ -f "$EDJ_DST" ]; then
    cp "$EDJ_SD" "$EDJ_TMP" 2>>"$LOG"
    if ! grep -q " $EDJ_DST " /proc/mounts 2>/dev/null; then
        if mount --bind "$EDJ_TMP" "$EDJ_DST" 2>>"$LOG"; then
            echo "clean LV edj bind-mounted from /tmp" >> "$LOG"
        else
            echo "clean LV edj bind-mount skipped" >> "$LOG"
        fi
    fi
fi

STYLE_SD="/mnt/mmc/nx_style_clean.edj"
STYLE_TMP="/tmp/nx_style_clean.edj"
STYLE_DST="/usr/share/edje/di-camera-app-nx2000/nx_style.edj"
if [ -f "$STYLE_SD" ] && [ -f "$STYLE_DST" ]; then
    cp "$STYLE_SD" "$STYLE_TMP" 2>>"$LOG"
    if ! grep -q " $STYLE_DST " /proc/mounts 2>/dev/null; then
        if mount --bind "$STYLE_TMP" "$STYLE_DST" 2>>"$LOG"; then
            echo "clean nx_style.edj bind-mounted from /tmp" >> "$LOG"
        else
            echo "clean nx_style.edj bind-mount skipped" >> "$LOG"
        fi
    fi
fi

SRC_CMN="/mnt/mmc/leica_ui/images/03.Common"
TMP_CMN="/tmp/m11_cmn"
DST_CMN="/usr/share/edje/di-camera-app-nx2000/images/03.Common"
if [ -d "$SRC_CMN" ] && [ -d "$DST_CMN" ]; then
    mkdir -p "$TMP_CMN"
    for f in "$SRC_CMN"/03_left_btn_MF_*.png \
             "$SRC_CMN"/03_left_btn_nor.png "$SRC_CMN"/03_left_btn_sel.png \
             "$SRC_CMN"/03_left_btn_tou.png "$SRC_CMN"/03_left_btn_dim.png \
             "$SRC_CMN"/03_left_btn_touch_*.png "$SRC_CMN"/03_left_btn_toushaf_*.png \
             "$SRC_CMN"/03_left_btn_touchoff_*.png "$SRC_CMN"/03_left_btn_touchcancel_*.png \
             "$SRC_CMN"/03_left_btn_touchshot_*.png "$SRC_CMN"/03_left_btn_tracking_*.png \
             "$SRC_CMN"/03_left_btn_caf_*.png \
             "$SRC_CMN"/03_indicator_EVF*.png; do
        [ -f "$f" ] || continue
        bn="${f##*/}"
        if [ -f "$DST_CMN/$bn" ]; then
            cp "$f" "$TMP_CMN/$bn" 2>/dev/null && \
                mount --bind "$TMP_CMN/$bn" "$DST_CMN/$bn" 2>/dev/null
        fi
    done
    echo "lightweight 03.Common PNGs bind-mounted synchronously" >> "$LOG"
fi

BIN_SD="/mnt/mmc/leica_m11"
BIN_TMP="/tmp/leica_m11"
if [ -f "$BIN_SD" ]; then
    cp "$BIN_SD" "$BIN_TMP" 2>>"$LOG"
    chmod 755 "$BIN_TMP" 2>>"$LOG"
    echo "copied to $BIN_TMP" >> "$LOG"
    # Close SD card log BEFORE spawning background runners so /mnt/mmc stays 100% unpinned!
    (
        export DISPLAY=":0"
        export LC_ALL=C
        echo "[boot] waiting for X11 DISPLAY=:0..."
        i=0
        until xset q >/dev/null 2>&1; do
            i=$((i + 1))
            if [ "$i" -ge 100 ]; then
                echo "[boot] ERROR: X11 not ready after 20s"
                break
            fi
            usleep 100000
        done
        j=0
        until xwininfo -root -tree 2>/dev/null | grep -q "di-camera-app"; do
            j=$((j + 1))
            [ "$j" -ge 40 ] && break
            usleep 100000
        done
        usleep 200000
        echo "[boot] exec $BIN_TMP (i=$i j=$j)"
        attempts=0
        while [ "$attempts" -lt 5 ]; do
            attempts=$((attempts + 1))
            echo "[boot] launch attempt=$attempts"
            "$BIN_TMP" &
            app_pid=$!
            (
                sleep 8
                tail -c 8192 /tmp/m11-app.log /tmp/m11-wifi.log > /mnt/mmc/M11-START.TXT
            ) </dev/null >/dev/null 2>&1 &
            wait "$app_pid"
            rc=$?
            echo "[boot] overlay exited rc=$rc"
            [ "$rc" -eq 0 ] && break
            tail -c 8192 /tmp/m11-app.log /tmp/m11-wifi.log > /mnt/mmc/M11-START.TXT
            sleep 3
        done
    ) </dev/null >/tmp/m11-app.log 2>&1 &
    echo "runner spawned pid=$! (runtime log -> /tmp/m11-app.log)" >> "$LOG"
else
    echo "ERROR: $BIN_SD not found" >> "$LOG"
fi

echo "=== Boot script finished cleanly ===" >> "$LOG"
exit 0
