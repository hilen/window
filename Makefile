.DEFAULT_GOAL = package
BUILD_TYPE ?= Release
SDL = SDL3-3.4.18
SHA256 = 9c75cf16330322c217dedd2e0609f1124f1b54b8633e763467b4684d0f4334a3
STATIC_SDL = -DSDL_SHARED=OFF -DSDL_STATIC=ON -DSDL_TEST_LIBRARY=OFF \
    -DHAVE_POSIX_SPAWN=OFF -DHAVE_DLOPEN_IN_LIBC=OFF -DHAVE_DLOPEN_IN_LIBDL=OFF -DHAVE_PTHREAD_SETNAME_NP=OFF -DSDL_VULKAN=OFF \
    -DSDL_OPENGL=OFF -DSDL_OPENGLES=OFF -DSDL_GPU=OFF -DSDL_CAMERA=OFF -DSDL_HIDAPI=OFF
LIB = target/package/libhilen_window.a
PUBLIC_HEADERS = native/input.h native/hilen_window.h native/hilen_window_shortcuts.h
SYSTEM = $(shell uname -s)
ifeq ($(SYSTEM),Linux)
HEADERS = native/hilen_window_linux.h
STATIC_SDL += -DCMAKE_LIBRARY_PATH=$(abspath $(STATIC_DIR)) -DSDL_TRAY=OFF -DSDL_DIALOG=OFF -DSDL_X11_SHARED=OFF -DSDL_WAYLAND_SHARED=OFF -DSDL_WAYLAND_LIBDECOR=OFF \
    -DSDL_ALSA=OFF -DSDL_PIPEWIRE=OFF -DSDL_PULSEAUDIO=OFF -DSDL_JACK=OFF -DSDL_KMSDRM=OFF \
    -DSDL_DBUS=OFF -DSDL_IBUS=OFF -DSDL_UDEV=OFF -DSDL_X11_XSCRNSAVER=OFF -DSDL_X11_XTEST=OFF -DSDL_X11_XSYNC=OFF
ifndef STATIC_DIR
STATIC_DIR = target/static
target/static/.ready: native/display.nix
	mkdir -p target/static
	nix-build --no-out-link $< > target/display.paths
	while read -r dir; do cp -f "$$dir"/lib/*.a target/static/ || exit 1; done < target/display.paths
	touch $@

target/static/lib%.a: target/static/.ready
	test -f $@
endif
DISPLAY_LIBS = X11 Xext Xrandr Xrender Xcursor Xfixes Xi xcb Xau Xdmcp wayland-client wayland-cursor wayland-egl xkbcommon ffi
DISPLAY_ARCHIVES = $(addprefix $(STATIC_DIR)/lib,$(addsuffix .a,$(DISPLAY_LIBS)))
LDLIBS += -pthread -lm
endif
ifeq ($(SYSTEM),Darwin)
MACOS_OBJECTS = target/preview.o target/events.o target/power.o target/macos_scroll.o target/macos_links.o target/macos_shortcuts.o target/macos_cover.o
endif

.PHONY: package check
package: $(LIB)

target/$(SDL)/CMakeLists.txt:
	mkdir -p target
	curl -fsSL -o target/$(SDL).tar.gz https://github.com/libsdl-org/SDL/releases/download/release-3.4.18/$(SDL).tar.gz
	printf '%s  %s\n' $(SHA256) target/$(SDL).tar.gz | shasum -a 256 -c -
	tar -xzf target/$(SDL).tar.gz -C target

target/build/libSDL3.a: target/$(SDL)/CMakeLists.txt Makefile $(DISPLAY_ARCHIVES)
ifeq ($(SYSTEM),Linux)
	sed -i "s@    SDL_Gtk_Quit();@    /* Hilen disables the GTK tray and libdecor. */@" target/$(SDL)/src/SDL.c
endif
	cmake -S target/$(SDL) -B target/build -G Ninja -DCMAKE_BUILD_TYPE=$(BUILD_TYPE) $(STATIC_SDL)
	cmake --build target/build -j8

target/macos_shortcuts.o: native/macos_shortcuts.m native/hilen_window_shortcuts.h
	mkdir -p $(@D)
	$(CC) $(CFLAGS) -fobjc-arc -c $< -o $@

target/macos_cover.o: native/macos_cover.m
	mkdir -p $(@D)
	$(CC) $(CFLAGS) -fobjc-arc -c $< -o $@

target/macos-shortcuts-test: tests/macos_shortcuts.m target/macos_shortcuts.o
	$(CC) $(CFLAGS) -fobjc-arc -Inative $^ -framework AppKit -o $@

