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
RELEASE_DIR="$ROOT_DIR/StageAudio_Releases_macOS"
STAGING_DIR="$RELEASE_DIR/_staging"
PKG_NAME="StagePlayerPro-v2.3.0-macos"
PKG_DIR="$STAGING_DIR/$PKG_NAME"
ARCH="$(uname -m)"
NPROC="$(sysctl -n hw.ncpu 2>/dev/null || echo 4)"

echo "=== StagePlayer Pro macOS Build & Release ($ARCH, $NPROC Kerne) ==="
echo "Repository: $ROOT_DIR"

find_built_path() {
  for candidate in "$@"; do
    if [[ -e "$candidate" ]]; then
      echo "$candidate"
      return 0
    fi
  done
  return 1
}

if [[ "$CLEAN_BUILD" -eq 1 ]]; then
  echo "Bereinige bestehenden macOS build-Ordner..."
  rm -rf "$ROOT_DIR/StagePlayerPro/build"
fi

if [[ "$SKIP_BUILD" -eq 0 ]]; then
  echo ""
  echo "=== Konfiguriere & Baue StagePlayerPro (macOS) ==="
  cmake -S "$ROOT_DIR/StagePlayerPro" -B "$ROOT_DIR/StagePlayerPro/build" -DCMAKE_BUILD_TYPE=Release
  cmake --build "$ROOT_DIR/StagePlayerPro/build" --config Release --target StagePlayerPro StagePlayerProTests --parallel "$NPROC"
fi

PLAYER_APP="$(find_built_path \
  "$ROOT_DIR/StagePlayerPro/build/StagePlayerPro_artefacts/Release/StagePlayerPro.app" \
  "$ROOT_DIR/StagePlayerPro/build/StagePlayerPro_artefacts/StagePlayerPro.app")"

PLAYER_TEST_BIN="$(find_built_path \
  "$ROOT_DIR/StagePlayerPro/build/StagePlayerProTests_artefacts/Release/StagePlayerProTests" \
  "$ROOT_DIR/StagePlayerPro/build/StagePlayerProTests_artefacts/StagePlayerProTests")"

if [[ "$SKIP_TESTS" -eq 0 ]]; then
  echo ""
  echo "=== Fuehre StagePlayerPro Unit-Tests (macOS) aus ==="
  rc=1
  for attempt in 1 2 3; do
    if [[ "$attempt" -gt 1 ]]; then
      echo "Wiederhole StagePlayerProTests (Versuch $attempt/3, RedundancySyncManager Timing-Flake-Schutz)..."
      sleep 1
    fi
    if "$PLAYER_TEST_BIN"; then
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
fi

echo ""
echo "=== Paketiere macOS Portable-Archiv (.zip) ==="
rm -rf "$RELEASE_DIR"
mkdir -p "$PKG_DIR/docs"

ditto "$PLAYER_APP" "$PKG_DIR/StagePlayerPro.app"
cp "$ROOT_DIR/StagePlayerPro/README.md" "$PKG_DIR/"
cp "$ROOT_DIR/StagePlayerPro/CHANGELOG.md" "$PKG_DIR/"
cp "$ROOT_DIR/StagePlayerPro/docs/StagePlayerPro_Handbuch.html" "$PKG_DIR/docs/"
cp "$ROOT_DIR/StagePlayerPro/docs/SCHNELLSTART.md" "$PKG_DIR/docs/"
cp "$ROOT_DIR/StagePlayerPro/docs/WING_Rack_Einrichtung_Anleitung.pdf" "$PKG_DIR/docs/"

cat > "$PKG_DIR/README_MACOS.txt" <<EOF
StagePlayer Pro v2.3.0 - macOS ($ARCH)
======================================

Enthaltene Dateien:
- StagePlayerPro.app  (CoreAudio / CoreMIDI, Shared-Mem RecTap, WING Direct OSC, Web-Remote :8080)
- docs/StagePlayerPro_Handbuch.html
- docs/SCHNELLSTART.md
- docs/WING_Rack_Einrichtung_Anleitung.pdf

Hinweis zu macOS Gatekeeper:
Da das App-Bundle nicht ueber Apple Developer ID kostenpflichtig notarisiert ist,
kann macOS beim ersten Start eine Sicherheitsmeldung anzeigen:
  Rechtsklick auf StagePlayerPro.app -> "Oeffnen" (oder Systemeinstellungen -> Datenschutz & Sicherheit -> "Dennoch oeffnen").
EOF

ZIP_PATH="$RELEASE_DIR/StagePlayerPro-v2.3.0-macos-${ARCH}.zip"
ditto -c -k --sequesterRsrc --keepParent "$PKG_DIR" "$ZIP_PATH"

rm -rf "$STAGING_DIR"

(
  cd "$RELEASE_DIR"
  shasum -a 256 *.zip > SHA256SUMS-macos.txt
)

echo ""
echo "=== macOS Release-Artefakte erstellt in: $RELEASE_DIR ==="
ls -lh "$RELEASE_DIR"
