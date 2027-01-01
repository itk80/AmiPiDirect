# Compact images and first boot (APF1, experimental)

Use a dedicated SD card, eMMC or a dedicated supported CM5 NVMe target.
Flash the entire image. Back up the entire target first. The installation
claims space beyond the image and does a quick format. Old data in that
space may be overwritten. Quick format does not securely erase old data.
Do not use this option to expand or migrate a disk in place.

1. In Partitions choose at least two volumes, set System and name the data volumes.
2. Select **Compact IMG — create data volumes on first boot**. For fixed
   sizes enter whole MiB for each data volume. For a variable last volume
   also select **Use all remaining space for the last data volume**.
   The last size field becomes inactive. The capacity field is an estimate.
   Leave it blank if unknown. The firmware uses the physical sector count.
3. Disable Diagnostic COW. Build, flash and verify. Keep the matching boot
   firmware. Do not mix in older FAT files or use a different TFTP kernel.
4. Keep power connected. The firmware prepares data partitions before OS4
   starts. On interruption retry on the same drive, without editing the disk.
   If the Raspberry Pi itself can no longer read the boot partition after
   a power cut, the firmware cannot run. Reflash only the dedicated test
   target before first use. Once the disk contains user files, preserve a
   full backup before any repair. Do not reflash a live installation.
5. Check every volume, write a small test file, restart and verify the file.
   Use the full image mode for a single System volume, offline inspection
   of all formatted volumes, or a fresh diagnostic COW boot.

The IMG is 128 MiB of boot area (126 MiB FAT32), 2 MiB of RDB and the full
chosen System size. System does not grow. Unused data partitions add zero
bytes to the IMG. The variable last volume needs at least 16 MiB. Up to
2047 sectors are left unallocated. A region requiring the reserved bit 31
of the sector address is refused. Use a smaller fixed layout in that case.

CLI examples for new builds (append to the existing media arguments):

    --partitions 2046,20048 --first-boot
    --partitions 2046,2048,16 --labels System,Work,Games --grow-last

The last value in grow mode is a placeholder. This is a new image only.
The default remains the full format during hardware qualification.

## Recovery protocol

Only a marked APF1 disk invokes the installer. Sector zero contains a valid
System-only MBR and the plan ID. Sector 8 stores the CRC32 checked plan.
Sectors 9 through 17 contain validated RDB and PART templates. These LBAs
are in the 1 MiB gap before FAT. The destination must support persistent
writes, the original MBR layout and sufficient capacity. CRC32 detects
accidental corruption and does not authenticate third-party images.

- LBA 24 records intent and the target length. No writes into FAT or DH0.
- Create DOS7 boot, bitmap, extension and root blocks for each new volume.
  Read back each batch. LBA 32 records completion of data formatting.
- A restart with valid LBA 32 only republishes metadata. Rebuild the PART
  chain and RDB from templates, then change the MBR length. LBA 40 seals
  the installation. Subsequent boots use the normal disk path.
- The model assumes acknowledged durable writes and a readable boot path.
  It covers torn writes matching an old/new prefix, not an SD controller
  losing unrelated sectors. NVMe uses flush, eMMC with volatile cache
  enabled is refused. No guarantee against a failing storage controller.

No physical acceptance yet. Keep compact mode opt-in through the hardware
tests for all four boards. The card must never be mounted while testing raw
writes. The QEMU harness only uses a disposable, unmounted regular file.
