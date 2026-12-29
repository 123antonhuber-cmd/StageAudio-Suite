#!/usr/bin/env bash
set -euo pipefail

SKIP_BUILD=0
SKIP_TESTS=0
CLEAN_BUILD=0

for arg in "$@"; do
  case "$arg" in
    --skip-build) SKIP_BUILD=1 ;;
    --skip-tests) SKIP_TESTS=1 ;;
    --clean)      CLEAN_BUILD=1 ;;
    *)
      echo "Unbekannte Option: $arg" >&2
      echo "Verwendung: $0 [--skip-build] [--skip-tests] [--clean]" >&2
      exit 1
      ;;
  esac
done

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
RELEASE_DIR="$ROOT_DIR/StageAudio_Releases_Linux"
STAGING_DIR="$RELEASE_DIR/_staging"
SUITE_DIR="$STAGING_DIR/StageAudio-Suite"
ARCH="$(uname -m)"
NPROC="$(nproc 2>/dev/null || echo 4)"

echo "=== StageAudio Suite Linux Build & Release ($ARCH, $NPROC Kerne) ==="
echo "Repository: $ROOT_DIR"

find_built_binary() {
  for candidate in "$@"; do
    if [[ -x "$candidate" ]]; then
      echo "$candidate"
      return 0
    fi
  done
  return 1
}

run_headless_test() {
  if [[ -z "${DISPLAY:-}" ]] && command -v xvfb-run >/dev/null 2>&1; then
    xvfb-run -a "$@"
  else
    "$@"
  fi
}

if [[ "$CLEAN_BUILD" -eq 1 ]]; then
  echo "Bereinige bestehende build-Ordner..."
  rm -rf "$ROOT_DIR/StagePlayerPro/build" \
         "$ROOT_DIR/StageLight/build" \
         "$ROOT_DIR/StageSync/build" \
         "$ROOT_DIR/StageRec/build" \
         "$ROOT_DIR/WaveDeck/linux/build"
fi

if [[ "$SKIP_BUILD" -eq 0 ]]; then
  echo ""
  echo "=== [1/5] Konfiguriere & Baue StagePlayerPro ==="
  cmake -S "$ROOT_DIR/StagePlayerPro" -B "$ROOT_DIR/StagePlayerPro/build" -DCMAKE_BUILD_TYPE=Release
  cmake --build "$ROOT_DIR/StagePlayerPro/build" --target StagePlayerPro StagePlayerProTests --parallel "$NPROC"

  echo ""
  echo "=== [2/5] Konfiguriere & Baue StageLight ==="
  cmake -S "$ROOT_DIR/StageLight" -B "$ROOT_DIR/StageLight/build" -DCMAKE_BUILD_TYPE=Release
  cmake --build "$ROOT_DIR/StageLight/build" --parallel "$NPROC"

  JUCE_CACHE="$ROOT_DIR/StagePlayerPro/build/_deps/juce-src/CMakeLists.txt"
  DISCONNECTED_FLAG=""
  if [[ -f "$JUCE_CACHE" ]]; then
    DISCONNECTED_FLAG="-DFETCHCONTENT_FULLY_DISCONNECTED=ON"
  fi

  echo ""
  echo "=== [3/5] Konfiguriere & Baue StageSync ==="
  cmake -S "$ROOT_DIR/StageSync" -B "$ROOT_DIR/StageSync/build" -DCMAKE_BUILD_TYPE=Release $DISCONNECTED_FLAG
  cmake --build "$ROOT_DIR/StageSync/build" --target StageSync StageSyncTests --parallel "$NPROC"

  echo ""
  echo "=== [4/5] Konfiguriere & Baue StageRec ==="
  cmake -S "$ROOT_DIR/StageRec" -B "$ROOT_DIR/StageRec/build" -DCMAKE_BUILD_TYPE=Release $DISCONNECTED_FLAG
  cmake --build "$ROOT_DIR/StageRec/build" --target StageRec StageRecTests --parallel "$NPROC"

  echo ""
  echo "=== [5/5] Konfiguriere & Baue WaveDeck (Linux) ==="
  cmake -S "$ROOT_DIR/WaveDeck/linux" -B "$ROOT_DIR/WaveDeck/linux/build" -DCMAKE_BUILD_TYPE=Release $DISCONNECTED_FLAG
  cmake --build "$ROOT_DIR/WaveDeck/linux/build" --target WaveDeck WaveDeckLinuxTests --parallel "$NPROC"
fi

