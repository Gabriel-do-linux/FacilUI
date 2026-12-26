CC = gcc
CFLAGS = -O2 -Wall -Wextra -fPIC -Iinclude -Isrc $(shell pkg-config --cflags cairo x11 wayland-client)
LIBS = $(shell pkg-config --libs cairo x11 wayland-client)
VERSAO = 3.0.2

all: libfacil.so.1 exemplo

src/xdg-shell-client-protocol.h: src/xdg-shell.xml
	wayland-scanner client-header $< $@

src/xdg-shell-protocol.c: src/xdg-shell.xml
	wayland-scanner private-code $< $@

src/xdg-decoration-client-protocol.h: src/xdg-decoration.xml
	wayland-scanner client-header $< $@

src/xdg-decoration-protocol.c: src/xdg-decoration.xml
	wayland-scanner private-code $< $@

libfacil.so.1: src/facil.c src/xdg-shell-protocol.c src/xdg-shell-client-protocol.h src/xdg-decoration-protocol.c src/xdg-decoration-client-protocol.h include/facil.h
	$(CC) $(CFLAGS) -shared -Wl,-soname,libfacil.so.1 -o $@ src/facil.c src/xdg-shell-protocol.c src/xdg-decoration-protocol.c $(LIBS)
	ln -sf libfacil.so.1 libfacil.so

exemplo: exemplos/exemplo.c libfacil.so.1
	$(CC) -O2 -Wall -Iinclude -o $@ exemplos/exemplo.c -L. -lfacil -Wl,-rpath,'$$ORIGIN'

deb: libfacil.so.1
	rm -rf pacote
	mkdir -p pacote/DEBIAN pacote/usr/include pacote/usr/lib/x86_64-linux-gnu/pkgconfig \
	         pacote/usr/bin pacote/usr/share/doc/facil pacote/usr/share/facil
	cp packaging/control pacote/DEBIAN/control
	cp include/facil.h pacote/usr/include/
	cp libfacil.so.1 pacote/usr/lib/x86_64-linux-gnu/
	ln -s libfacil.so.1 pacote/usr/lib/x86_64-linux-gnu/libfacil.so
	cp packaging/facil.pc pacote/usr/lib/x86_64-linux-gnu/pkgconfig/
	cp packaging/facilcc pacote/usr/bin/facilcc
	chmod 755 pacote/usr/bin/facilcc
	cp README.md LICENSE pacote/usr/share/doc/facil/
	cp LICENSE pacote/usr/share/doc/facil/copyright
	mkdir -p pacote/usr/share/doc/facil/docs/img
	cp docs/index.html pacote/usr/share/doc/facil/docs/
	cp docs/img/*.png pacote/usr/share/doc/facil/docs/img/
	cp exemplos/*.c exemplos/icone.png pacote/usr/share/facil/
	chmod -R go-w,go+rX,g-s pacote; chmod 755 pacote/DEBIAN; dpkg-deb --build --root-owner-group pacote facil-ui_$(VERSAO)_amd64.deb

clean:
	rm -f libfacil.so libfacil.so.1 exemplo facil-ui_*.deb \
	      src/xdg-shell-client-protocol.h src/xdg-shell-protocol.c src/xdg-decoration-client-protocol.h src/xdg-decoration-protocol.c
	rm -rf pacote
