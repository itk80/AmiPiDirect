# AmiPi Direct changelog

[Downloads](https://github.com/itk80/AmiPiDirect/releases) · [Migration from AmiPi603](tools/migrate/README.md)

## Unreleased

### Documentation

- Added an English migration and recovery guide. The [Polish guide](tools/migrate/MIGRACJA.md) remains available.
- Clarified how the PowerPC engine and ARM-native WHDLoad emulator work. Added a link to buy AmigaOS 4.1 Final Edition for Classic.

## [0.1.0](https://github.com/itk80/AmiPiDirect/releases/tag/v0.1.0) — 2027-01-01

First public release of AmiPi Direct. If you already use AmiPi603 0.4.1, follow the [migration guide](tools/migrate/README.md) before changing your boot media.

### Installation and storage

- Build an offline image on Apple Silicon macOS or Windows x64 using your own Classic FE ISO and Updates 1–3. One SD/eMMC image covers Pi 4B, CM4, Pi 5B and CM5 with at least 2 GB of RAM.
- Choose partition names and sizes, or let the last volume expand on first boot. A separate NVMe profile is available for compatible CM5 setups.
- Migrate a full AmiPi603 SD or eMMC image with a verified backup and restore option. Disk writes persist by default. Diagnostic copy-on-write mode discards changes on restart.

### Firmware and games

- Boot AmigaOS 4.1 with the Direct PowerPC 603e engine, PPC-to-ARM64 JIT and MMU. The Emu68 emulator is no longer required.
- Use Picasso96, Composite, Warp3D, Mesa on ARM and HDMI audio. Connect USB input devices and use Ethernet or supported Wi-Fi.
- Launch WHDLoad games and demos from Workbench through AmiPiPlay. PUAE runs directly on ARM. Press **Ctrl+F10** to return to Workbench. Supply your own games and classic Kickstart ROMs.

### Workbench tools

- Open **AmiPi Apps** for PiMon, PiNet, AmiPiHDD, DirectUpdate and AmiPiPlay. See **AmiPiDocs** for the [English guides](tools/mkcard/AmiPiDocs).
- DirectUpdate supports individual signed packages and firmware trials. Package verification requires AmiSSL 5.25 or newer.

### Known limitations at release

- USB storage is read-only. Close Mesa applications before starting AmiPiPlay. Diagnostic copy-on-write disables Mesa on Pi 4 and CM4.
- The macOS app has an ad hoc signature and is not notarised. The Windows executable is unsigned.
- Native Windows testing, physical migration, firmware rollback and full hardware coverage are still in progress. Keep a working fallback card.
