# Migrate from AmiPi603 0.4.1 to AmiPi Direct

[Polska instrukcja](MIGRACJA.md) · [Release notes](../../CHANGELOG.md)

Use the AmiPi Direct Image Builder on macOS or Windows to convert **a copy of a complete SD or eMMC disk image**. The builder creates a new IMG file. You write that file to a spare device in a separate step.

**Keep the original card or eMMC intact.** Migration replaces the entire FAT boot partition in the copy, including your custom `config.txt` and any extra files. Your original medium is the quickest way back. Physical migration testing is still in progress for 0.1.0.

## Before you start

- Shut down the Amiga and stop any emulator using the image. Save the **entire disk** as an uncompressed `.img` file, including the partition table. Eject or unmount the image on your computer. Keep an independent backup on a different drive.
- Use an APFS or NTFS drive with enough free space for **two more full images plus 512 MiB**. Restoring later needs space for another full image. Avoid FAT32 for these files.
- Download the [Image Builder](https://github.com/itk80/AmiPiDirect/releases/tag/v0.1.0) for your computer. Have a spare target at least as large as the image. Writing an image erases the target.
- Keep your images and backups private. They contain your AmigaOS installation and personal files.

### Supported layout

The migrator expects a standard AmiPi603 0.4.1 Classic Final Edition Update 3 image made with mkcard. It accepts SD and eMMC images only. Do not select a physical device, a single partition, an HDF or an NVMe image.

For custom layouts, check these requirements before proceeding.

| Item | Expected layout |
| --- | --- |
| FAT32 boot partition | Starts at LBA 2048 |
| Amiga partition | One MBR entry of type `0x76` in the second slot, starting at LBA 262144 |
| Size of the `0x76` entry | More than 2 MiB, a whole number of MiB, fewer than 2³¹ sectors. This limit applies to the entry, not the entire card. |
| System volume | Standard DH0 using DOS7. Additional volumes in the same Rigid Disk Block (RDB) keep their positions. |

If the builder rejects the layout, stop. Do not repartition your original disk to make the check pass.

## Create the Direct image

1. Open **AmiPi Direct** and choose **Migrate AmiPi603 image…**. Select your unmounted `.img` file.
2. When asked whether the source is eMMC, choose **Yes** for eMMC or **No** for SD. Give the migration folder a new name, such as `Direct-migration`.
3. Review the volumes and files. Save any custom FAT settings separately. Compare them with the new Direct configuration before reapplying individual settings. Do not copy the old `config.txt` wholesale. Cancel if the preview looks wrong.
4. Confirm the conversion. The builder saves and verifies a full backup before updating the copy. It replaces the boot partition, updates drivers, network configuration and recognised sections of `User-Startup` on DH0, and removes the old AmiPi603 updater from the copy.
5. Wait for the success message. **Only write `direct/candidate.img` to the spare device.** If the operation fails or loses power, do not flash temporary files. Keep the backup and retry from the original image in a new folder.

### Check the result

Keep the entire migration folder together.

| Path | Purpose |
| --- | --- |
| `backup/original.img` and `backup/manifest.json` | Verified pre-migration image and its SHA-256 |
| `plan.json` | FAT files and planned DH0 changes |
| `direct/candidate.img` | New bootable image |
| `direct/transaction.json` | SHA-256 values for the original and the candidate |

From the migration folder, run the command for your computer. Compare the result with the `candidate` value in `direct/transaction.json`. If they differ, stop.

**macOS Terminal**

```sh
shasum -a 256 direct/candidate.img
```

**Windows PowerShell**

```powershell
Get-FileHash .\direct\candidate.img -Algorithm SHA256
```

Write the candidate to the spare device with verification enabled. Double-check the target before writing. Leave the original disconnected. Boot the spare, check Workbench, your preferences, networking and files on Work and DATA if present. Restart and check again before switching over.

## Return to AmiPi603

Save files created since migration separately. Restoring returns the system to its pre-migration state.

1. For the quickest recovery, power off and switch back to the untouched original medium. To reconstruct the original IMG instead, open the builder and choose **Restore backup…**.
2. Select the **parent migration folder** containing `backup/`, such as `Direct-migration`. Choose a new output file, for example `Restored603.img`.
3. Wait for the builder to verify the manifest and restored image. Compare the reported SHA-256 with the original checksum. If verification fails, use your independent backup.
4. Write the verified restored image to spare media. Keep your backups until you have checked your files.

## Optional offline checks

These commands operate on unmounted test images. The first command explicitly accepts replacement of the FAT partition in the copy. Replace `AmiPi-Direct` with the path to the executable and use `emmc` instead of `sd` for eMMC. The examples use a POSIX shell.

```sh
AmiPi-Direct --migrate-copy-accept-fat original.img new-folder sd
AmiPi-Direct --restore-copy new-folder restored.img
cmp original.img restored.img
```

For backup and restore alone, run the following from the source tree with Python 3.11 or later.

```sh
python3 -B tools/migrate/backup.py backup original.img private-backup --medium sd
python3 -B tools/migrate/backup.py restore private-backup recovered.img
cmp original.img recovered.img
```
