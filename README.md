# AmiPi Direct 0.1.0

Run **AmigaOS 4.1 Final Edition Classic** on an Amiga 1200 with a compatible PiStorm32 and a Raspberry Pi. Build your own bootable image on a Mac or Windows PC. One SD/eMMC image contains the firmware for both Raspberry Pi families.

[Download 0.1.0](https://github.com/itk80/AmiPiDirect/releases/tag/v0.1.0) · [Installation](docs/RC2-install.md) · [Migration](tools/migrate/README.md) · [Application guides](tools/mkcard/AmiPiDocs) · [Licences](NOTICE)

## How AmiPi Direct works

**AmigaOS 4.1 boots directly on AmiPi Direct’s own PowerPC 603e engine.** The OS4 kernel runs PowerPC code, so it does not need a 68k emulator to boot. AmiPi Direct does not include or require the Emu68 emulator. Its own just-in-time (JIT) compiler translates PowerPC instructions to ARM64, its MMU implementation handles PowerPC memory translation and protection, and its hardware bridge connects OS4 to the Amiga through PiStorm32.

**Launch WHDLoad games and demos from Workbench with AmiPiPlay.** The built-in PUAE emulator runs directly on a Raspberry Pi ARM core, outside the PowerPC JIT. AmiPiPlay controls the session from AmigaOS 4.1. Press **Ctrl+F10** to return to Workbench without rebooting.

## Downloads

Sign in with a GitHub account that has access to this repository. Choose **one** builder. It includes the firmware, migration tools, drivers, desktop applications and emulator. You can build offline.

| File | When to use it |
| --- | --- |
| [macOS DMG](https://github.com/itk80/AmiPiDirect/releases/download/v0.1.0/AmiPi-Direct-0.1.0-macOS-arm64.dmg) | Apple Silicon Mac |
| [Windows EXE](https://github.com/itk80/AmiPiDirect/releases/download/v0.1.0/AmiPi-Direct-0.1.0-Windows-x64.exe) | 64-bit Windows on Intel or AMD |
| [Tools ZIP](https://github.com/itk80/AmiPiDirect/releases/download/v0.1.0/AmiPiDirect-Tools-0.1.0-W4.zip) | Optional separate AmigaOS utilities. The new image already includes them. |
| [SHA256SUMS](https://github.com/itk80/AmiPiDirect/releases/download/v0.1.0/SHA256SUMS) | Verify the downloaded files before opening them. |

GitHub's automatic source archives are for development. The ready-to-run builders are attached to the release. The macOS application has a local ad hoc signature and is not notarized. The Windows application is unsigned.

## What's included in 0.1.0

- Picasso96 RTG, Composite, Warp3D and Mesa on ARM. Connect the monitor to Raspberry Pi HDMI. The AGA output can show a static startup message.
- SD/eMMC storage, Ethernet, supported Wi-Fi, USB input, HDMI audio and a dedicated CM5 NVMe profile.
- **AmiPi Apps** on Workbench, including PiMon, PiNet, AmiPiHDD, DirectUpdate and AmiPiPlay. Open **AmiPiDocs** for short English guides.

## Requirements

[Buy AmigaOS 4.1 Final Edition for Classic from Hyperion Entertainment](https://www.hyperion-entertainment.com/index.php/where-to-buy/direct-downloads/174-amigaos-41-final-edition-for-classic). AmigaOS is sold separately. You only need classic Kickstart ROM files for AmiPiPlay games and demos. OS4 boots without them.

Use a compatible PiStorm32 board or carrier, **at least 2 GB of Raspberry Pi RAM**, a spare card or module, an HDMI display, a mouse and a keyboard. For a fresh install supply the Classic FE ISO and the original Update 1, 2 and 3 LHA archives. Keep your installation files, keys and generated images private.

| Hardware | Choose in Image Builder | Media |
| --- | --- | --- |
| Pi 4B or Pi 5B | SD / eMMC | microSD in the Pi |
| CM4 Lite or CM5 Lite | SD / eMMC | SD in the carrier |
| CM4 or CM5 with eMMC | SD / eMMC | Expose eMMC as a drive using a suitable programmer |
| CM5 with compatible PCIe storage | NVMe | Dedicated blank NVMe drive with 512-byte logical sectors |

## Installation

1. Download the builder and compare its SHA-256 with the release list. Use `shasum -a 256 FILE` on macOS or `Get-FileHash FILE -Algorithm SHA256` in PowerShell.
2. Open **AmiPi Direct**. Click **Choose folder** and select the folder with the ISO and three updates. Check all four paths. Use **Browse** for any missing file.
3. Choose **SD / eMMC** for a shared image. Open **Partitions** to choose one to eight volumes. The suggested System size is adjustable. The builder reserves the boot area and RDB.
4. To keep the image small, choose at least two volumes, **Compact IMG** and **Use all remaining space for the last data volume**. This optional [first-boot feature](docs/FirstBoot.md) formats space beyond the image. Only use it on a dedicated target. Leave diagnostic COW off to keep writes.
5. Choose a new IMG file on APFS or NTFS. Allow room for two image files plus 2 GiB. Click **Build image** and wait for completion.
6. **Writing an image replaces the contents of the destination.** Back up the entire target. Use an image writer with verification and double-check the selected drive. Decline any prompt to format Amiga partitions.
7. With power off, install the media. Disconnect Ethernet for the first boot if network boot takes precedence. Check the version on HDMI. Wait for Workbench, verify the volumes and test a small file on Work after restart.

## Moving from AmiPi603 0.4.1

Keep the original card untouched. Make a full image of the unmounted SD or eMMC and a separate verified backup. Select **Migrate AmiPi603 image**, confirm the media type and review the plan. Migration replaces the FAT partition in the copy, including custom boot settings. Write `direct/candidate.img` to a spare device. Verify Work, DATA and your preferences before switching. **Restore backup** reconstructs the original image, so save later changes separately. See the [migration guide](tools/migrate/README.md) for supported layouts.

## First use

- In **PiNet**, connect Ethernet or scan for a WPA2 network on supported hardware. Check the assigned address in AmigaShell with `ShowNetStatus`.
- In **AmiPiPlay**, close any Mesa application, open **Kickstarts** and choose your own ROM files. Add a game drawer and rescan. Press **Ctrl+F10** to return to Workbench. See the [player guide](tools/mkcard/AmiPiDocs/AmiPiPlay.readme).
- Start **amigentd** only for remote assistance on a trusted local network. Do not expose port 6801 to the Internet.

## Updating

Keep a full backup. [DirectUpdate](tools/mkcard/AmiPiDocs/DirectUpdate.readme) supports individual signed packages and separate firmware trials. Package verification requires AmiSSL 5.25 or newer. The online client cannot fetch private GitHub assets anonymously. This release is the installation baseline. Use a matching signed package when one is available. Do not import a Tools ZIP as an update.

Firmware trials require compatible bootloader support. Test before committing. A frozen board may need a manual reset to return to the previous firmware. After commit, recovery is manual.

## Status and known limitations

- Board-specific testing is ongoing. The complete 0.1.0 image has not passed physical acceptance on all combinations. Keep a working fallback card.
- USB mass storage is read-only. Diagnostic COW discards writes on restart and disables Mesa on Pi 4 / CM4.
- The CM5 secondary DATA feature accepts a specific existing N6 layout. Never format an unrecognised disk. Secondary N6 access on CM4 is read-only.
- AmiPiPlay and Mesa share resources. Exit one before opening the other. Games, demos and Kickstart ROMs are supplied by the user.

## Credits and licence

Thanks to Michał Schulz and Emu68 contributors, the PiStorm team, AROS, the Mesa and libretro-uae communities, Amigent contributors and dcutugno for the SCSI READ(6)/WRITE(6) work. See [NOTICE](NOTICE) for attribution and corresponding sources.

Project source is [MPL 2.0](LICENSE) unless marked otherwise. PUAE is a separate [GPLv2 program](Emulator/COPYING) with [source and build instructions](Emulator/README.md). Third-party software and firmware retain their own terms. AmigaOS, Kickstart and third-party games are not part of the release.