PLAYER_BIN="$(find_built_binary \
  "$ROOT_DIR/StagePlayerPro/build/StagePlayerPro_artefacts/Release/StagePlayerPro" \
  "$ROOT_DIR/StagePlayerPro/build/StagePlayerPro_artefacts/StagePlayerPro")"
PLAYER_TEST_BIN="$(find_built_binary \
  "$ROOT_DIR/StagePlayerPro/build/StagePlayerProTests_artefacts/Release/StagePlayerProTests" \
  "$ROOT_DIR/StagePlayerPro/build/StagePlayerProTests_artefacts/StagePlayerProTests")"

LIGHT_BIN="$(find_built_binary \
  "$ROOT_DIR/StageLight/build/StageLight" \
  "$ROOT_DIR/StageLight/build/Release/StageLight")"
LIGHT_TEST_BIN="$(find_built_binary \
  "$ROOT_DIR/StageLight/build/StageLightTests" \
  "$ROOT_DIR/StageLight/build/Release/StageLightTests")"

SYNC_BIN="$(find_built_binary \
  "$ROOT_DIR/StageSync/build/StageSync_artefacts/Release/StageSync" \
  "$ROOT_DIR/StageSync/build/StageSync_artefacts/StageSync")"
SYNC_TEST_BIN="$(find_built_binary \
  "$ROOT_DIR/StageSync/build/StageSyncTests_artefacts/Release/StageSyncTests" \
  "$ROOT_DIR/StageSync/build/StageSyncTests_artefacts/StageSyncTests")"

REC_BIN="$(find_built_binary \
  "$ROOT_DIR/StageRec/build/StageRec_artefacts/Release/StageRec" \
  "$ROOT_DIR/StageRec/build/StageRec_artefacts/StageRec")"
REC_TEST_BIN="$(find_built_binary \
  "$ROOT_DIR/StageRec/build/StageRecTests_artefacts/Release/StageRecTests" \
  "$ROOT_DIR/StageRec/build/StageRecTests_artefacts/StageRecTests")"

WAVEDECK_BIN="$(find_built_binary \
  "$ROOT_DIR/WaveDeck/linux/build/WaveDeck_artefacts/Release/WaveDeck" \
  "$ROOT_DIR/WaveDeck/linux/build/WaveDeck_artefacts/WaveDeck")"
WAVEDECK_TEST_BIN="$(find_built_binary \
  "$ROOT_DIR/WaveDeck/linux/build/WaveDeckLinuxTests_artefacts/Release/WaveDeckLinuxTests" \
  "$ROOT_DIR/WaveDeck/linux/build/WaveDeckLinuxTests_artefacts/WaveDeckLinuxTests")"

if [[ "$SKIP_TESTS" -eq 0 ]]; then
  echo ""
  echo "=== Fuehre Unit-Tests aus ==="

  echo "--- StagePlayerProTests ---"
  rc=1
  for attempt in 1 2 3; do
    if [[ "$attempt" -gt 1 ]]; then
      echo "Wiederhole StagePlayerProTests (Versuch $attempt/3, RedundancySyncManager Timing-Flake-Schutz)..."
      sleep 1
    fi
    if run_headless_test "$PLAYER_TEST_BIN"; then
      rc=0
      break
    else
      rc=$?
    fi
  done
  if [[ "$rc" -ne 0 ]]; then
    echo "StagePlayerProTests fehlgeschlagen (Exit-Code $rc)" >&2
    exit "$rc"
  fi

  echo "--- StageLightTests & --check ---"
  (
    cd "$ROOT_DIR/StageLight"
    "$LIGHT_TEST_BIN"
    "$LIGHT_BIN" --check
  )

  echo "--- StageSyncTests ---"
  run_headless_test "$SYNC_TEST_BIN"

  echo "--- StageRecTests ---"
  run_headless_test "$REC_TEST_BIN"

  echo "--- WaveDeckLinuxTests ---"
  run_headless_test "$WAVEDECK_TEST_BIN"
fi

echo ""
echo "=== Paketiere Linux Portable-Archive (.tar.gz) ==="
rm -rf "$RELEASE_DIR"
mkdir -p "$SUITE_DIR/StagePlayerPro" \
         "$SUITE_DIR/StageRec" \
         "$SUITE_DIR/StageLight" \
         "$SUITE_DIR/StageSync" \
         "$SUITE_DIR/WaveDeck"

