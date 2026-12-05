#!/bin/sh
# Instal.la dependencies, compila msxdump i el deixa instal.lat amb la regla udev (Debian/Ubuntu).
# Executa'l com a usuari normal (demana sudo quan cal):  ./scripts/install-debian.sh
set -e
cd "$(dirname "$0")/.."

sudo apt-get update
sudo apt-get install -y build-essential pkg-config libusb-1.0-0-dev python3 python3-tk

make clean
make
sudo make install
sudo udevadm control --reload-rules
sudo udevadm trigger

# Cal nomes si no ets en una sessio d'escriptori (la regla ja dona acces amb "uaccess")
if ! id -nG "$USER" | grep -qw plugdev; then
    sudo usermod -aG plugdev "$USER"
    echo "T'he afegit al grup plugdev: tanca la sessio i torna a entrar."
fi

echo "Fet. Desconnecta i torna a connectar el lector. Prova:  msxdump sortida.rom   o la finestra:  msxdump-gui"
