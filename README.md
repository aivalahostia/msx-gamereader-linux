# msxdump-linux

**Bolca cartutxos MSX amb el MSX Game Reader d'ASCII / Sunrise des de Linux (Debian/Ubuntu).** Detecta sol el mapper i la mida de la ROM, i inclou una finestra gràfica.

| | |
|---|---|
| Plataforma | Linux (provat a Debian 13) |
| Llicència | GPL-2.0 |
| Versió | 1.0.0 |
| Estat | funciona amb un lector Sunrise (vegeu [Estat de les proves](#estat-de-les-proves)) |

## Què fa

- **Llegeix** cartutxos MSX i els desa com a `.rom`. No cal cap driver de nucli: parla amb el lector des de l'espai d'usuari amb libusb.
- **Detecta el mapper** (Konami, Konami SCC, ASCII8, ASCII16, les variants Taito F8 i les ROMs sense mapper) provant els registres de canvi de banc.
- **Mesura la mida** de la ROM i retalla el farciment buit del final.
- **Verifica la lectura:** cada banc es llegeix dues vegades i han de coincidir.
- **Dona una segona opinió** a partir del codi de la ROM, i pot analitzar un `.rom` sense el lector (`-c`).
- **Finestra gràfica** (`msxdump-gui`) amb barra de progrés i resum amb el CRC32.

Només llegeix: no escriu cartutxos ni en guarda partides (SRAM).

> **Procés complet, pas a pas** (instal·lar, comprovar, bolcar i resoldre problemes). La mateixa guia és a [`docs/GUIA_LINUX.md`](docs/GUIA_LINUX.md).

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

## Estructura del repositori

    msxdump-linux/
    ├── README.md                 aquest fitxer
    ├── LICENSE                   GPL-2.0
    ├── CHANGELOG.md              historial de canvis
    ├── CONTRIBUTING.md           com informar d'errors i col·laborar
    ├── Makefile                  make · make test · sudo make install · sudo make uninstall
    ├── src/
    │   ├── msxGameReader.c       comunicació USB i programa principal (msxdump)
    │   ├── autodetect.c          detecció de mapper i mida, lectura de bancs, anàlisi de ROMs
    │   └── debugnet.c            missatges de depuració
    ├── include/                  capçaleres
    ├── gui/
    │   └── msxdump_gui.py        finestra gràfica (Python/Tkinter)
    ├── packaging/
    │   ├── 99-msxgamereader.rules   regla udev (accés al lector sense ser root)
    │   └── msxdump-gui.desktop      entrada del menú
    ├── scripts/
    │   ├── install-debian.sh     instal·lació guiada
    │   └── uninstall-debian.sh   desinstal·lació
    ├── docs/
    │   ├── GUIA_LINUX.md         guia d'instal·lació i ús
    │   ├── MAPPERS.md            com es detecta cada mapper i la mida
    │   └── PROTOCOL.md           com parla el lector per USB
    └── tests/                    proves de la lògica (no cal el lector)

## Estat de les proves

**Provat amb el lector real** (Sunrise, AC02, Debian 13): Galaxian (ROM plana de 16 KB), Scramble Formation (ASCII8, 256 KB), Nemesis 2 (Konami SCC, 128 KB) i un Konami sense SCC (128 KB; dos bolcats van donar el mateix contingut).

**Provat només amb cartutxos simulats** (`make test`): ASCII16, ASCII8F8, ASCII16F8, diverses descodificacions de Konami, mides de 8 KB a 1 MB, farciment `FF` i escriptures de registre perdudes.

**No provat:** el lector d'ASCII (AC01), altres distribucions, mappers amb SRAM o d'E/S.

## Limitacions

- Només lectura. Sense SRAM ni escriptura a flash.
- Mappers no suportats i com es detecten: [`docs/MAPPERS.md`](docs/MAPPERS.md).
- Una ROM de més d'1 MB (bancs de 8 KB) no es pot mesurar pel mirall: cal indicar `-s`.
- Cada banc es llegeix dues vegades, així que un bolcat triga el doble que amb `-f`.
- El lector envia de tant en tant bytes sobrants (vegeu [`docs/PROTOCOL.md`](docs/PROTOCOL.md)); el programa els descarta, però no se sap què els provoca.

## Proves de desenvolupament

    make test

Comprova la detecció de mapper i mida amb cartutxos simulats i la lògica de la finestra amb un `msxdump` fals. No cal el lector ni una pantalla.

## Avís

Projecte independent: no té cap relació amb ASCII ni Sunrise. Fes-lo servir sota la teva responsabilitat i només amb cartutxos que posseeixis; la legalitat de fer-ne còpies depèn del teu país.

## Llicència i crèdits

GPL-2.0 (vegeu [`LICENSE`](LICENSE)). Parteix de la biblioteca d'espai d'usuari per al lector de psxdev; el protocol s'ha completat amb l'anàlisi del `MSXGr.dll` original, i els noms i adreces dels mappers segueixen la documentació del SofaROM. libusb és LGPL i s'instal·la amb `libusb-1.0-0-dev`.