# StagePlayerPro
cp "$PLAYER_BIN" "$SUITE_DIR/StagePlayerPro/StagePlayerPro"
chmod +x "$SUITE_DIR/StagePlayerPro/StagePlayerPro"
cp "$ROOT_DIR/StagePlayerPro/resources/icon.png" "$SUITE_DIR/StagePlayerPro/icon.png"
cp "$ROOT_DIR/StagePlayerPro/docs/StagePlayerPro_Handbuch.html" "$SUITE_DIR/StagePlayerPro/"
cp "$ROOT_DIR/StagePlayerPro/docs/SCHNELLSTART.md" "$SUITE_DIR/StagePlayerPro/"

# StageRec
cp "$REC_BIN" "$SUITE_DIR/StageRec/StageRec"
chmod +x "$SUITE_DIR/StageRec/StageRec"
cp "$ROOT_DIR/StageRec/resources/icon.png" "$SUITE_DIR/StageRec/icon.png"
cp "$ROOT_DIR/StageRec/docs/StageRec_Handbuch.html" "$SUITE_DIR/StageRec/"
cp "$ROOT_DIR/StageRec/docs/SCHNELLSTART.md" "$SUITE_DIR/StageRec/"

# StageLight
cp "$LIGHT_BIN" "$SUITE_DIR/StageLight/StageLight"
chmod +x "$SUITE_DIR/StageLight/StageLight"
cp "$ROOT_DIR/StageLight/resources/icon.png" "$SUITE_DIR/StageLight/icon.png"
cp -r "$ROOT_DIR/StageLight/config" "$SUITE_DIR/StageLight/"
cp -r "$ROOT_DIR/StageLight/web" "$SUITE_DIR/StageLight/"
cp "$ROOT_DIR/StageLight/docs/StageLight_Handbuch.html" "$SUITE_DIR/StageLight/"
cp "$ROOT_DIR/StageLight/docs/SCHNELLSTART.md" "$SUITE_DIR/StageLight/"

# StageSync
cp "$SYNC_BIN" "$SUITE_DIR/StageSync/StageSync"
chmod +x "$SUITE_DIR/StageSync/StageSync"
cp "$ROOT_DIR/StageSync/resources/icon.png" "$SUITE_DIR/StageSync/icon.png"
cp "$ROOT_DIR/StageSync/docs/StageSync_Handbuch.html" "$SUITE_DIR/StageSync/"
cp "$ROOT_DIR/StageSync/docs/SCHNELLSTART.md" "$SUITE_DIR/StageSync/"

# WaveDeck (Linux JUCE Port)
cp "$WAVEDECK_BIN" "$SUITE_DIR/WaveDeck/WaveDeck"
chmod +x "$SUITE_DIR/WaveDeck/WaveDeck"
cp "$ROOT_DIR/WaveDeck/TouchPortalPlugin/Icons/16_wavedeck_logo.png" "$SUITE_DIR/WaveDeck/icon.png"
cp "$ROOT_DIR/WaveDeck/docs/WaveDeck_Handbuch.html" "$SUITE_DIR/WaveDeck/"
cp "$ROOT_DIR/WaveDeck/docs/SCHNELLSTART.md" "$SUITE_DIR/WaveDeck/"

# udev rule for FX5 USB-DMX
cat > "$SUITE_DIR/99-fx5-dmx.rules" <<'EOF'
# FX5 / Digital Enlightenment USB-DMX Interface (VID 0x16C0, PID 0x088B)
SUBSYSTEM=="hidraw", ATTRS{idVendor}=="16c0", ATTRS{idProduct}=="088b", MODE="0666", TAG+="uaccess"
EOF
cp "$SUITE_DIR/99-fx5-dmx.rules" "$SUITE_DIR/StageLight/99-fx5-dmx.rules"

# Example systemd user unit for headless StageLight
cat > "$SUITE_DIR/stagelight.service" <<'EOF'
[Unit]
Description=StageLight DMX Controller & WebSocket Bridge
After=network.target sound.target

[Service]
Type=simple
WorkingDirectory=%h/.local/opt/StageAudio-Suite/StageLight
ExecStart=%h/.local/opt/StageAudio-Suite/StageLight/StageLight --console --no-open
Restart=on-failure
RestartSec=2

[Install]
WantedBy=default.target
EOF
cp "$SUITE_DIR/stagelight.service" "$SUITE_DIR/StageLight/stagelight.service"

# Linux installer script
cat > "$SUITE_DIR/install.sh" <<'EOF'
#!/usr/bin/env bash
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
PREFIX="${STAGEAUDIO_PREFIX:-$HOME/.local/opt/StageAudio-Suite}"
BIN_DIR="$HOME/.local/bin"
APP_DIR="$HOME/.local/share/applications"
INSTALL_UDEV=0

