AmiPiPlay 0.5: WHDLoad games on AmiPi Direct                                    SPDX-License-Identifier: MPL-2.0

A native AmigaOS 4.1 program. It lets the player choose a WHDLoad game, packs it together with the Amiga emulator
and hands it to the firmware, which runs the emulator on an ARM core of the Raspberry Pi; when the game is over it
stores the saved games that come back. The look follows PiMon.

New Direct Play images install AmiPiPlay and PUAE together in SYS:Utilities/AmiPiPlay.
Select your own ROM files under Kickstarts. Games and ROMs are not included.
Use persistent mode. Older firmware and diagnostic COW profiles may lack the play host.
The standalone Tools-W4 archive contains the launcher only.
Open the program and add the games drawer under Games. Use Ctrl + F10 on the Amiga keyboard
to request a return to the desktop. Wait for the launcher to finish saving before rebooting.

At launch AmiPiPlay asks AmigaOS to dismiss the screen blanker and inhibit blanking
during play. If Mesa remains busy for two seconds, close the other 3D application
and try again. AmiPiPlay never forces a running 3D program to quit.

Choosing Kickstart files

    1. Open Kickstarts. The three rows show the path used for each model.
    2. Click Choose... for A500 (34.5), A600 (40.63) or A1200 (40.68).
    3. Pick your raw, uncompressed ROM. The name can be anything. AmiPiPlay checks the
       file size and version header. A cancelled or invalid selection keeps the previous path.
    4. Selected means the path is saved in AmiPiPlay.cfg. Leave that volume mounted.
       No ROM is copied to disk. The emulator receives its expected name at launch.
    5. Auto removes the override and looks in the Emulator drawer again. It never deletes
       your file. Missing or invalid means you should check the path and ROM version.

Shell examples (with SlamTiltAGA.lha in a configured games drawer)
    AmiPiPlay COUNT                   count entries without starting the emulator (limit 8192)
    AmiPiPlay PLAY SlamTiltAGA.lha    start until stopped
    AmiPiPlay TEST SlamTiltAGA.lha    run 100 frames and exit
Use an exact unique file name.

Drawers (next to the program; the last two can be set elsewhere on the Settings page)

    AmiPiPlay            the program
    AmiPiPlay.cfg        the settings, a text file the program writes
    Emulator/puae        the emulator: a program of its own under the GPL, installed with Direct.
                         See PUAE.txt, COPYING and PUAE-source.tar.gz next to AmiPiPlay.
                         AmiPiPlay only reads it as a file.
    Emulator/kick34005.A500, kick40063.A600, kick40068.A1200
                         the player's own Kickstart files, under these names. Nothing else is needed: the
                         emulator unpacks its WHDLoad boot files itself at every start.
    WHDSaves/<game>/     what each game saved, a drawer a game

Pages

    Games        the games found in up to four drawers the player adds: WHDLoad installs as .lha archives or as
                 installed drawers. Search, rescan, Start; while a game runs, Stop.
    Settings     the emulator's drawer; for all games or for one game alone (up to 64 games with settings of their
                 own): Amiga model, processor accuracy, video standard, sound filter, WHDLoad's options window.
    Controllers  what port 1 and port 0 are (as connected, joystick, CD32 pad, mouse) and what the second button
                 does, again for all games or for one.
    Saves        the games that have saved files, how much each holds, and deleting them after a question.

What happens at Start

    1. The game's drawer of saves is packed as the archive of earlier saves (Hardware/include/user_saves.h; at
       most 8 MiB).
    2. The emulator, its arguments (from the settings), the Emulator drawer's other files and the game are packed
       into one archive (ustar; at most 42 MiB, the platform's W4_LIMIT).
    3. Both go to the firmware through the platform's W4 registers, with the platform's own client code
       (harness/whdload/w4/client.h: submit_at with the OS clock).
    4. When the run is over, or after Stop, the saves are fetched (collect()), written into the game's drawer, the
       generation is acknowledged and the session released. A run that ends for lack of memory or in a fault is
       reported; the saves on the disk stay as they were unless a whole newer set came back.
    If the program is started while the firmware still holds a finished session, it takes the session over and
    offers "Store saves".

The settings file

    games=Work:Games/WHDLoad            up to four
    emulator=PROGDIR:Emulator
    kick40068.A1200=Work:ROMs/My A1200.rom    optional path override
    saves=PROGDIR:WHDSaves
    model=A1200                         choices for all games, by the names the pages show
    port1=CD32 pad
    [SlamTiltAGA]                       then the choices of one game
    cpu=More compatible

Build and test

    OS4SDK=<absolute SDK path> sh Apps/AmiPiPlay/build.sh      -> build/play/AmiPiPlay, build/play/mkplay

    play.h      everything that needs no AmigaOS: the archives, the settings, the arguments
    test.c      its test on the build machine (with the address and undefined-behaviour checks on): "logic: PASS"
    mkplay.c    the same code as a tool for the rig:
                  mkplay build SETTINGS GAME OUT.tar FRAMES     the archive Start would send
                  mkplay prior SETTINGS GAME OUT.tar            the earlier saves Start would send
                  mkplay saves IN.tar DRAWER                    what came back, into the game's drawer
    amipiplay.c the AmigaOS program

Checked in the QEMU rig with the real host (harness/whdload/w3a/run.sh; the emulator of W1, an Emulator drawer with
the three Kickstart files only, pool 78 MiB):

    Elysium (a drawer; a demo whose first start writes 523 264 bytes into its saves and whose second start needs
    them), 1500 pictures a start:
      mkplay build -> rig, MODE=6 SCRIPTS=0 DUMP=1          as on Linux (5fe8beed), the saved file as on Linux
      w3a/dump.py -> mkplay saves                           one file in WHDSaves/Elysium, 523 264 bytes
      mkplay prior -> rig, MODE=6 SCRIPTS=0 PRIOR=...       the second start, as on Linux (fd4fd27d)
    Slam Tilt (.lha) with a settings file that gives the game a model of its own, script 1, 1900 pictures:
      mkplay build -> rig, MODE=6 SCRIPTS=1                 as on Linux (a12f5635)

Open

    - Verify file requesters and manual selection on hardware.
    - A game's archive and the emulator have to fit W4_LIMIT together: the emulator is 21.6 MiB, so about 20 MiB
      are left for a game.
