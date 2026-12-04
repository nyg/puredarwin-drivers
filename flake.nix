{
  description = "Out-of-tree kexts for PureDarwin";

  inputs.puredarwin.url = "git+https://github.com/PureDarwin/PureDarwin?shallow=1&submodules=1&rev=4edd63a20f65ca941233ee7cd4da01fe5e4f0953";

  outputs = { self, puredarwin }:
    let
      system = "x86_64-linux";
      pkgs = puredarwin.inputs.nixpkgs.legacyPackages.${system};

      source = pkgs.runCommand "puredarwin-with-drivers-source" { } ''
        cp -r ${puredarwin} $out
        chmod -R u+w $out

        patch -p1 -d $out < ${./patches/RavynXHCIPort-bar0-in-bridge-window.patch}
        patch -p1 -d $out < ${./patches/RavynXHCIPort-leave-generic-devices-unconfigured.patch}
        patch -p1 -d $out < ${./patches/PDUSBNCM-ntb-layout-and-output-queue.patch}

        cp -r ${./kexts/USBConfigSelect} $out/src/Kernel/Extensions/USBConfigSelect
        echo 'add_subdirectory(USBConfigSelect)' >> $out/src/Kernel/Extensions/CMakeLists.txt
        substituteInPlace $out/nix/lib/kexts.nix --replace-fail \
          '{ name = "PDAuxHello.kext"; dir = "PDAuxHello"; arches = x86; }' \
          '{ name = "PDAuxHello.kext"; dir = "PDAuxHello"; arches = x86; }
          { name = "USBConfigSelect.kext"; dir = "USBConfigSelect"; headers = [ "IOUSBFamily" ]; arches = x86; }'

        substituteInPlace $out/flake.nix --replace-fail \
          'kexts = drmGpuKexts;' \
          'kexts = drmGpuKexts; extraKexts = [ "USBConfigSelect.kext" ];'
      '';

      pd = (import "${source}/flake.nix").outputs {
        self = puredarwin // { outPath = source; };
        inherit (puredarwin.inputs) nixpkgs iig-tools kc-tools xnu-loader corecrypto-src pd-sb-key;
      };
    in
    {
      packages.${system} = {
        kc = pd.legacyPackages.${system}.kc.gpu;
        kc-stock = puredarwin.legacyPackages.${system}.kc.gpu;
        kexts = pd.legacyPackages.${system}.kernel.kexts;
        default = self.packages.${system}.kc;
      };

      apps.${system}.kvm = puredarwin.apps.${system}.kvm;
    };
}
