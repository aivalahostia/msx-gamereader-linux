# Historial de canvis

Format inspirat en [Keep a Changelog](https://keepachangelog.com/).

## [1.0.0] - 2026-11-07

Primera versió publicada.

### Afegit
- `msxdump`: bolcat de cartutxos MSX amb el MSX Game Reader (ASCII/Sunrise) per libusb, sense driver de nucli.
- Detecció automàtica del mapper (Konami, Konami SCC, ASCII8, ASCII16, ASCII8F8, ASCII16F8 i ROMs sense mapper) i de la mida.
- Lectures verificades (dues vegades per banc), buidatge de bytes sobrants i retall del farciment `FF` del final.
- Segona opinió des del codi de la ROM i `-c` per analitzar un `.rom` sense el lector.
- Opcions `-m`, `-s`, `-k`, `-f`, `-R`, `-c`, `-v`, `-r`, `-t`, `-g`.
- Finestra gràfica `msxdump-gui` (Tkinter).
- Regla udev, entrada de menú, `make install` / `make uninstall` i scripts per a Debian/Ubuntu.
- Proves de la lògica (`make test`).

### Limitacions conegudes
- Només lectura (sense SRAM ni flash).
- Mappers amb SRAM, d'E/S o especials no suportats.
- Provat només amb un lector Sunrise (AC02) a Debian 13.
