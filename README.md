# Window

Use `window.open` to create a window. Keep the returned owner alive while
polling events or drawing to a surface. Logical size, pixel size, scale and
safe insets can change independently. Read them again after a resize.

The [public interface](export.hl) travels in the portable Hilen archive.
The Hilen runtime supplies the Windows and Android implementations.
Android controls the window size and does not support desktop cover windows.

Run `make package` for macOS or Linux. For the iOS simulator use
`make package-ios-simulator`. These targets build a static window archive
with SDL. Linux uses X11 and Wayland. The default Linux build uses
[Nix](https://nixos.org/) and [display.nix](native/display.nix) to build
the display libraries. Set `STATIC_DIR` to use prepared static archives.

Run `make check` for the event tests on a simulated display. The
[iPhone test](tests/iphone/scene.m) exercises Metal presentation, rotation,
input and cleanup. The [touch test](tests/touch/main.hl) expects a tap
followed by a press and release of the A key.

The [input interface](input.hl) handles window events, pointer state,
keyboard input, previews and display sleep requests. The [service test](tests/services/input.hl)
checks event handling and window titles on a hidden window.
