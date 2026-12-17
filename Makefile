SDL = SDL3-3.4.18
SHA256 = 9c75cf16330322c217dedd2e0609f1124f1b54b8633e763467b4684d0f4334a3
LIB = target/package/libhilen_window.a

.PHONY: package check
package: $(LIB)

target/$(SDL)/CMakeLists.txt:
	mkdir -p target
	gh release download release-3.4.18 -R libsdl-org/SDL -p $(SDL).tar.gz -D target --clobber
	printf '%s  %s\n' $(SHA256) target/$(SDL).tar.gz | shasum -a 256 -c -
	tar -xzf target/$(SDL).tar.gz -C target

target/build/libSDL3.a: target/$(SDL)/CMakeLists.txt
	cmake -S target/$(SDL) -B target/build -G Ninja -DCMAKE_BUILD_TYPE=Release -DSDL_SHARED=OFF -DSDL_STATIC=ON -DSDL_TEST_LIBRARY=OFF
	cmake --build target/build -j8

$(LIB): native/window.c native/hilen_window.h native/keyboard.h target/build/libSDL3.a
	mkdir -p $(@D)
	$(CC) -std=c23 -O2 -Itarget/$(SDL)/include -c $< -o target/window.o
	/usr/bin/libtool -static -o $@ target/window.o target/build/libSDL3.a
	cp native/hilen_window.h target/$(SDL)/LICENSE.txt $(@D)/

target/test-window: tests/window.c $(LIB)
	$(CC) -std=c23 -Inative -Itarget/$(SDL)/include $< $(LIB) -o $@

check: target/test-window
	SDL_VIDEO_DRIVER=dummy target/test-window
