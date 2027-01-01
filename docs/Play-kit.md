# AmiPiPlay in new images

The persistent shared profiles build with W4 enabled. The macOS and
Windows image generators install the same files on System. The desktop
shortcut opens SYS:Utilities/AmiPiPlay/AmiPiPlay. The adjacent Emulator
drawer contains puae. Put your own kick34005.A500, kick40063.A600 and
kick40068.A1200 there and select the game folders in the launcher.
No ROM or game is taken from the OS installation folder. Game saves
default to PROGDIR:WHDSaves. Ctrl + F10 requests a return to the desktop.

The source archive, licence and guides live alongside the launcher.
They must stay outside Emulator, whose contents occupy the game's RAM
window. PUAE remains a separate AArch64 executable. See Emulator/README.md
for provenance and the offline source build. Keep the corresponding
runtime sources available for distribution. Review the upstream bundled
WHDLoad boot files and licences before public distribution.

## Staging

Build with the usual external SDK, Mesa archive, FPGA files and toolbox.

    OS4SDK=<sdk> sh scripts/apps.sh
    bash scripts/cm4.sh
    DIRECT_STORAGE=sd sh scripts/cm5.sh
    DIRECT_STORAGE=nvme sh scripts/cm5.sh

Prepare a temporary BASE containing the reviewed release drivers and
diagnostic CM5 COW images, PiNet, PiMon and AmiPiPlay from the Tools-W4
build, and the NVMe build as nvme.gz. Use the actual build output paths.

    python3 scripts/shared-kit.py --base "$BASE" --run "$CM4/sd/AmiPiDirect-2711-run.img" --cow "$CM4/cow/AmiPiDirect-2711-run.img" --mesa build/mesa/gl.tar --cm5 "$CM5/d48/AmiPiDirect.gz" --out "$KIT"
    bash scripts/desktop-kit.sh "$KIT/payload" "$BOOT_CACHE" "$MAC_OUT" mac
    bash scripts/desktop-kit.sh "$KIT/payload" "$BOOT_CACHE" "$WIN_OUT" win

The shared kit checks release/play.json on top of the original payload
and board pins. Both desktop builds consume the same verified payload.
The standalone Tools-W4 ZIP is an application update, not the image kit.
For historical inputs only, select DIRECT_W4=0, CM5_HVS=0 and the
--legacy option of shared-kit.py with the original RC1 binaries.
The old approved RC1 packages and updater catalog remain unchanged.
Diagnostic COW firmware may lack the host. CM4 COW omits Mesa and W4.
Migration works on an image copy and refuses an existing AmiPiPlay
drawer to preserve user data. It does not import ROMs or games.

## CM4 Lite HDMI playback check

The persistent SD and eMMC profiles select d2711.img from release/play.json.
The verified BCM2711 build has SHA-256
e6803f7c44753d1d15bd79a5856ada91a23158b382c9ae2b077f32a41d5a8b49.
Build with `IMG=pistormppc-toolbox:1 bash scripts/cm4.sh`. Compare the
SD output with d2711.img read back from the FAT partition. The diagnostic
COW profile still selects c2711.img.

On a physical CM4 Lite the owner replaced d2711.img on SD and confirmed
smooth HDMI playback in AmiPiPlay after power-on. This was a listening
test. No live register trace was available to identify the exact failure.
The W4 media model checks a boot infoframe with idle MAI, delayed slot
release, refusal of active MAI, audio power restoration and recovery
after an underrun. PUAE generates stereo PCM on ARM. CPU2 feeds HDMI0.
The Amiga's physical Paula and the OS4 AHI mixer are outside this path.
