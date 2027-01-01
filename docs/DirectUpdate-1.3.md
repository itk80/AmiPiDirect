# DirectUpdate 1.3

The application transaction and the boot firmware trial are separate. Do not combine them in one reboot. Keep the original, unmounted image and its SHA-256 until the new system and its recovery have been tested. No command below operates on a live FAT volume.

## Trust and publication

Use OpenSSL 3 or later and an externally managed Ed25519 key. Keep the private key off the target, out of the kit and out of Git. Authenticate the public key fingerprint independently. A public key in a download cannot authorize that download.

For publisher use only, extract the 32-byte raw public key from an existing signing key with the checked helper. Use a new destination.

```sh
python3 -B - "$KEY" "$PUBLIC" <<'PY'
import sys
sys.path.insert(0,'Apps/DirectUpdate')
import package
raw=package.public(sys.argv[1])
with open(sys.argv[2],'xb') as f:
    f.write(raw)
PY
openssl pkey -in "$KEY" -pubout -out public.pem
shasum -a 256 "$PUBLIC"
```

Set DIRECT_SIGNED_RELEASE=1, DIRECT_UPDATE_PUBLIC to the raw public key path and DIRECT_UPDATE_SEQUENCE to the installed release number when building both desktop kits with scripts/desktop-kit.sh. These settings are embedded in kit_pins.py for the frozen image builder and migrator. For mkcard.py use --update-key and --update-sequence. Development images without a key cannot accept a download. A key change requires a separately reviewed installation.

For an existing standard image without an updater, or an idle 1.1 installation, provision a new image offline. This also installs the startup hooks and status icon. Archive outstanding transactions first. The tool checks the updater executable against the release pin.

```sh
python3 -B tools/migrate/native.py base.img prepared "$KIT/DirectUpdate" "$KIT" "$PUBLIC"
```

Build the application release with an increasing unsigned 32-bit sequence. KIT is the reviewed shared payload directory, TOOLS the extracted Tools directory, EXTRAS the approved optional utilities directory. OUT must exist. Never reuse a sequence. Distribute PUAE source, license and the corresponding build materials alongside each PUAE binary release. No games, ROMs, OS files or private keys belong in the download.

```sh
python3 -B Apps/DirectUpdate/package.py --payload "$KIT" --tools "$TOOLS" \
  --extras "$EXTRAS" --key "$KEY" --sequence "$NEXT" --all-packages --out "$OUT"
```

The stable asset name is DirectUpdate-v4.bin in itk80/AmiPiDirect on GitHub. Private releases need offline transfer. No token is stored on the guest. The packer checks the release pins. ADU4PPC4 has an eight-byte product and format tag, a 24-byte NUL-padded version, 24 big-endian size and SHA-256 records, a 64-byte Ed25519 signature on the 896-byte header and the concatenated bodies. The last body is the release sequence. Total size is limited to 32 MiB. The signed serial controls ordering. The version is for display. A requested rollback restores the old serial too.

## Component selection

Publish all assets together under one release number. Omit --all-packages for a full package only, or use --component PiMon to build one asset. An omitted slot has a signed all-zero record and no body. A client requesting one component rejects any other selection, including a full package. There is no fallback download.

| Shell name | Signed files |
| --- | --- |
| PiMon, PiNet, AmiPiHDD, PiRamTest, PiBench, GuestBench, amigentd | Each name selects its executable and corresponding README |
| Graphics | GLLib, minigl.library and Graphics.readme |
| SoftComposite | SoftComposite only |
| AmiPiPlay | Launcher, puae and both guides |
| AmiPiDocs | All eleven READMEs |

The desktop icon checks status. Select a package in Shell with exact spelling.

```text
DirectUpdate LIST
DirectUpdate ONLINE PiMon
DirectUpdate FETCH PiMon
DirectUpdate STATUS
```

For offline use copy DirectUpdate-v4-PiMon.bin to RAM: and run DirectUpdate IMPORT PiMon followed by its independently verified lowercase SHA-256. After Ready, restart, verify Accepted and test PiMon. Then choose ARCHIVE to allow another package or ROLLBACK and restart. Without a name, FETCH still requests the full package.

A candidate stores the signed header followed by the four-byte sequence covered by the final digest. On disk, Serial expands from one big-endian counter to 23 counters on first installation. The updater derives the expected counters from the prior file and the authenticated selection at each check. No selected counter may decrease. Equal counters require matching installed bytes and at least one other selected counter must advance. This allows different packages from the same release and shared documentation. Recovery restores the prior serial with the prior files.

## AmigaOS

AmiSSL 5.25 or newer is required for verification, including offline use. ONLINE and FETCH additionally require correct time, valid certificates and a public stable release. Read Apps/README.txt for Shell commands. The installer targets SYS only. It never searches DATA for user copies. The fixed catalog contains PiMon, PiNet, GLLib, SoftComposite, minigl.library, AmiPiPlay, PUAE, AmiPiHDD, PiRamTest, PiBench, GuestBench and amigentd. An installed C/PiMon uses the same signed bytes as Utilities/PiMon. Optional tools are updated only if present. Updating amigentd never enables it. Games, WHDSaves, preferences, icons and custom ROMs are outside the download.

