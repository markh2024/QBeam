#!/usr/bin/env bash
# Build, do one test scan, then optionally install the user service
set -euo pipefail
cd -- "$(dirname -- "${BASH_SOURCE[0]}")"
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build

sudo systemctl enable --now mariadb
read -rsp "MariaDB root password: " QBEAM_DB_PASS; echo
export QBEAM_DB_PASS
./build/qbeamd --once
echo "Test scan OK."

read -rp "Install as a background service? [y/N] " a
[[ $a == [yY] ]] || exit 0
install -Dm755 build/qbeamd "$HOME/.local/bin/qbeamd"
esc=${QBEAM_DB_PASS//\\/\\\\}; esc=${esc//\"/\\\"}
mkdir -p "$HOME/.config/qbeam" "$HOME/.config/systemd/user"
(umask 077; printf 'QBEAM_DB_PASS="%s"\n' "$esc" > "$HOME/.config/qbeam/qbeamd.env")
cat > "$HOME/.config/systemd/user/qbeamd.service" <<'UNIT'
[Unit]
Description=QBeam website folder watcher

[Service]
EnvironmentFile=%h/.config/qbeam/qbeamd.env
ExecStart=%h/.local/bin/qbeamd
Restart=on-failure
RestartSec=30

[Install]
WantedBy=default.target
UNIT
systemctl --user daemon-reload
systemctl --user enable qbeamd
systemctl --user restart qbeamd
systemctl --user --no-pager status qbeamd
