{
  description = "Out-of-tree kexts for PureDarwin";

  inputs.puredarwin.url = "git+https://github.com/PureDarwin/PureDarwin?shallow=1&submodules=1&rev=9db4ab6855204b968c615802a62cdc091ec495a9";

  outputs = { self, puredarwin }:
    let
      system = "x86_64-linux";
      pkgs = puredarwin.inputs.nixpkgs.legacyPackages.${system};

      ownKexts = [ "BroadcomFullMAC" ];

      source = pkgs.runCommand "puredarwin-with-drivers-source" { } ''
        cp -r ${puredarwin} $out
        chmod -R u+w $out

        for kext in ${toString ownKexts}; do
          cp -r ${./kexts}/$kext $out/src/Kernel/Extensions/Wireless/
          echo "add_subdirectory(Wireless/$kext)" >> $out/src/Kernel/Extensions/CMakeLists.txt
        done
        substituteInPlace $out/nix/lib/kext-groups.nix --replace-fail \
          '  IO80211Family = "Wireless";' \
          '  IO80211Family = "Wireless";
          BroadcomFullMAC = "Wireless";'
        substituteInPlace $out/nix/lib/kexts.nix --replace-fail \
          '  { name = "PDAuxHello.kext"; dir = "PDAuxHello"; arches = x86; }' \
          '  { name = "PDAuxHello.kext"; dir = "PDAuxHello"; arches = x86; }
          { name = "BroadcomFullMAC.kext"; dir = "BroadcomFullMAC"; headers = [ "IO80211Family" "IOPCIFamily" ]; arches = x86; }'
      '';

      pdStock = puredarwin.legacyPackages.${system}.pd.x86_64;

      pd = (import "${source}/flake.nix").outputs {
        self = puredarwin // { outPath = source; };
        inherit (puredarwin.inputs) nixpkgs iig-tools kc-tools xnu-loader corecrypto-src pd-sb-key;
      };
    in
    {
      packages.${system} = {
        kc = pd.legacyPackages.${system}.kc.gpu.override (old: {
          extraKexts = (old.extraKexts or [ ]) ++ map (kext: "${kext}.kext") ownKexts;
        });
        kc-stock = puredarwin.legacyPackages.${system}.kc.gpu;
        kexts = pd.legacyPackages.${system}.kernel.kexts;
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
        neuswc = pdStock.neuswc.overrideAttrs (old: {
          patches = (old.patches or [ ]) ++ [ ./patches/neuswc-screensaver.patch ];
          patchFlags = [ "-p4" ];
        });
        default = self.packages.${system}.kc;
      };

      apps.${system}.kvm = puredarwin.apps.${system}.kvm;
    };
}