The header is verified again at staging, trial boot and confirmation. Each staged file must match its signed hash. The startup hook changes Ready to Trial before moving any live file. A subsequent boot that encounters Trial or Restoring restores the originals even without a key or network. A visible desktop confirms the transaction. This is a startup check only. Run the application smoke tests before ARCHIVE. The updater does not replace itself while running.

## Firmware on standard SD and eMMC images

The publisher signs one transition from an exact known base per SoC family. The key arguments below must come from the trusted installation. A production key was not generated as part of the tests.

```sh
python3 -B tools/migrate/sign_release.py base.img "$KIT" "$KEY" signed pi4
python3 -B tools/migrate/firmware_trial.py stage base.img staged "$KIT" "$CACHE" \
  signed/manifest.json signed/manifest.sig public.pem pi4
python3 -B tools/migrate/trial_guard.py staged/candidate.img recovered "$KIT" "$CACHE" \
  signed/manifest.json signed/manifest.sig public.pem pi4 60 /path/to/trusted-local-probe
```

The guard prepares and verifies recovered/candidate.img first. It invokes only the operator's local probe once and never executes instructions from the manifest. The probe receives DIRECT_TRIAL_IMG, DIRECT_TRIAL_FILE, DIRECT_MODEL and DIRECT_DESKTOP_ACK. After observing the desktop it must report the running firmware SHA-256 followed by LF in the acknowledgement file. A missing, late or incorrect acknowledgement leaves the recovery image selected and returns 2. With --fallback-probe /absolute/path/to/recovery before the positional arguments, failure launches the original image exactly once and requires its own independent acknowledgement. The trial still returns 2 after successful recovery. A correct trial acknowledgement allows manual review. Use a fresh output directory for each run. Acceptance uses the staged image, a new destination and the exact observed hash.

```sh
python3 -B tools/migrate/firmware_trial.py accept staged/candidate.img accepted "$KIT" "$CACHE" \
  signed/manifest.json signed/manifest.sig public.pem pi4 --confirmed "$OBSERVED_SHA256"
```

The normal config still loads the prior kernel until acceptance. The alternate entry is tryboot.txt. This needs a compatible Raspberry Pi bootloader and a separate one-shot reboot request. The desktop tool cannot arm the board or force a reset on a hard hang. No Direct-side reboot command or hardware watchdog has been enabled. QEMU virt cannot validate the EEPROM or run a BCM kernel. The EEPROM selection model checks actual image contents, injects a stopped guest and boots portable D49 against the staged disk. NVMe, TFTP, custom boot configs and multi-partition tryboot are outside this workflow.

## Regression commands

```sh
sh Apps/DirectUpdate/test-packages.sh "$KIT" "$TOOLS" "$EXTRAS"
cc -O2 Apps/DirectUpdate/package-test.c Hardware/loader/hash.c -lcrypto -o "$OUT/check"
"$OUT/check" "$OUT/DirectUpdate-v4.bin" public.pem
python3 -B scripts/du-trial-fixture.py base.img test-only "$KIT" --component PiMon
OS4_DISK="$PWD/test-only/candidate.img" sh scripts/os4-recovery.sh
python3 -B scripts/test-tryboot.py base.img staged/candidate.img accepted/candidate.img recovered/candidate.img pi4 --qemu
```

Use a pre-updater Direct image for the fixture. The fixture uses disposable credentials and small stand-ins for the optional applications. It must never be deployed. The two QEMU boots share only a private write overlay. Check the original applications, the displaced candidates, release serial and startup settings after recovery.

## AmiPiDocs

The image builder and migrator add SYS:AmiPiDocs and a single :AmiPiDocs desktop entry. The drawer and text project icons come from the local OS installation. Each of the 11 English guides is an individually hashed payload in the same transaction. The 12 application entries are followed by 11 READMEs in doclist.py order, then the release sequence. It only updates files already installed on SYS. Install the new guard offline for older images. An existing user drawer is preserved.

Run python3 scripts/make-amipidocs.py with Python 3 to rebuild the guides and docpins.json. Review all README changes before signing. Adding a new title requires an explicit catalog and wire format review. The previous v3 package is incompatible with the new catalog.

## Desktop launchers

The shared kit takes --extras DIR for the reviewed PiBench, GuestBench,
PiRamTest, PiRamTest.txt and amigentd inputs. The default is the base folder.
AmiPiHDD comes from the same Tools build as DirectUpdate. The kit includes
the MIT notice for amigentd. Never start the service from the boot script.

SYS:AmiPi Apps contains IconX launchers. The applications remain at their
catalog paths so the same launcher follows upgrades and recoveries. The
builder and AmiPi603 migrator replace only matching desktop entries.
AmiPiDocs remains separate. Existing user drawers are preserved.
