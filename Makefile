# msxdump per a Linux (Debian/Ubuntu). Necessita: gcc, make, pkg-config, libusb-1.0-0-dev.
CC ?= gcc
CFLAGS ?= -O2
CFLAGS += -std=gnu99 -Wall -Wno-deprecated-declarations -I./include $(shell pkg-config --cflags libusb-1.0)
LIBS = $(shell pkg-config --libs libusb-1.0)
SRC = src/msxGameReader.c src/autodetect.c src/debugnet.c
PREFIX ?= /usr/local

all: msxdump

msxdump: $(SRC) include/autodetect.h include/debugnet.h
	$(CC) $(CFLAGS) $(SRC) -o $@ $(LIBS)

# proves de la logica (sense maquinari): deteccio de mapper/mida amb cartutxos simulats + finestra amb un msxdump fals
test: tests/simtest.c src/autodetect.c include/autodetect.h
	$(CC) -std=gnu99 -Wall -I./include tests/simtest.c src/autodetect.c -o simtest
	./simtest
	python3 tests/test_gui.py

# sudo make install   (instal.la el programa, la finestra, l'entrada de menu i la regla udev)
install: msxdump
	install -Dm755 msxdump $(DESTDIR)$(PREFIX)/bin/msxdump
	install -Dm755 gui/msxdump_gui.py $(DESTDIR)$(PREFIX)/bin/msxdump-gui
	install -Dm644 packaging/msxdump-gui.desktop $(DESTDIR)/usr/share/applications/msxdump-gui.desktop
	install -Dm644 packaging/99-msxgamereader.rules $(DESTDIR)/etc/udev/rules.d/99-msxgamereader.rules
	@echo "Instal.lat. Recarrega udev:  sudo udevadm control --reload-rules && sudo udevadm trigger"
	@echo "Despres desconnecta i torna a connectar el lector."

uninstall:
	rm -f $(DESTDIR)$(PREFIX)/bin/msxdump $(DESTDIR)$(PREFIX)/bin/msxdump-gui
	rm -f $(DESTDIR)/usr/share/applications/msxdump-gui.desktop
	rm -f $(DESTDIR)/etc/udev/rules.d/99-msxgamereader.rules

clean:
	rm -f msxdump simtest

.PHONY: all test install uninstall clean
