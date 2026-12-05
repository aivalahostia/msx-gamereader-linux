# Mappers: com es detecten i quins es suporten

Els noms i les adreces de canvi de banc segueixen la documentació del SofaROM (Louthrax) i la wiki de l'MSX Resource Center.

## Mappers suportats

| Mapper | Banc | Registres de canvi de banc |
|---|---|---|
| Sense mapper | — | cap (ROM de 8, 16 o 32 KB) |
| Konami (sense SCC) | 8 KB | `6000` `8000` `A000` (el banc de `4000` és fix) |
| Konami SCC | 8 KB | `5000` `7000` `9000` `B000` |
| ASCII8 | 8 KB | `6000` `6800` `7000` `7800` |
| ASCII8F8 (Taito) | 8 KB | `67F8` `6FF8` `77F8` `7FF8` |
| ASCII16 | 16 KB | `6000` `7000` |
| ASCII16F8 (Taito) | 16 KB | `67F8` `77F8` |

## Com es detecta el mapper

El lector veu la memòria `4000h-BFFFh` com quatre finestres de 8 KB (`4000`, `6000`, `8000`, `A000`). La detecció:

1. Posa tots els registres a 0 i llegeix les quatre finestres **dues vegades**. Les finestres que difereixen entre les dues lectures (soroll del bus, zones buides) s'ignoren; si en són 3 o més, s'atura.
2. Per a cadascuna de 14 adreces (`4000`, `5000`, `6000`, `6800`, `7000`, `7800`, `8000`, `9000`, `A000`, `B000`, `67F8`, `6FF8`, `77F8`, `7FF8`) hi escriu el banc 1 i el banc 2, rellegeix les finestres i anota **quina finestra ha canviat**.
3. Compara aquesta «empremta» amb la de cada mapper, en aquest ordre: Konami SCC, ASCII8, ASCII8F8, Konami (que a més exigeix que `5000` no mogui res), ASCII16, ASCII16F8. Si cap registre ha mogut res, és una ROM sense mapper.

Això evita suposar adreces fixes: un Konami que només respon a `6000/8000/A000` exactes es reconeix igual que un que descodifica tota la franja.

## Com es mesura la mida

Es busca el **mirall d'adreces**: la mida és el menor nombre de bancs `p` (potència de 2) tal que els bancs `p`, `p+1` i `p+2` són idèntics als bancs 0, 1 i 2. Es prova fins a 128 bancs de 8 KB (o 64 de 16 KB), és a dir, 1 MB. Més enllà no es pot mesurar: cal indicar `-s`.

Després es **retallen** els bancs finals que són tot `FF` (xip més gran que les dades), deixant la mida en potència de 2. `-k` ho desactiva; `-s <KB>` força la mida.

## Lectura dels bancs

Cada banc es llegeix per la finestra amb un registre que s'ha vist funcionar (preferint una finestra sense soroll). Es llegeix **dues vegades**, la segona després de seleccionar un altre banc, i han de coincidir; si no, es repeteix (fins a 8 cops). `-f` fa una sola lectura.

## ROMs sense mapper

Es llegeix `4000h-BFFFh` dues vegades. Si les dues meitats de 16 KB són iguals, és una ROM de 16 KB (o de 8 KB si les quarts també ho són). Si la capçalera `AB` és només a `8000h`, són 16 KB que comencen allà. Si hi és a `4000h` i la segona pàgina és buida, són 16 KB. Altrament, 32 KB. Una pàgina que difereix entre les dues lectures es considera sense dades.

## Segona opinió des del codi de la ROM

Un cop llegida, es busquen a la ROM les instruccions `LD (nnnn),A` (opcode `32h`) cap a adreces de registre de cada mapper. Les adreces exclusives d'un mapper pesen 3 i les compartides 1. Si el codi canvia de banc com un mapper diferent del detectat (o la ROM sembla un MegaROM però només s'ha llegit una ROM plana), es mostra un avís. `msxdump -c fitxer.rom` fa només aquesta anàlisi, sense el lector.

És només una pista: el codi pot canviar de banc amb altres instruccions.

## Mappers que NO es suporten

- Amb SRAM per a partides: ASCII8SRAM, ASCII16SRAM, ESE-RAM/Mega-SRAM, Game Master 2 (Konami).
- Amb adreces i mida particulars: R-Type, Halnote, Holy Quran, Cross Blaim, Harry Fox, Super Lode Runner, Zemina (diverses variants), Super Pierrot, MSX-DOS 2 d'ASCII.
- Amb canvi de banc per ports d'E/S: Super Game 90, Multicart 32 in 1, MegaRam DDX, Zemina Golden Box i similars.
- Amb maquinari especial: Dooly, Play Ball, PAC, Konami Sound Cartridge (SCC+).

Alguns poden donar un resultat útil per semblança (per exemple, el Zemina 8K s'assembla al Konami), però no s'han provat. Si la detecció falla, prova `-m` i `-s`.
