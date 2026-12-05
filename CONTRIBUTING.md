# Com col·laborar

## Informar d'un problema

Perquè es pugui entendre, adjunta:

1. La distribució i el lector (`lsusb | grep 1125`).
2. La sortida **sencera** de `msxdump` (amb `-v` si és un error de comunicació) i la de `msxdump -t`.
3. El nom del cartutx, el que esperaves i el que ha passat.
4. Si és un cartutx que no es reconeix: la línia `Windows changed per register` de la sortida.

## Proves

    make test

Han de passar totes abans d'enviar canvis. Un mapper nou ha d'afegir-se a `src/autodetect.c` i a `tests/simtest.c` (amb un cartutx simulat que en reprodueixi les adreces de registre).

## Estil

- C99 (`-std=gnu99`), sense dependències a banda de libusb.
- La part de detecció (`src/autodetect.c`) no ha de fer servir USB directament: rep funcions de lectura i escriptura, per poder provar-la sense maquinari.
- Tot el codi és GPL-2.0.

## Què seria especialment útil

- Proves amb el lector d'ASCII (AC01), amb ASCII16 i amb altres mappers reals.
- Informació sobre l'origen dels bytes sobrants que envia el lector (vegeu `docs/PROTOCOL.md`).
- Suport per a altres distribucions (noms de paquets i regla udev).
