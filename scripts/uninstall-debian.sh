#!/bin/sh
# Desinstal.la msxdump, la finestra i la regla udev.
set -e
cd "$(dirname "$0")/.."
sudo make uninstall
sudo udevadm control --reload-rules
echo "Desinstal.lat."
