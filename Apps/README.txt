AmiPi Direct tools for AmigaOS 4.1

PiMon         temperature, clock and power of the Raspberry Pi, the AmigaOS
              tasks, drivers and libraries; writes a problem report
PiNet         Ethernet, Wi-Fi on supported boards, DHCP and network time


UpdateStatus opens C:IconX to display the installed DirectUpdate status.
It never stages or activates updates. Open DirectUpdate in AmiPi Apps for the update window.
In Tools-W4, keep AmiPiPlay.info next to AmiPiPlay when copying it.

Install PiMon, PiNet and AmiPiHDD from a Shell:

    CD <this drawer>
    Execute Install-AmiPiTools

Before installing, close the tools and keep a separate copy of the system.
The first installation saves Network-Startup and any existing programs in
SYS:AmiPiDirect-backup. C-PiMon is the copy from SYS:C. Later installations
leave this backup intact. If ToolsComplete is missing, archive the entire
backup elsewhere and inspect it before renaming the drawer and retrying.

To restore, close the tools. Keep newer user changes separately. Copy the
saved Network-Startup back to SYS:S, C-PiMon to SYS:C/PiMon and the other
saved programs back to SYS:Utilities. For programs absent before installation,
move only the newly installed files and their new icons to a separate drawer.
Restore PiMon-original.info and PiNet-original.info to Utilities as
PiMon.info and PiNet.info when present. Never remove pre-existing icons. Restart to pick up the restored settings.

DirectUpdate 1.6
----------------
Open AmiPi Apps / DirectUpdate or run SYS:C/DirectUpdate GUI.
Use only an image with the new startup hooks, a trusted 32-byte Ed25519
public key (SYS:DirectUpdate/Trusted.pub), the release serial and AmiSSL
5.25 or newer. Never take the key from a downloaded package. Keep a backup.
Online access also requires valid certificates, time and a public release.

    SYS:C/DirectUpdate STATUS
    SYS:C/DirectUpdate LIST
    SYS:C/DirectUpdate ONLINE PiMon
    SYS:C/DirectUpdate FETCH PiMon

Omit the name to request the full set instead.

    SYS:C/DirectUpdate ONLINE
    SYS:C/DirectUpdate FETCH

ONLINE checks without installing. FETCH prepares a signed update.
For offline PiMon copy DirectUpdate-v4-PiMon.bin to RAM: and run
DirectUpdate IMPORT PiMon <sha256>. Names are case sensitive.
For the full set copy DirectUpdate-v4.bin to RAM: and run
DirectUpdate IMPORT <64 lowercase SHA-256 digits from a trusted source>.
Restart after staging. Do not invoke BOOT or CONFIRM manually.
An unconfirmed trial is rolled back on the next boot. After acceptance
use ROLLBACK and restart, or ARCHIVE to save the previous files and
permit another update. ARCHIVE retires automatic rollback. CHECK needs
the unarchived signed catalog.

PiMon (including its optional C: copy), PiNet, GLLib, SoftComposite and
minigl.library are updated along with installed AmiPiPlay, PUAE, AmiPiHDD,
PiRamTest, PiBench, GuestBench and amigentd. The signed transaction also covers the 11 English README files in
SYS:AmiPiDocs. Open AmiPiDocs on the desktop and double-click a title.
Other volumes, preferences,
games, ROMs and saves are outside the transaction. Use the separate Boot firmware panel for staged firmware updates.
Read AmiPiDocs/DirectUpdate.readme first. A failed trial may require a
manual reset. Application updates do not replace DirectUpdate itself.

AmiPiHDD can change partitions. Test only with expendable media.

AmiPi Apps
----------
Open AmiPi Apps on the desktop. Double-click an icon to run its current
SYS: program. Keep the programs in their installed locations for updates.
GuestBench takes a one-second clock sample. Use Shell for other options.
The amigentd launcher asks before enabling remote access for this session.
Open the separate AmiPiDocs drawer for instructions.
