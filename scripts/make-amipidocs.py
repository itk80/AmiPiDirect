#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""Build identical English plain text guides for MultiView and the desktop ZIP."""
import hashlib
import json
from pathlib import Path
import runpy
import textwrap
import zipfile

ROOT = Path(__file__).resolve().parents[1]
GUIDES = {
'PiMon': """Find out what is slowing down your Amiga
Open AmiPi Apps and double-click PiMon. Let the desktop settle for a few seconds. Take the first readings before starting the application you want to check.

1. Compare temperature and clock speed
On the Raspberry Pi page, note the temperature and CPU clock. Start the application and repeat the readings while it is busy and again after you close it. A lower clock speed on an idle desktop is normal and does not by itself indicate overheating.

2. Check which process is busy
Open Processes and select Active. Watch the CPU column over several refreshes. Note any process that stays near the top. If DH0 or DH1 is busy, check for ongoing file transfers, disk reads or mounting activity. Let these finish before comparing readings. Do not stop a filesystem process.

3. Save a report
Open System and click Save report. Save the file to RAM: and copy it to a persistent volume before restarting. A restart clears RAM:. Include the board model, firmware version, application name and steps that led to the slowdown when reporting a problem.

Missing readings
If a sensor value is missing, record which other fields still work. An unavailable reading does not mean zero temperature or zero activity.""",

'PiNet': """Connect over Ethernet or Wi-Fi
Open PiNet in AmiPi Apps. Look for the link marked in use. If you have a static IP address, record its settings before making any changes.

1. Set up Ethernet
Connect the Raspberry Pi to your router with an Ethernet cable. Check the Cable status. If your router assigns addresses, select Automatic (DHCP) for the cable connection. Click Save and use the TCP/IP values. Restart after switching from a static address to DHCP.

2. Set up Wi-Fi
Click Scan and wait for the network list. Select your network, enter its password and click Connect. Select Automatic (DHCP) for Wi-Fi if appropriate and save the settings. Ethernet and Wi-Fi have separate settings. Use Forget to remove a saved connection before entering a new password.

3. Check which link is carrying traffic
Cable: connected, in use means Ethernet is active. To test Wi-Fi alone, finish any network transfers and unplug the cable at the router. Check that Wi-Fi takes over and that the router assigns an IP address. Reconnect the cable if you lose network access.

If Scan is missing
Check that your board has a Wi-Fi radio. Note the WIFI message on the Direct startup screen and the firmware version. Never include your password in a support request.""",

'AmiPiPlay': """Start a WHDLoad game or demo
Close any 3D game using Mesa. Open AmiPi Apps and double-click AmiPiPlay. The emulator and the Mesa graphics server take turns using the same resources.

1. Prepare the files
In Settings, check the Emulator drawer. The default location is SYS:Utilities/AmiPiPlay/Emulator. Open Kickstarts and click Choose... next to the correct Amiga model. Select your own uncompressed ROM. The launcher checks its size and version and remembers the path. Keep that volume mounted. Auto restores the default file in the Emulator drawer. Keep games in a separate drawer such as DATA:Games.

2. Build the game list
On the Games page, add a drawer containing WHDLoad installations. You can add up to four drawers. Both LHA archives and unpacked installations are supported. Rescan after copying files. If a game is missing, clear the search filter and check that its volume is mounted.

3. Set up the controls
In Controllers, select a joystick for port 1 and a mouse for port 0 if the game needs one. Check the second button assignment. Use per-game settings when a change should apply to one title only.

4. Play and return to the desktop
Select the game in Games and click Start. To return, press and release Ctrl + F10. Wait for the launcher to finish saving. If Store saves appears, use it before starting another game.

Protect your progress
Open Saves to see which games have saved data. Back up WHDSaves and AmiPiPlay.cfg before moving folders or deleting saves. In diagnostic COW mode, disk changes may disappear on restart.""",

'PUAE': """Set up Kickstart files and choose an Amiga model
AmiPiPlay starts PUAE for you. Use the launcher to configure the emulator. You do not need to open the puae file from the desktop.

1. Check the installation
Open Shell and list the default emulator drawer.
    List SYS:Utilities/AmiPiPlay/Emulator
Look for the file named puae. If you selected a different drawer in Settings, check that location instead.

2. Add your own ROM images
Open Kickstarts in AmiPiPlay. Click Choose... for A500 (34.5), A600 (40.63) or A1200 (40.68). Select a raw ROM file with any name. Selected means AmiPiPlay saved the path. If the file is missing or invalid, check the volume and ROM version.

For automatic detection, click Auto and place the ROM next to puae using the matching name.
    A500    kick34005.A500
    A600    kick40063.A600
    A1200   kick40068.A1200
Check for an extra extension such as .rom. Keep game archives and backup copies of ROMs outside the Emulator drawer.

3. Configure one game
Select a title in AmiPiPlay. In Settings, check the model and video standard. Choose A1200 for a game that requires AGA. Change one option at a time. If a change to CPU accuracy or the sound filter makes the game run worse, restore the previous setting.

If the archive is too large
The 42 MiB limit includes the emulator, its arguments, other files in the Emulator drawer and the game. Check for duplicate files and try a smaller title. Each game's save archive has a separate 8 MiB limit. Back up WHDSaves before removing any files.""",

'AmiPiHDD': """Add a partition and protect existing data
Make a full backup of the storage device before changing its layout. If several disks have similar capacities, identify the device name and unit number. Stop if you cannot identify the intended disk.

1. Check the disk layout
Open AmiPiHDD in AmiPi Apps. Select the disk under Disk and compare its capacity and partition list with your records. Click Save table... and store the table on another device. This copy records the partition layout. You still need a separate backup of your files.

2. Choose the correct operation
Add... creates a partition in unallocated space inside the selected disk. New disk from free space uses space on the card outside existing disks. If you see "The card has no free space outside its disks", check for unallocated space inside the disk instead. Free space for files on DH0 cannot be used directly for a new partition.

3. Review the proposed layout
Click Add... and choose an unused device name, size and filesystem. Leave booting disabled for a data partition. Compare the old and new lists. Stop if an existing partition has changed size or filesystem. Do not approve a warning about losing files on a partition you need.

4. Write the table and check mounting
Click Write changes. Read the summary before confirming with Write. Wait for the operation to finish, then restart. In Shell, enter Info. If the partition is still missing, check its unit number and name. Do not create a second partition in its place.

5. Format the new partition
Format... erases data. Use it only on the new, empty partition after verifying its name and size. Give the volume a unique name. Create a small test file and check that you can read it after restarting.""",

'PiRamTest': """Run a short memory test
Save your work and close other applications. If the system is unstable, start with a small test. Avoid running benchmarks or large file transfers at the same time.

1. Prepare the test
Open PiRamTest in AmiPi Apps. Use Standard mode. Leave the receiver address blank for local testing. Check available memory. Quick 1 MiB requires at least 34 MiB of free RAM.

2. Test the allocation
Select Quick 1 MiB. The program allocates its own memory and runs all 16 patterns once. Watch the error count. To cancel, click Stop and wait for the worker to finish before closing the window or restarting.

3. Interpret the result
Zero errors applies only to the region tested. If freezes occur after extended use, note the temperature in PiMon and repeat the test. Larger pattern tests leave 128 MiB free. The MMU test requires a size in multiples of 4 MiB and keeps at least 384 MiB free.

4. Keep a report
Save the report to RAM: and copy it to persistent storage before restarting. For an error, record the address, pattern, expected value and actual value where available. Include the firmware version. A memory test failure alone does not establish that the RAM hardware is defective.""",

'PiBench': """Compare memory performance
PiBench lets you repeat a set of tests. When comparing firmware versions, keep the same board, screen resolution and colour depth.

1. Set the starting conditions
Close games and CPU-intensive programs. Wait for startup and disk activity to finish. Check temperature and clock speed in PiMon. Open PiBench in AmiPi Apps.

2. Run a short benchmark
Select Quick. Record Seed, Iterations and Trials. Seed lets you reproduce the input data. Iterations controls the amount of repeated work in each trial. Trials determines how many samples to take. Click Run selection and wait for calibration and measurement to finish.

3. Compare results
Click Save JSONL and choose a new file, for example RAM:before.jsonl. Copy it to disk before restarting. Repeat the test after the change and save it under a different name. Compare Median for the same operation and unit. Higher throughput means more data transferred per second. For latency, a shorter time is better.

If results vary widely
Repeat the run with other applications idle. Check that temperature and clock speed are comparable. Exclude unavailable tests from comparisons. If you stop the benchmark early, the result file may contain only completed trials.""",

'GuestBench': """Check the clock seen by AmigaOS
The GuestBench icon in AmiPi Apps runs a one-second clock sample and displays the result briefly. Use Shell to keep the result visible or save it to a file.

1. Locate the program
Open Shell and enter the following command. Look for GuestBench in the output.
    List SYS:C/GuestBench
If the file is missing, check which volume you booted from. SYS: refers to the current system volume.

2. Take a sample
Close any other benchmarks, then enter this command.
    SYS:C/GuestBench --clock-sample 1
Wait for the prompt to return. Record the complete output, including field names and units. The sample describes the clock seen by the PPC program. Use PiMon to check the physical Raspberry Pi CPU clock separately.

3. Save the output
Choose a new filename. The > operator replaces the previous contents of a file with the same name.
    SYS:C/GuestBench >RAM:clock1.txt --clock-sample 1
    Type RAM:clock1.txt
Copy the file to disk before restarting. Save the next sample as clock2.txt. Record the Direct version and board model with each result.

Interpretation
A clock sample alone cannot tell you RAM copy speed or game frame rate. For memory comparisons, follow the steps in PiBench.readme.""",

'amigentd': """Allow remote assistance on a trusted network
This service lets another computer run commands on your Amiga. Start it only when needed on a trusted local network. Never forward port 6801 to the Internet.

1. Find the Amiga's address
In PiNet, check whether Ethernet or Wi-Fi is active. Note the IPv4 address of that connection. If no address is shown, check the router's DHCP leases. The computer running the Amigent client must be able to reach the Amiga.

2. Start the service once
Open AmiPi Apps and double-click amigentd. Confirm only when you are ready for a remote connection. Alternatively, use the following Shell command. Choose one method to avoid starting two copies.
    Run >NIL: SYS:Utilities/amigentd NODEBUG

3. Check the connection
In the Amigent client on the other computer, use the Amiga's IP address and TCP port 6801. Send the command Version. The reply should show the system version. Test file transfers with a small file in RAM:. Keep a permanent copy elsewhere.

If the client gets no reply
Check the address again after a restart or a switch to Wi-Fi. A successful ping only confirms that the computer responds. It does not confirm that the service is running. Check for network isolation before changing router settings.

End the session
Close the client connections. Disconnecting a client leaves the server running. Save your work and restart to end a manually started service. The AmiPi Apps launcher does not add it to startup.""",

'DirectUpdate': """Update a single application
Back up important data first. Package verification requires a trusted publisher key in SYS:DirectUpdate/Trusted.pub and AmiSSL 5.25 or later. Online downloads also require a correct system clock, valid certificates and a public release. Never take a verification key from the package being checked.

1. Choose a component
Open DirectUpdate in AmiPi Apps. Cycle Component to PiMon or All components. Check online compares the signed release. Install stages it after confirmation. Verify files checks all installed files against the local catalog. Roll back and Archive apply to the entire last transaction. For offline use, copy the displayed file to RAM:, enter its SHA-256 and choose Import RAM. The equivalent Shell commands are case-sensitive.
    DirectUpdate STATUS
    DirectUpdate LIST
    DirectUpdate ONLINE PiMon
Idle means no transaction is pending. LIST shows the available names. ONLINE checks the package without installing it.

2. Stage one update
Choose one of the following commands. The first downloads PiMon with its guide. The second downloads all guides without the applications.
    DirectUpdate FETCH PiMon
    DirectUpdate FETCH AmiPiDocs
FETCH without a name downloads the full set. Graphics includes GLLib and minigl.library. AmiPiPlay includes the launcher and puae. The updater replaces installed files on SYS: only. Copies on DATA: remain unchanged.

3. Test the new version
When STATUS shows Ready, save your work and restart. During Trial, wait for the desktop to open. Run STATUS again. Accepted means the desktop opened. Launch the updated application and check its behaviour before retiring the backup.

4. Roll back or finish
If the program fails, enter the following command, save your work and restart.
    DirectUpdate ROLLBACK
If a trial boot was never confirmed, the next boot restores the previous files automatically. Recovered means restoration has finished. Once you have tested the working version, close the transaction.
    DirectUpdate ARCHIVE
ARCHIVE sets the backup aside and ends automatic rollback for this transaction. You can now stage another package.

Offline update
Copy DirectUpdate-v4-PiMon.bin to RAM:. Obtain its SHA-256 independently from the publisher. Replace HASH with the 64 lowercase hexadecimal digits.
    DirectUpdate IMPORT PiMon HASH
After Ready, continue at step 3. If verification fails, leave the installed files and key untouched. Firmware and the updater itself require a separate procedure on a copy of the disk image.""",

'Graphics': """Check 2D and 3D graphics
Different 3D applications may use different libraries. Before testing, record the application name, display mode, board model and firmware version. Change one setting at a time.

1. Check the installed files in Shell
    List SYS:C/GLLib
    List LIBS:AmiPiDirect/minigl.library
    List LIBS:Picasso96/SoftComposite
The first two files belong to the Graphics package. SoftComposite handles 2D compositing and has its own update package. These components do not have individual launcher icons in AmiPi Apps.

2. Switch from WHDLoad to a 3D game
Press and release Ctrl + F10. Wait for the desktop to return and for AmiPiPlay to finish saving. Close other 3D applications before starting a game that uses Mesa. The emulator and the Mesa server share resources.

3. If the game cannot create a window
Record the exact error. Check whether it also occurs after a fresh boot before opening AmiPiPlay. Enter these commands separately.
    List S:AmiPiDirectGL.off
    List S:SoftComposite.off
The first file disables automatic startup of GLLib. The second disables automatic startup of SoftComposite. A missing .off file is normal. Do not start a second copy of a running service.

4. Compare the results
If the problem follows only one game, record the launch order and how you exited. If it occurs immediately after boot, check the library files and save a PiMon report. Back up your settings before restoring defaults.""",
}


