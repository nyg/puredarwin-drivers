{
  description = "Patches and install scripts for PureDarwin on a MacBook Pro 2016";

  inputs.puredarwin.url = "git+https://github.com/PureDarwin/PureDarwin?shallow=1&submodules=1&rev=d475298d49e98a2bcded2588d2fbe5bfbfacdb0a";

  outputs = { self, puredarwin }:
    let
      system = "x86_64-linux";
      pkgs = puredarwin.inputs.nixpkgs.legacyPackages.${system};

      pd = puredarwin.legacyPackages.${system}.pd.x86_64;

      withScreensaver = neuswc: neuswc.overrideAttrs (old: {
        patches = (old.patches or [ ]) ++ [ ./patches/neuswc-screensaver.patch ];
        patchFlags = [ "-p4" ];
      });
    in
    {
      packages.${system} = {
        kc = puredarwin.legacyPackages.${system}.kc.gpu;
        firmware = pkgs.runCommand "bcm43602-firmware" { } ''
          fw=$out/Library/Firmware/brcm
          mkdir -p $fw
          src=${pkgs.linux-firmware}/lib/firmware/brcm/brcmfmac43602-pcie.bin
          if [ -e "$src.zst" ]; then ${pkgs.zstd}/bin/zstd -dqf "$src.zst" -o $fw/brcmfmac43602-pcie.bin
          elif [ -e "$src.xz" ]; then ${pkgs.xz}/bin/xz -dc "$src.xz" > $fw/brcmfmac43602-pcie.bin
          else cp -L "$src" $fw/brcmfmac43602-pcie.bin
          fi
          cp ${pkgs.linux-firmware.src}/LICENSES/LICENCE.broadcom_bcm43xx* $fw/
        '';
        neuswc = withScreensaver pd.neuswc;
        system = (puredarwin.packages.${system}.image-wayland.override (old: {
          extraPackages = assert builtins.elem pd.neuswcXwayland old.extraPackages;
            map (p: if p == pd.neuswcXwayland then withScreensaver p else p) old.extraPackages;
        })).system;
        default = self.packages.${system}.kc;
      };

      apps.${system}.kvm = puredarwin.apps.${system}.kvm;
    };
}
