# AmiPi Direct emulator 0.1

AmiPiPlay starts a separate AArch64 program. It is not linked into the
firmware. The installer places the executable in
SYS:Utilities/AmiPiPlay/Emulator/puae. Supply your own classic Kickstarts
in that drawer and add your game folders in AmiPiPlay. See AmiPiPlay.txt.

The PUAE program is distributed under GPL version 2 (COPYING).
The accompanying PUAE-source.tar.gz contains the libretro-uae source from
https://github.com/libretro/libretro-uae at revision
5f08f5b3f54f30417d88485f37a9bccb2cb2201c, unmodified under core/,
the GPL core.patch (append semantics, four devices, initialized LHA dates),
the corresponding MPL 2.0 frontend, build script and licence notices.
Bundled components retain their own notices. No user Kickstarts or games.

To rebuild on AArch64 Linux in an empty directory:

    tar xzf /path/to/PUAE-source.tar.gz
    sh build.sh core core.patch frontend out
    sha256sum out/puae

Reference SHA-256 c698a0c0a83198e5b4dbcfdaec5192f52ed27917cd3f003da947f53691a67ee4
Built on Debian 13 arm64 with GCC 14.2.0-19, binutils 2.44, make 4.4.1,
git, coreutils and libc6-dev 2.41-12+rpt2+deb13u6. Static runtime components
include glibc (LGPL 2.1 or later) and libgcc (GPLv3 with GCC runtime exception).
Keep the corresponding runtime sources and relink instructions with release
materials. The core build leaves libpuae.a and the frontend in out/ for relinking.
