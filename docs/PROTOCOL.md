# Protocol USB del MSX Game Reader

Notes sobre com parla el lector, obtingudes per enginyeria inversa (anàlisi del `MSXGr.dll` original, la feina de psxdev i captures pròpies). **No és documentació oficial.** Allò que és una hipòtesi s'indica com a tal.

## Dispositiu

| | |
|---|---|
| Vendor ID | `0x1125` |
| Product ID | `0xAC01` (ASCII) · `0xAC02` (Sunrise) |
| Velocitat | Full-speed (12 Mbps) |
| Configuració / interfície | 1 / 0, classe de fabricant (`0xFF`) |
| Endpoint IN | `0x82`, bulk, 64 bytes |
| Endpoint OUT | `0x02`, bulk, 64 bytes |

## Ordres

Cada ordre és una petició de control de fabricant amb **`bmRequestType = 0xC0`**, `wLength = 0`, i dues dades als camps de la petició:

- `bRequest` = número d'ordre
- `wValue` = adreça de memòria (o port d'E/S)
- `wIndex` = nombre de bytes

Les dades viatgen després pel canal **bulk** (IN `0x82` per llegir, OUT `0x02` per escriure).

| Ordre | Què fa | Dades |
|---|---|---|
| 1 | Estat de la ranura (`wValue = 0`, `wIndex = 3`) | 3 bytes per IN |
| 2 | Llegir memòria | `wIndex` bytes per IN |
| 3 | Escriure memòria | `wIndex` bytes per OUT |
| 4 | Llegir E/S | `wIndex` bytes per IN |
| 5 | Escriure E/S | `wIndex` bytes per OUT |

**Estat (ordre 1).** Tres bytes. Observat: `01 FF 00` amb cartutx posat. El primer byte s'ha fet servir com a número de ranura (el `MSXGr.dll` original l'utilitza com a índex 0–15); el segon és diferent de zero quan hi ha cartutx.

Les ordres 4 i 5 les fa servir blueMSX; no s'han verificat contra cap dispositiu d'E/S real.

## Particularitats observades (importants per implementar-ho)

1. **El firmware no completa la petició de control.** La fase d'estat de la petició no s'acaba mai (a Linux, amb un controlador xHCI). Les dades sí que s'executen. Per això la petició s'envia de forma asíncrona, es fa la transferència bulk i després es **cancel·la** la petició de control. Esperar-la fa que cada ordre trigui un temps d'espera sencer. A Windows no s'ha comprovat si es completa.
2. **Les lectures bulk han de ser múltiples de 64 bytes.** Si no, libusb dóna `LIBUSB_ERROR_OVERFLOW` quan l'últim paquet no hi cap. Es llegeix en un buffer intermedi arrodonnit.
3. **Hi pot haver bytes sobrants a la FIFO d'entrada** (d'uns pocs bytes a uns quants KB, i de tant en tant gairebé 64 KB). Si no es buiden, la resposta següent surt desplaçada. Abans de cada lectura es llegeix i descarta tot el que hi hagi. L'origen d'aquests bytes és **desconegut**.
4. **De tant en tant una escriptura de registre (canvi de banc) es perd** o una lectura torna dades del banc anterior. Per això `msxdump` llegeix cada banc dues vegades (la segona després de seleccionar un altre banc) i exigeix que coincideixin.
5. Les peticions més grans de 16 KB es parteixen en blocs de 16 KB.

## Seqüència d'una lectura (resum)

    1. buidar bytes sobrants de la FIFO d'entrada (lectura bulk IN amb temps d'espera curt)
    2. enviar la petició de control (ordre 2, adreça, longitud), sense esperar-ne la fi
    3. llegir `longitud` bytes (arrodonida a múltiples de 64) pel bulk IN 0x82
    4. cancel·lar la petició de control

## Seqüència d'una escriptura

    1. enviar la petició de control (ordre 3, adreça, longitud), sense esperar-ne la fi
    2. enviar les dades pel bulk OUT 0x02
    3. cancel·lar la petició de control
