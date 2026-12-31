{ pkgs ? import <nixpkgs> {} }:
let
  static = pkg: pkg.overrideAttrs (old: {
    dontDisableStatic = true;
    configureFlags = (old.configureFlags or []) ++ [ "--enable-static" ];
    mesonFlags = (old.mesonFlags or []) ++ [ "-Ddefault_library=both" ];
    doCheck = false;
    doInstallCheck = false;
  });
  x11 = pkgs.libx11.overrideAttrs (old: {
    configureFlags = (old.configureFlags or []) ++ [
      "--disable-loadable-xcursor"
      "--disable-loadable-i18n"
    ];
  });
in map static (with pkgs; [
  x11 libxcb libxau libxdmcp libxext libxrandr libxrender libxcursor libxfixes libxi
  libffi (wayland.override { withDocumentation = false; withTests = false; }) libxkbcommon
])
