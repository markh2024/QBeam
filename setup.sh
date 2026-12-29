#!/usr/bin/env bash
# Installs what is missing and upgrades what is present, then builds QBeam
set -euo pipefail
cd -- "$(dirname -- "${BASH_SOURCE[0]}")"
. /etc/os-release

case "$ID" in
    opensuse-tumbleweed)
        sudo zypper refresh
        sudo zypper install gcc-c++ cmake 'cmake(Qt6Core)' 'cmake(Qt6Widgets)' \
            'cmake(Qt6Sql)' qt6-sql-mysql 'cmake(Qt6Keychain)' mariadb mariadb-client lftp ;;
    debian)
        sudo apt-get update
        sudo apt-get install g++ cmake make qt6-base-dev libqt6sql6-mysql qtkeychain-qt6-dev \
            mariadb-server mariadb-client lftp ;;
    *) echo "Unsupported system: $ID" >&2; exit 1 ;;
esac

cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
echo "Built: $PWD/build/qbeam"
