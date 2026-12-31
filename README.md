<p align="center">
  <img src="assets/idroid-logo.svg" alt="OmniPad" width="96" height="96">
</p>

<h1 align="center">OmniPad</h1>

<p align="center">
  Run iPadOS natively on Android, inside an ordinary app.<br>
  No flashing. No root. No CPU emulation.
</p>

<p align="center">
  <a href="https://github.com/yhz0826/omnipad/releases/latest">Download APK</a> ·
  <a href="KNOWN-ISSUES.md">Known Issues</a>
</p>

---

OmniPad runs an unmodified iPadOS system on Android — up to the Home Screen and apps — natively
on your Android device's arm64 CPU, inside an ordinary app, without root or flashing. There is no CPU
emulation and no hypervisor: a small program, `ikernel`, stands in for Apple's XNU kernel.

> **Work in progress.** Expect rough edges and missing features. OmniPad contains no Apple
> software: the app downloads the firmware directly from Apple's servers onto your device.

## Supported system

| System | Device | Status | Download | Free storage |
| --- | --- | --- | --- | --- |
| **iPadOS 27.2.1** | iPad mini (6th generation) | Supported | 10.5 GB | 50 GB |

## What it can do

- **Ordinary app, no flashing or root.** Your Android system and data stay untouched.
  Switching away keeps iPadOS running in the background; force-stopping or uninstalling the app
  shuts it down cleanly.
- **Native speed.** iPadOS code runs directly on your Android CPU with no instruction
  translation. After initial setup, iPadOS boots to the Home Screen in under a minute.
- **Hardware-accelerated graphics (up to 120 FPS).** Metal runs on your Android GPU via
  Vulkan at up to your screen's refresh rate. Devices without a supported GPU are not
  supported; CPU rendering can be chosen there, and is slow.
- **Full-screen touch, gestures, keys, and sound.** Displays edge-to-edge around camera
  cutouts, supports iPadOS edge swipes (Home, Control Center) and Android volume keys, and
  plays iPadOS audio through your speaker.
- **Internet access.** iPadOS apps share your Android device's outbound network connection,
  while internal listening services stay confined to loopback.
- **Install `.ipa` apps.** Share an `.ipa` file to OmniPad or open it with *"Install in
  iPadOS"* to install unencrypted builds onto the Home Screen. (App Store downloads are
  encrypted and will not run.) The same installer accepts IPA-format `.tipa` files.

## Rendering updates from iDroid 0.13

OmniPad keeps the iDroid v0.12.0 code base and merges selected rendering and GPU
improvements from iDroid 0.13.0 into it (see release `v0.12.2-render`):

- Shared-memory GPU RPC ring, ordered channel, one-way calls, shared buffer pool with
  dma-buf hand-off and pool write-watch (kernel + host).
- Display colour matrix pipeline (`bakedColor`, atomic `applyWithColor` /
  `commitNativeTx`) and companion display support in the display link.
- iDroid 0.13 GPU host, reims-vgpu library and Metal bundle (Mali r49p1 tile-image
  fix, AFBC / shared-heap workarounds), fixing black widgets and overlays.
- GPU host started with `--home-cores --adaptive-phase --rcv-spin 200`.

## Based on

OmniPad is a fork of [iDroid](https://github.com/tiann/iDroid) v0.12.0, licensed under the
[GNU General Public License, version 3 or later](LICENSE). Selected rendering/GPU updates
from iDroid v0.13.0 (GPL-3.0-or-later) are merged in.

The trademark requirements from iDroid's TRADEMARKS.md are satisfied:
- Different app name (OmniPad), package name (`dev.omnipad.panel`), icon, and boot picture
- No use of the iDroid name or picture

## Building

See [docs/building.md](docs/building.md) for instructions on building from source.

## License

OmniPad is free software: you can redistribute it and/or modify it under the terms of the
GNU General Public License as published by the Free Software Foundation, either version 3
of the License, or (at your option) any later version.

iPadOS and iPad are trademarks of Apple Inc.; Android is a trademark of Google LLC. OmniPad
is not affiliated with or endorsed by Apple or Google.
