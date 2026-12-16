# TODO

## Show the work to PureDarwin

~~Show the keyboard, trackpad and Ethernet work on PureDarwin's Discord first, and ask whether they want it upstream. If they do, move the kexts into `src/Kernel/Extensions/` with entries in `nix/lib/kexts.nix`, instead of the flake copying them in and patching at build time, and send it in pieces small enough to review.~~ Done: the keyboard, trackpad and Ethernet work is in PureDarwin 2026.12.

## Trackpad polish

After HiDPI and GPU support, so the result can be judged on a usable desktop:

- pointer acceleration
- horizontal two-finger scroll
- momentum scrolling
- sleep and resume: bring the topcase back up and switch the trackpad to multitouch again after wake
- keep the keyboard backlight level across boots (it starts at 50 % each boot)

## Touch Bar

The clean way to get Esc and the function keys back under PureDarwin. The Touch Bar sits behind the T1 chip on USB, a separate and large project. The known drivers for it are GPL, so this one has to be written from scratch, from BSD or MIT sources and from what the hardware shows.
