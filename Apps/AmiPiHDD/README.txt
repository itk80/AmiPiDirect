AmiPiHDD 1.0: the disks of an AmiPi Direct system, under AmigaOS 4.1

  table.h      the partition table (RDB) and the order of writes for a change; no AmigaOS in it
  test.c       its test on the host
  fuzz.c       random tables and changes: a whole table on the disk after every single write
  amipihdd.c   the program: window, disks, DOS
  build.sh     both, in the toolbox container (the command is in the file)

What it does
  - lists the disks of amigappc-sd.device (the system disk and further disks of the card) and of
    amigappc-usb.device, with their partitions, volumes and free space;
  - adds, changes (name, size, file system, start flag and priority) and deletes partitions. A partition
    whose size or file system changes loses its files; the program says so before anything is written;
  - formats a partition for the file system its entry in the table names (FFS with long names, SFS,
    SFS for large files);
  - makes an empty table on a disk which has none;
  - keeps a copy of the old table in SYS:Storage/AmiPiHDD before every change, saves copies anywhere,
    and brings a table back from a copy;
  - mounts a CD image (ISO and what the add-on reads) as ICD0: and takes it out again;
  - asks the firmware for a new disk made of the space of the card which no disk uses.

Rules it keeps
  - Nothing is written before "Write changes" and a requester which names the partitions that lose
    their files.
  - The partition the firmware reads the kernel from (DH0 of the system disk) and the one AmigaOS
    started from are never changed.
  - A change of a table is written so that a power cut after any block leaves a whole table, the old
    one or the new one: the new blocks go behind the ones in use, one write of block 0 puts them in
    force, the same again puts them in Media Toolbox order, the copy is blanked. Every block is read
    back.
  - Right before the first write the disk is read again and must be as it was shown. A USB disk is
    changed only while it is the only USB disk connected.
  - What AmigaOS has mounted of the disk is taken out of use first (Inhibit), except the partitions
    which keep their files. The partition AmigaOS started from is never taken out of use.
  - A table for more than 2 TiB, with boot code blocks, or with a partition of a geometry of its own is
    shown as not changeable and left alone.
  - The program mounts no partition. After a change: restart, then format the new partitions here.
  - SFS on the card is off (argument TRIAL turns it on): a partition for SFS in the table stopped the
    start of AmigaOS in a trial (docs/N6-N7.md). On USB disks SFS is offered.

CD images
  They are mounted by diskimage.device, the DiskImage add-on of AmigaOS 4.1 (Installation-Files/Extras/
  DiskImage on the CD). If it is not installed, the program asks for the user's image of the AmigaOS 4.1
  CD and copies the add-on from there to SYS:, as its own installer does; files already there stay.
  Nothing of AmigaOS is in this repository.

What the program asks of the firmware
  Long registers of the monitor port (0x00f70400). A register the firmware does not have reads 0, and
  the program then shows the card and leaves its table alone.

  40  capabilities   0x444d01xx, xx: bit 0 the gate below, bit 1 NEW_DISK
  41  free           sectors of the card outside every disk, for NEW_DISK
  42  command        write 0x444d0000 | code << 8 | unit (the unit of amigappc-sd.device)
  43  status         0 done, 1 busy, anything else refused

  code 1 BEGIN     keep a copy of the first 4096 sectors of the unit, then take writes to them
  code 2 END       close them again. The firmware reads the table as its loader does; if the partition
                   it starts from is not where it was, it drops the staged writes and answers "refused"
  code 3 ABORT     discard staged writes and close
  code 4 NEW_DISK  make a disk of the free space (a further unit after a restart, its first 2 MiB zero)

  A minute without a write between BEGIN and END, or a restart, is an ABORT. Between BEGIN and END the
  program writes single blocks with the usual commands of the driver and reads each back (a few hundred
  for the table of a card as the card maker writes it, up to about 8000 in the worst case).

State
  Host: test.c passes (also against the table of a 0.4.1 card and the AmigaOS 4.1 CD image), fuzz.c
  passes. The program compiles without warnings. It has not run on an Amiga yet; the Direct gate has model tests only.
  See docs/AmiPiHDD.md for supported media and transaction limits. Under AmigaOS these are still to be tried: the window and its requesters, a change on a USB
  disk, Format, SFS, the CD image add-on (MountDiskImage UNIT 4), the gate.

Optional startup helper for extra card units

  Run SYS:C/AmiPiMount AUTOMOUNT after the normal disk scan. AmiPiMount
  is a copy of this AmiPiHDD executable. Use this only for the secondary
  card disks that diskboot skipped. The helper uses C:Mount and
  L:FastFileSystem for DOS7 partitions with the standard AmiPiHDD layout.
  It never probes USB in this mode. Units 0 and 1 are left to diskboot.
  The device description is made in a temporary drawer on RAM: from the
  current RDB. No geometry is saved to SYS:. Existing names, already
  mounted partitions, stale mappings, invalid tables, NOMOUNT and other
  layouts are skipped. No format or partition edits are performed.
  To disable, remove the AUTOMOUNT command from S:User-Startup and reboot.