def main():
    names=runpy.run_path(str(ROOT/'Apps/DirectUpdate/doclist.py'))['DOCS']
    if sorted(names)!=sorted(name+'.readme' for name in GUIDES):
        raise ValueError('DirectUpdate catalog mismatch')
    kit=ROOT/'tools/mkcard'
    out=kit/'AmiPiDocs'
    out.mkdir(exist_ok=True)
    preview=ROOT/'build/AmiPiDocs'
    preview.mkdir(parents=True,exist_ok=True)
    pins={}
    with zipfile.ZipFile(preview/'AmiPiDocs.zip','w') as archive:
        for name in names:
            title='AmiPi Direct - '+name[:-7]
            lines=[title,'='*len(title),'']
            for row in GUIDES[name[:-7]].splitlines():
                if row.startswith('    '):
                    lines.append(row)
                else:
                    lines.extend(textwrap.wrap(row,74,break_long_words=False,break_on_hyphens=False) or [''])
            data=('\n'.join(lines)+'\n').encode('ascii')
            (preview/name).write_bytes(data)
            entry=zipfile.ZipInfo('AmiPiDocs/'+name)
            archive.writestr(entry,data,compress_type=zipfile.ZIP_DEFLATED)
            (out/name).write_bytes(data)
            pins[name]=hashlib.sha256(data).hexdigest()
    (kit/'docpins.json').write_text(json.dumps(pins,indent=2)+'\n',encoding='ascii')


if __name__=='__main__':
    main()
