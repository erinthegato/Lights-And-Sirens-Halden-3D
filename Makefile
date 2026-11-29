# PC builds (the Vita build is in vita/CMakeLists.txt)
#   make pc      - playable PC version (SDL2 + OpenGL)
#   make test    - headless test with OSMesa, writes screenshots to shots/
SRC = src/mesh.c src/world.c src/hud.c src/models.c src/records.c src/actors.c src/gesture.c \
      src/audio.c src/player.c src/ui.c src/game.c src/env.c src/voice.c src/career.c
CFLAGS = -O2 -g -Wall -Wextra -Wno-unused-parameter -Wno-missing-field-initializers -std=gnu99
LIBS = -lm -lpthread

pc: $(SRC) src/main_pc.c src/*.h
	$(CC) $(CFLAGS) -o lash3d $(SRC) src/main_pc.c `sdl2-config --cflags --libs` -lGL $(LIBS)

lash_test: $(SRC) tests/headless.c src/*.h
	$(CC) $(CFLAGS) -fsanitize=address,undefined -o lash_test $(SRC) tests/headless.c -lOSMesa $(LIBS)

test: lash_test
	ASAN_OPTIONS=detect_leaks=0 ./lash_test shots

clean:
	rm -f lash3d lash_test
.PHONY: pc test clean