$(LIB): native/window.c $(DISPLAY_ARCHIVES) $(PUBLIC_HEADERS) native/keyboard.h $(HEADERS) target/build/libSDL3.a $(MACOS_OBJECTS)
	mkdir -p $(@D)
	$(CC) -std=c23 -O2 -Itarget/$(SDL)/include -c $< -o target/window.o
ifneq ($(SYSTEM),Darwin)
	printf "%s\n" "create $@" $(foreach lib,target/build/libSDL3.a $(DISPLAY_ARCHIVES),"addlib $(lib)") "save" "end" | $(AR) -M
	$(AR) d $@ SDL_gtk.c.o
	$(AR) rcs $@ target/window.o
else
	/usr/bin/libtool -static -o $@ target/window.o $(MACOS_OBJECTS) target/build/libSDL3.a
endif
	cp $(PUBLIC_HEADERS) $(HEADERS) target/$(SDL)/LICENSE.txt $(@D)/

target/test-window: tests/window.c $(LIB)
	$(CC) -std=c23 -Inative -Itarget/$(SDL)/include $< $(LIB) $(LDLIBS) -o $@

check: target/test-window
	SDL_VIDEO_DRIVER=dummy target/test-window

IOS_TARGET ?= ios
ifeq ($(IOS_TARGET),ios-simulator)
IOS_SDK = iphonesimulator
IOS_SUFFIX = -simulator
else
IOS_SDK = iphoneos
endif
IOS_CC = xcrun --sdk $(IOS_SDK) clang -target arm64-apple-ios16.0$(IOS_SUFFIX) -fblocks -std=c23 -O2 -Itarget/$(SDL)/include
IOS_SDL = target/build-$(IOS_TARGET)/libSDL3.a

target/$(IOS_TARGET)/window.o: native/window.c $(PUBLIC_HEADERS) native/keyboard.h target/$(SDL)/CMakeLists.txt
	mkdir -p $(@D)
	$(IOS_CC) -c $< -o $@

target/$(IOS_TARGET)/ios.o: native/ios.m target/$(SDL)/CMakeLists.txt
	mkdir -p $(@D)
	$(IOS_CC) -fobjc-arc -c $< -o $@

$(IOS_SDL): target/$(SDL)/CMakeLists.txt Makefile
	cmake -S target/$(SDL) -B target/build-$(IOS_TARGET) -G Ninja -DCMAKE_SYSTEM_NAME=iOS -DCMAKE_OSX_SYSROOT=$(IOS_SDK) -DCMAKE_OSX_ARCHITECTURES=arm64 -DCMAKE_OSX_DEPLOYMENT_TARGET=16.0 -DCMAKE_BUILD_TYPE=$(BUILD_TYPE) $(STATIC_SDL)
	cmake --build target/build-$(IOS_TARGET) -j8

.PHONY: package-ios package-ios-simulator
package-ios-simulator:
	$(MAKE) package-ios IOS_TARGET=ios-simulator

package-ios: target/$(IOS_TARGET)/libhilen_window.a

target/$(IOS_TARGET)/libhilen_window.a: target/$(IOS_TARGET)/window.o target/$(IOS_TARGET)/ios.o $(IOS_SDL)
	/usr/bin/libtool -static -o $@ $^
	cp $(PUBLIC_HEADERS) target/$(SDL)/LICENSE.txt $(@D)/

.PHONY: iphone-test
iphone-test: package-ios
	mkdir -p target/$(IOS_TARGET)/WindowTest.app
	cp tests/iphone/Info.plist target/$(IOS_TARGET)/WindowTest.app/
	$(IOS_CC) -fobjc-arc -Inative tests/iphone/scene.m target/$(IOS_TARGET)/libhilen_window.a -framework UIKit -framework Foundation -o target/$(IOS_TARGET)/WindowTest.app/program
ifeq ($(IOS_TARGET),ios-simulator)
	codesign --force --sign - target/$(IOS_TARGET)/WindowTest.app
endif

target/events.o: native/events.c native/input.h native/macos_scroll.h target/$(SDL)/CMakeLists.txt
	$(CC) $(CFLAGS) -std=c23 -Itarget/$(SDL)/include -c $< -o $@

target/power.o: native/power.c native/input.h
	mkdir -p $(@D)
	$(CC) $(CFLAGS) -std=c23 -c $< -o $@

target/macos_scroll.o target/macos_links.o: target/%.o: native/%.m native/macos_scroll.h
	mkdir -p $(@D)
	$(CC) $(CFLAGS) -fobjc-arc -c $< -o $@

target/preview.o: native/preview.c native/input.h native/keyboard.h target/$(SDL)/CMakeLists.txt
	$(CC) $(CFLAGS) -std=c23 -Itarget/$(SDL)/include -c $< -o $@