for arg in "$@"; do
  case "$arg" in
    --with-udev) INSTALL_UDEV=1 ;;
    --prefix=*)  PREFIX="${arg#*=}" ;;
    *)
      echo "Verwendung: $0 [--with-udev] [--prefix=/pfad]" >&2
      exit 1
      ;;
  esac
done

echo "Installiere StageAudio Suite nach: $PREFIX"
mkdir -p "$PREFIX" "$BIN_DIR" "$APP_DIR"

for app in StagePlayerPro StageRec StageLight StageSync WaveDeck; do
  if [[ -d "$SCRIPT_DIR/$app" ]]; then
    mkdir -p "$PREFIX/$app"
    if [[ "$app" == "StageLight" && -d "$PREFIX/StageLight/config" ]]; then
      cp -rn "$SCRIPT_DIR/StageLight/config/." "$PREFIX/StageLight/config/" || true
      cp "$SCRIPT_DIR/StageLight/StageLight" "$PREFIX/StageLight/StageLight"
      cp -r "$SCRIPT_DIR/StageLight/web" "$PREFIX/StageLight/"
      cp "$SCRIPT_DIR/StageLight/icon.png" "$PREFIX/StageLight/icon.png"
      cp "$SCRIPT_DIR/StageLight/"*.html "$SCRIPT_DIR/StageLight/"*.md "$PREFIX/StageLight/"
    else
      cp -r "$SCRIPT_DIR/$app/." "$PREFIX/$app/"
    fi
    chmod +x "$PREFIX/$app/$app"
  fi
done

ln -sf "$PREFIX/StagePlayerPro/StagePlayerPro" "$BIN_DIR/stageplayerpro"
ln -sf "$PREFIX/StageRec/StageRec" "$BIN_DIR/stagerec"
ln -sf "$PREFIX/StageLight/StageLight" "$BIN_DIR/stagelight"
ln -sf "$PREFIX/StageSync/StageSync" "$BIN_DIR/stagesync"
ln -sf "$PREFIX/WaveDeck/WaveDeck" "$BIN_DIR/wavedeck"

cat > "$APP_DIR/stageplayerpro.desktop" <<DESKTOP
[Desktop Entry]
Type=Application
Name=StagePlayer Pro
Comment=Live Mehrspur-Audio & MIDI Player
Exec=$PREFIX/StagePlayerPro/StagePlayerPro
Icon=$PREFIX/StagePlayerPro/icon.png
Categories=AudioVideo;Audio;Music;
Terminal=false
DESKTOP

cat > "$APP_DIR/stagerec.desktop" <<DESKTOP
[Desktop Entry]
Type=Application
Name=StageRec
Comment=Mehrspur-Recorder & Virtual Soundcheck
Exec=$PREFIX/StageRec/StageRec
Icon=$PREFIX/StageRec/icon.png
Categories=AudioVideo;Audio;Recorder;
Terminal=false
DESKTOP

cat > "$APP_DIR/stagelight.desktop" <<DESKTOP
[Desktop Entry]
Type=Application
Name=StageLight
Comment=FX5 USB-DMX Lichtcontroller & Web-UI
Exec=$PREFIX/StageLight/StageLight
Path=$PREFIX/StageLight
Icon=$PREFIX/StageLight/icon.png
Categories=AudioVideo;Audio;
Terminal=true
DESKTOP

cat > "$APP_DIR/stagesync.desktop" <<DESKTOP
[Desktop Entry]
Type=Application
Name=StageSync
Comment=3-2-1 Live-Backup & Snapshot-Manager
Exec=$PREFIX/StageSync/StageSync
Icon=$PREFIX/StageSync/icon.png
Categories=Utility;Archiving;
Terminal=false
DESKTOP

cat > "$APP_DIR/wavedeck.desktop" <<DESKTOP
[Desktop Entry]
Type=Application
Name=WaveDeck
Comment=Pausen- & Zuspiel-Player mit StageLight-Bridge & Web-Remote
Exec=$PREFIX/WaveDeck/WaveDeck
Icon=$PREFIX/WaveDeck/icon.png
Categories=AudioVideo;Audio;Music;
Terminal=false
DESKTOP

chmod +x "$APP_DIR/stageplayerpro.desktop" \
         "$APP_DIR/stagerec.desktop" \
         "$APP_DIR/stagelight.desktop" \
         "$APP_DIR/stagesync.desktop" \
         "$APP_DIR/wavedeck.desktop"

if command -v update-desktop-database >/dev/null 2>&1; then
  update-desktop-database "$APP_DIR" >/dev/null 2>&1 || true
