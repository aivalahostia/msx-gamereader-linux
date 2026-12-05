# Guia: msxdump per a Linux (Debian/Ubuntu) — bolcar cartutxos MSX amb el MSX Game Reader

Aquesta guia explica com compilar i instal·lar `msxdump` (programa de línia d'ordres) i `msxdump-gui` (finestra gràfica) per llegir cartutxos MSX amb el lector d'ASCII o de Sunrise. Detecta sol el mapper i la mida de la ROM i desa el fitxer `.rom`.

**Estat de les proves.** Provat a Debian 13 (nucli 6.12) amb un lector Sunrise (USB ID 1125:AC02). Cartutxos provats amb el lector real: Galaxian (ROM plana de 16 KB), Scramble Formation (ASCII8, 256 KB), Nemesis 2 (Konami SCC, 128 KB) i un Konami sense SCC (128 KB; dos bolcats van donar el mateix contingut). ASCII16 només s'ha provat amb cartutxos simulats. No s'ha provat amb el lector d'ASCII (AC01) ni a altres distribucions.

## 1. Què és (i què no és)

- **No cal cap driver de nucli.** El programa parla amb el lector des de l'espai d'usuari amb libusb.
- Només cal una **regla udev** perquè el teu usuari pugui accedir al dispositiu sense ser root (l'script d'instal·lació ja la posa).
- Només **llegeix** cartutxos: no n'escriu ni en guarda partides (SRAM).

## 2. Requisits

- Debian o Ubuntu amb accés a `sudo`.
- Paquets: `build-essential`, `pkg-config`, `libusb-1.0-0-dev`, `python3` i `python3-tk` (aquest últim només per a la finestra gràfica).
- El projecte (`msxdump-linux-v1.0.0.zip`) descomprimit en una carpeta, per exemple `~/msxdump-linux`.

## 3. Instal·lació ràpida

    cd ~/msxdump-linux
    ./scripts/install-debian.sh

L'script fa això, en ordre:

1. Instal·la els paquets amb `apt`.
2. Compila `msxdump` (`make`).
3. L'instal·la a `/usr/local/bin`, amb la finestra `msxdump-gui`, l'entrada del menú («Utilitats > MSX Game Reader») i la regla udev (`make install`).
4. Recarrega udev i, si no ets al grup `plugdev`, t'hi afegeix (cal tornar a iniciar la sessió).

Després **desconnecta i torna a connectar el lector**.

## 4. Instal·lació manual (si prefereixes veure cada pas)

    sudo apt install build-essential pkg-config libusb-1.0-0-dev python3 python3-tk
    cd ~/msxdump-linux
    make
    sudo make install
    sudo udevadm control --reload-rules
    sudo udevadm trigger

Després, desconnecta i torna a connectar el lector. La regla udev (`/etc/udev/rules.d/99-msxgamereader.rules`) dona accés als IDs 1125:AC01 i 1125:AC02 al teu usuari (`uaccess`) i al grup `plugdev`.

## 5. Comprova que funciona

    lsusb | grep 1125
    msxdump -t

- `lsusb` ha de mostrar el dispositiu (`ID 1125:ac02` o `ac01`).
- `msxdump -t` fa un diagnòstic de només lectura i ha de mostrar `Slot status bytes: 01 FF 00` (el segon byte és `FF` si hi ha un cartutx).

## 6. Bolcar un cartutx

Posa el cartutx al lector i executa:

    msxdump joc.rom

El programa:

1. Detecta el mapper provant els registres de canvi de banc i mirant quines finestres de memòria canvien.
2. Mesura la mida buscant on es repeteix el contingut (mirall d'adreces).
3. Llegeix cada banc **dues vegades** i comprova que coincideixin (si no, repeteix la lectura).
4. Retalla els bancs finals buits (tot `FF`) i deixa la mida en potència de 2.
5. Mostra el CRC32 del fitxer i una «segona opinió» mirant les escriptures als registres de banc que hi ha al codi de la ROM.

Opcions útils:

| Opció | Què fa |
|---|---|
| `-m <mapper>` | força el mapper: `auto` (per defecte), `plain`, `konami`, `scc`, `ascii8`, `ascii16`, `ascii8f8`, `ascii16f8` |
| `-s <KB>` | força la mida en KB (no retalla) |
| `-k` | conserva els bancs buits del final |
| `-f` | lectura ràpida: una sola lectura per banc, sense verificar |
| `-R <fitxer>` | compara cada banc amb una ROM de referència |
| `-c <fitxer>` | analitza una ROM **sense el lector** (capçalera, bancs, mapper més probable) |
| `-v` | mostra tots els missatges USB (detall) |
| `-r` | reinicia el dispositiu USB abans de llegir |
| `-t` | diagnòstic USB de només lectura |

Exemples:

    msxdump nemesis2.rom
    msxdump -m scc -s 128 nemesis2.rom
    msxdump -R referencia.rom -m ascii8 -s 256 scramble.rom
    msxdump -c scramble.rom

Comprova sempre el **CRC32** final amb una base de dades de ROMs (p. ex. la d'openMSX), perquè que dues lectures coincideixin no demostra per si sol que coincideixin amb l'original.

## 7. La finestra gràfica

Obre «MSX Game Reader» al menú (Utilitats) o escriu `msxdump-gui`. Permet triar el fitxer de sortida, el mapper, la mida i una ROM de referència opcional; mostra una barra de progrés, el registre i un resum amb el CRC32. Per dins crida `msxdump -g`.

## 8. Tipus de cartutxos suportats

- **Sense mapper:** ROM de 8, 16 o 32 KB.
- **Konami** (sense SCC), **Konami SCC**, **ASCII8** i **ASCII16**.
- **ASCII8F8 i ASCII16F8** (variants de Taito).

No hi ha suport per a mappers especials (R-Type, Game Master 2, SCC+, Halnote…), ni per a mappers que canvien de banc per ports d'E/S, ni per llegir la SRAM de les partides. Una ROM de més d'1 MB (amb bancs de 8 KB) no es pot mesurar pel mirall: cal indicar `-s`.

## 9. Si alguna cosa falla

| Símptoma | Causa probable | Què fer |
|---|---|---|
| `No MSX Game Reader found` | permisos o lector no connectat | `lsusb \| grep 1125`; reconnecta el lector; comprova que la regla udev existeix; prova amb `sudo msxdump -t` per descartar permisos |
| `LIBUSB_ERROR_TIMEOUT`, lectures que no acaben | lector en mal estat | desconnecta'l, espera 5 s i torna'l a connectar; prova `msxdump -r` |
| `Mapper not recognised` | mapper no suportat o cartutx mal encaixat | reposiciona el cartutx; prova `-m` amb el mapper que correspongui i `-s` |
| `Reads are not repeatable` | lectures inestables | reconnecta el lector i reposiciona el cartutx |
| `Discarded N stale byte(s)` | el lector enviava bytes sobrants | és normal (el programa els descarta); si surt sempre, reconnecta'l |
| La mida no és la esperada | farciment `FF` al final del xip | `-k` per conservar-lo, o `-s <KB>` per fixar-la |
| La finestra no s'obre | falta `python3-tk` | `sudo apt install python3-tk` |
| Error en compilar: `libusb.h` | falta `libusb-1.0-0-dev` | `sudo apt install libusb-1.0-0-dev pkg-config` |

## 10. Desinstal·lar

    cd ~/msxdump-linux
    ./scripts/uninstall-debian.sh

Esborra `msxdump`, `msxdump-gui`, l'entrada del menú i la regla udev.

## 11. Contingut del projecte i llicència

Vegeu l'estructura al `README.md`. Documentació relacionada: `docs/MAPPERS.md` (com es detecta cada mapper i la mida) i `docs/PROTOCOL.md` (com parla el lector).

Llicència: GPL-2.0 (`LICENSE`). El protocol del lector ve de la feina de psxdev i de l'anàlisi del `MSXGr.dll` original; els noms dels mappers segueixen la documentació del SofaROM. libusb és LGPL i s'instal·la amb el paquet `libusb-1.0-0-dev`.
