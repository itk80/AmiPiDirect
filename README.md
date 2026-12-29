# AmiPi Direct

**[Download the CM5 image builder](https://github.com/itk80/AmiPiDirect/releases/download/v0.1.0-dev.2/AmiPiDirect-0.1.0-dev.2-CM5.zip)** · [Checksums and source packages](https://github.com/itk80/AmiPiDirect/releases/tag/v0.1.0-dev.2)

AmiPi Direct boots AmigaOS 4.1 Final Edition Classic on an Amiga 1200 with a PiStorm32-compatible setup. This preview targets **Compute Module 5 with at least 2 GB RAM**. The project includes a PPC translator, storage, graphics, USB and Ethernet drivers.

**Development preview 0.1.0-dev.2.** **Writes persist by default.** Choose the correct drive and keep a separate verified backup. Writes are checked by reading the data back. A failed or uncertain write disables further writes for that session. Sudden power loss during a write can still damage a filesystem.

| Target | Storage requirements | Restart checks |
|---|---|---|
| eMMC | CM5, block addressed | Physical CM5 via TFTP on an existing installation |
| SD | CM5 Lite with wired SD slot and block-addressed SDHC/SDXC | File-backed ARM tests only |
| NVMe | CM5 external PCIe, namespace 1 with 512-byte logical sectors, dedicated new image | QEMU NVMe restart. Existing N8 clone tested separately on hardware |

The installer creates a **4 GiB Amiga partition**, regardless of drive size. Leave the rest unallocated. The NVMe firmware requires the Direct image marker and never falls back to another system drive. Do not replace the firmware of an existing N8 clone with this NVMe image. CM4 is outside this preview. Booting directly from a freshly flashed target has not been verified on hardware.

## Diagnostic mode

Select **Diagnostics only** or pass `--cow` to redirect writes to an 8 MiB RAM overlay. Changes disappear at restart. Writes fail if it fills up. Both firmware files are on FAT. To change mode while powered off, select `kernel=cow.gz` for diagnostics or `kernel=direct.gz` for persistent storage under [cm5] in config.txt. With TFTP, the server configuration controls the selection instead.

## Make your own image

1. Download the **CM5.zip** asset above. GitHub's automatic source archives omit prebuilt drivers. Compare the ZIP's SHA-256 with SHA256SUMS before extracting it. Use `shasum -a 256` on macOS, `sha256sum` on Linux or `Get-FileHash` in PowerShell.
2. Install Python 3.11 or 3.12 with pip, venv and Tk. Allow 16 GiB free space on a filesystem that accepts files larger than 4 GiB. Keep an internet connection for Python packages and verified Raspberry Pi downloads.
3. Extract the whole ZIP. Open `tools/mkcard`. On Windows run `Build.cmd`. On macOS or Linux run `sh Build.command` in a terminal in that folder. The launcher creates a local virtual environment.
4. Choose your legally obtained **AmigaOS 4.1 Final Edition Classic** installation ISO (tested with 53.71) and the original Update 1, 2 and 3 LHA archives. Choose eMMC, SD or NVMe. Select a new file ending in `.img` and click **Build image**. No separate Kickstart ROM is required by this builder.
5. The builder writes a file only. It never flashes a device. The result contains licensed system files. **Do not share it.** If testing, use a separate imager with verification and double-check the target before writing. Flashing erases the selected drive.

The image contains a FAT32 boot partition with Direct firmware, a type 0x76 Amiga partition with System and Work volumes, RTG, Warp3D, MiniGL, DirectInit, SoftComposite, PiMon and PiNet. The AmiPi603 updater is excluded.

## Command line

From the extracted tools/mkcard directory on macOS or Linux, run

```sh
python3 -m venv .venv
.venv/bin/python -m pip install -r requirements.txt
.venv/bin/python mkcard.py --storage emmc --iso /path/ClassicInstallCD-53.71.iso \
  --update /path/Update1.lha --update /path/Update2.lha \
  --update /path/Update3.lha --output /path/Direct.img
```

Replace `emmc` with `sd` or `nvme` for those targets. On Windows use `py -3 -m venv .venv` and `.venv\Scripts\python.exe`. For offline reuse, first run `firmware_fetch.py --cache-dir boot-cache` with that Python interpreter while online. Add `--offline --firmware-dir boot-cache` to the image command later. An unexpected kernel, missing payload, checksum mismatch or existing output file stops the build.

## Rebuilding from the tagged source

Only developers need the following steps. Use Docker on ARM64, Python 3.11+ and the [Mesa 26.3.3 archive](https://archive.mesa3d.org/mesa-26.3.3.tar.xz) under sources/. The build checks scripts/mesa/mesa.sha256. Current distribution packages may differ from those in the preview.

```sh
sh scripts/toolbox.sh build-image
sh scripts/mesa.sh build-image
sh scripts/mesa.sh
PS32_GZ="$PWD/firmware/firmware_ps32_bcm2712.bin.gz" sh scripts/cm5.sh
python3 -B -m unittest discover -s tests/mkcard
```

The default is the combined SD/eMMC writer. Set `DIRECT_STORAGE=nvme`, `sd-cow` or `nvme-cow` for other builds. The CM5 script prints the verified firmware path. Guest builds require your own OS4 SDK with newlib 53.87 and MiniGL 2.24 headers plus the P96 boardinfo.h directory. Set OS4SDK and P96 to absolute paths and run `sh scripts/guest-drivers.sh`. To compile PiNet and PiMon, run

```sh
mkdir -p build/tools
docker run --rm --network none -v "$OS4SDK:/sdk:ro" -v "$PWD/Apps:/apps:ro" \
  -v "$PWD/harness:/h:ro" -v "$PWD/build-tools.sh:/build.sh:ro" \
  -v "$PWD/build/tools:/out" -w /out amipidirect-toolbox:1 sh /build.sh
```

See [NOTICE](NOTICE) and [LICENSE](LICENSE) for provenance and license terms. Never commit your SDK, ISO, updates or generated disk image.

Use the firmware only on trusted networks. Treat the diagnostic console as unauthenticated. Parts of this project were developed with the help of AI coding assistants.