fi

if [[ "$INSTALL_UDEV" -eq 1 && -f "$SCRIPT_DIR/99-fx5-dmx.rules" ]]; then
  echo "Installiere udev-Regel fuer FX5 USB-DMX (erfordert sudo)..."
  sudo cp "$SCRIPT_DIR/99-fx5-dmx.rules" /etc/udev/rules.d/99-fx5-dmx.rules
  sudo udevadm control --reload-rules
  sudo udevadm trigger
fi

echo ""
echo "Installation abgeschlossen!"
echo "  Starter im Anwendungsmenue angelegt unter: $APP_DIR"
echo "  CLI-Befehle verlinkt unter: $BIN_DIR (stageplayerpro, stagerec, stagelight, stagesync, wavedeck)"
if [[ "$INSTALL_UDEV" -eq 0 ]]; then
  echo "  Hinweis fuer FX5 USB-DMX: Fuehre fuer Hardware-Zugriff ohne root einmalig aus:"
  echo "    sudo cp \"$SCRIPT_DIR/99-fx5-dmx.rules\" /etc/udev/rules.d/ && sudo udevadm control --reload-rules && sudo udevadm trigger"
fi
EOF
chmod +x "$SUITE_DIR/install.sh"

# Linux README
cat > "$SUITE_DIR/README_LINUX.txt" <<EOF
StageAudio Suite - Linux ($ARCH) Portable Release
====================================================

Enthaltene Programme:
- StagePlayerPro v2.4.0  (ALSA + JACK Audio, Shared-Mem RecTap, BandHelper Setlisten-Import & OSC :9000, WING OSC & Ansage-Boost, Web-Remote :8080)
- StageRec       v1.0.0  (ALSA + JACK Multitrack Recorder & Virtual Soundcheck)
- StageLight     v1.0.0  (FX5 USB-DMX via /dev/hidraw*, ALSA MIDI, Web-UI & Bridge :8090)
- StageSync      v1.1.0  (3-2-1 Backup mit Hardlink-Snapshots, Offline USB -> Backup-PC Sync & Linux USB-Mount-Erkennung)
- WaveDeck       v1.3.0  (ALSA/JACK Studio-Player: Waveform, Cues, 5-Band-EQ, 3 Browser, Touch-Dock, QR, StageLight :8090, Web-Remote :18401)

Schnellstart (Linux Mint / Ubuntu):
1. Archiv entpacken:
     tar -xzf StageAudio-Suite-linux-${ARCH}.tar.gz
     cd StageAudio-Suite
2. Optional im Benutzer-Menue installieren (inkl. udev-Regel fuer FX5 USB-DMX):
     ./install.sh --with-udev

Runtime-Abhaengigkeiten (falls auf Minimal-System benoetigt):
  sudo apt-get install -y libasound2 libjack-jackd2-0 libfreetype6 libfontconfig1 libx11-6 libxext6 libxinerama1 libxrandr2 libxcursor1 libgl1 unzip

Headless StageLight als systemd-User-Service:
  mkdir -p ~/.config/systemd/user
  cp stagelight.service ~/.config/systemd/user/
  systemctl --user enable --now stagelight.service
EOF

# Package individual app archives + combined suite archive
tar -C "$SUITE_DIR" -czf "$RELEASE_DIR/StagePlayerPro-v2.4.0-linux-${ARCH}.tar.gz" StagePlayerPro
tar -C "$SUITE_DIR" -czf "$RELEASE_DIR/StageRec-v1.0.0-linux-${ARCH}.tar.gz" StageRec
tar -C "$SUITE_DIR" -czf "$RELEASE_DIR/StageLight-v1.0.0-linux-${ARCH}.tar.gz" StageLight
tar -C "$SUITE_DIR" -czf "$RELEASE_DIR/StageSync-v1.1.0-linux-${ARCH}.tar.gz" StageSync
tar -C "$SUITE_DIR" -czf "$RELEASE_DIR/WaveDeck-v1.3.0-linux-${ARCH}.tar.gz" WaveDeck
tar -C "$STAGING_DIR" -czf "$RELEASE_DIR/StageAudio-Suite-linux-${ARCH}.tar.gz" StageAudio-Suite

rm -rf "$STAGING_DIR"

(
  cd "$RELEASE_DIR"
  sha256sum *.tar.gz > SHA256SUMS-linux.txt
)

echo ""
echo "=== Linux Release-Artefakte erstellt in: $RELEASE_DIR ==="
ls -lh "$RELEASE_DIR"
