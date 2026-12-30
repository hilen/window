SDL = SDL3-3.4.18
SHA256 = 9c75cf16330322c217dedd2e0609f1124f1b54b8633e763467b4684d0f4334a3
LIB = target/package/libhilen_window.a
PUBLIC_HEADERS = native/hilen_window.h native/hilen_window_shortcuts.h
SYSTEM = $(shell uname -s)
ifeq ($(SYSTEM),Linux)
HEADERS = native/hilen_window_linux.h
LDLIBS += -ldl -pthread -lm
endif
ifeq ($(SYSTEM),Darwin)
MACOS_OBJECTS = target/macos_shortcuts.o target/macos_cover.o
endif

.PHONY: package check
package: $(LIB)

target/$(SDL)/CMakeLists.txt:
	mkdir -p target
	curl -fsSL -o target/$(SDL).tar.gz https://github.com/libsdl-org/SDL/releases/download/release-3.4.18/$(SDL).tar.gz
	printf '%s  %s\n' $(SHA256) target/$(SDL).tar.gz | shasum -a 256 -c -
	tar -xzf target/$(SDL).tar.gz -C target

target/build/libSDL3.a: target/$(SDL)/CMakeLists.txt
	cmake -S target/$(SDL) -B target/build -G Ninja -DCMAKE_BUILD_TYPE=Release -DSDL_SHARED=OFF -DSDL_STATIC=ON -DSDL_TEST_LIBRARY=OFF
	cmake --build target/build -j8

target/macos_shortcuts.o: native/macos_shortcuts.m native/hilen_window_shortcuts.h
	mkdir -p $(@D)
	$(CC) $(CFLAGS) -fobjc-arc -c $< -o $@

target/macos_cover.o: native/macos_cover.m
	mkdir -p $(@D)
	$(CC) $(CFLAGS) -fobjc-arc -c $< -o $@

target/macos-shortcuts-test: tests/macos_shortcuts.m target/macos_shortcuts.o
	$(CC) $(CFLAGS) -fobjc-arc -Inative $^ -framework AppKit -o $@

$(LIB): native/window.c $(PUBLIC_HEADERS) native/keyboard.h $(HEADERS) target/build/libSDL3.a $(MACOS_OBJECTS)
	mkdir -p $(@D)
	$(CC) -std=c23 -O2 -Itarget/$(SDL)/include -c $< -o target/window.o
ifneq ($(SYSTEM),Darwin)
	cp target/build/libSDL3.a $@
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
	cmake -S target/$(SDL) -B target/build-$(IOS_TARGET) -G Ninja -DCMAKE_SYSTEM_NAME=iOS -DCMAKE_OSX_SYSROOT=$(IOS_SDK) -DCMAKE_OSX_ARCHITECTURES=arm64 -DCMAKE_OSX_DEPLOYMENT_TARGET=16.0 -DCMAKE_BUILD_TYPE=Release -DSDL_SHARED=OFF -DSDL_STATIC=ON -DSDL_TEST_LIBRARY=OFF -DSDL_CAMERA=OFF -DSDL_HIDAPI=OFF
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
