# Filza-Crack

Filza 5.0.1 activation bypass for iOS 27 on roothide and iDroid, packaged as a roothide `.deb`. ElleKit injects an arm64 tweak into Filza and patches five license-check functions in memory. A small arm64e helper handles state inspection, preference seeding, and optional file-level patch or restore.

Tested on iDroid iOS 27.2.0 with Filza 5.0.1-8.

## Install from the Irisin source

Add this source in Irisin (**Repositories → Add Repository**):

```
https://h1ddenadm1n.github.io/Irisin/
```

The source carries the matching upstream Filza 5.0.1-8 package (`com.tigisoftware.filza64bit`, `iphoneos-arm64e`, unmodified from TIGI Software's repo) next to Filza-Crack, so Filza and Filza-Crack can both be installed and updated from Irisin. Filza-Crack depends on `com.tigisoftware.filza64bit`, so installing it pulls Filza in when it is missing. Landing page: <https://h1ddenadm1n.github.io/Irisin/>.

## How Filza handles activation

Filza checks its license inside its own binary. Every `TweakInject/*.plist` on the test devices was scanned and none filtered `com.tigisoftware.Filza`; the SpringBoard cracking packages cover other apps. Filza reads `SerialNumber` and `SerialNumber-Sig` from its own preferences domain (`com.tigisoftware.Filza`). The signature is a base64 RSA-SHA1 value over `Fz-<device-serial>`.

The main binary is a thin arm64 Mach-O of 16,910,416 bytes with image base `0x100000000`. Five obfuscated C functions carry the checks:

| function | offset | role | return on success |
|---|---|---|---|
| `_HKJ8782637655111` | `0xcc11c` | serial check 1, MD5-derived digits compared against `SerialNumber`, throws `ZK1`/`ZK2` | `0` |
| `_LMJ8236722556444` | `0xcc450` | serial check 2 | `0` |
| `_TUZ8266256544416` | `0xcc72c` | serial check 3 | `0` |
| `_ZTL7624417887` | `0xcc8ec` | combines the three results | `0` |
| `__uxvkppt_` | `0xcc980` | RSA-SHA1 check of `SerialNumber-Sig` against `Fz-<device-serial>`, XOR-obfuscated public key at `0x1009058a8` | `1` |

A non-zero result from `_ZTL7624417887` makes callers throw `NSException` with name `Found cracker` and reason `Filza`. They catch it and fail closed. `-[TGPreferencesTableViewController updateLicense]` sets its `Activated` ivar only when `_ZTL7624417887` returns 0 and `__uxvkppt_` returns 1. The activation view controller parses `serial;sig` from the text field or an activation URL, writes both preference keys, then runs the same two checks.

Patching the prologues of those five functions bypasses every caller:

| function | original prologue | patched |
|---|---|---|
| `_HKJ` / `_LMJ` | `d101c3ff a9016ffc` | `52800000 d65f03c0` (`mov w0,#0; ret`) |
| `_TUZ` | `a9ba6ffc a90167fa` | `52800000 d65f03c0` |
| `_ZTL` | `d2800008 90005509` | `52800000 d65f03c0` |
| `__uxvkppt_` | `d106c3ff a9156ffc` | `52800020 d65f03c0` (`mov w0,#1; ret`) |

## What the tweak does

`/usr/lib/TweakInject/Filza-Crack.dylib` is arm64 with minimum iOS 15.0, loaded by ElleKit through `Filza-Crack.plist` (bundle `com.tigisoftware.Filza`, executable `Filza`). Its constructor:

1. Finds the Filza main image by path suffix `Filza.app/Filza`. On iDroid `_dyld_get_image_header(0)` is `/usr/lib/SystemHook-idroid.dylib`, so image 0 cannot be trusted.
2. Checks each prologue. If it already holds the replacement, it skips the write.
3. Calls `vm_protect` with `PROT_READ|PROT_WRITE|VM_PROT_COPY`, writes two instructions, calls `sys_icache_invalidate`, then restores `PROT_READ|PROT_EXEC`.
4. Appends its log to `$HOME/filzacrack.log` inside the Filza data container: pid, image paths, slide, one line per function, and `patched 5/5`.
5. Seeds `SerialNumber=FZCRACK0000000` and a placeholder `SerialNumber-Sig` when `SerialNumber` is absent. The patched checks return success regardless.

## Do not patch the file on disk

Filza verifies its main binary. Once the file on disk is patched, the UI shows `Main binary was modified. Please reinstall Filza`. Restoring the original file clears the dialog, so the package patches memory only and `postinst` runs `filzacrackctl restore` to undo any old file-level patch before seeding preferences.

`filzacrackctl patch` remains available for diagnostics and unusual injection setups. The package itself does not call it on iDroid.

## Layout

```
Filza-Crack/
├── src/
│   ├── filzacrack.c          arm64 tweak: memory patch, prefs seed, log
│   ├── filzacrackctl.c       arm64e helper: status, patch, restore, prefs
│   └── entitlements.plist    platform-application, com.apple.private.security.no-sandbox
├── tools/
│   ├── build.sh              cross-build, stage, package
│   ├── sign.py               ad-hoc Mach-O signer
│   ├── mkdeb.py              ar + tar.gz .deb writer
│   ├── empty.c               stub source
│   └── run-remote.ps1        runs a script over SSH via base64
├── package/
│   ├── DEBIAN/{control,postinst,prerm,postrm}
│   └── usr/lib/TweakInject/Filza-Crack.plist
├── dist/Filza-Crack_1.0.0_iphoneos-arm64e.deb
├── docs/activated.png
├── LICENSE
└── README.md
```

## Build

Needs LLVM 20 (`clang`, `ld.lld`) and Python 3. The defaults point at the Windhawk compiler directory on Windows; override with `CL` and `LD`.

```bash
export PATH="/c/msys64/mingw64/bin:$PATH"
bash tools/build.sh
```

The script writes `dist/Filza-Crack_1.0.0_iphoneos-arm64e.deb`.

## Install on iDroid

iDroid listens on SSH port 22222 inside the device; an `adb forward tcp:22222 tcp:22222` makes it reachable at `127.0.0.1`. Put the password in an askpass script, or configure key auth:

```powershell
$env:SSH_ASKPASS = 'C:\path\to\askpass.cmd'
$env:SSH_ASKPASS_REQUIRE = 'force'
$env:DISPLAY = '1'
scp -o PreferredAuthentications=password -o PubkeyAuthentication=no `
    -P 22222 dist/Filza-Crack_1.0.0_iphoneos-arm64e.deb root@127.0.0.1:/tmp/Filza-Crack.deb
ssh -p 22222 -o PreferredAuthentications=password -o PubkeyAuthentication=no `
    root@127.0.0.1 'dpkg -i /tmp/Filza-Crack.deb'
ssh -p 22222 root@127.0.0.1 'uiopen --bundleid com.tigisoftware.Filza'
```

`tools/run-remote.ps1 -Port 22222 -Inline 'dpkg -l com.filzacrack.ios27'` wraps the same SSH call and prints the output.

`postinst` restores any file-level patch, seeds the preferences, and kills Filza so the next launch loads the tweak. dpkg runs inside the iDroid rootfs, so the helper looks under `/private/var/containers/Bundle/Application/.jbroot-*/` instead of the virtualized `/Applications`.

## Verify

The tweak log lives at `/var/mobile/Containers/Data/Application/<container>/filzacrack.log`:

```
Filza-Crack init pid=...
image0=/usr/lib/SystemHook-idroid.dylib
filza_image=/private/var/containers/Bundle/Application/.jbroot-*/Applications/Filza.app/Filza hdr=...
slide=...
  _HKJ8782637655111 @... patched
  _LMJ8236722556444 @... patched
  _TUZ8266256544416 @... patched
  _ZTL7624417887 @... patched
  __uxvkppt_ @... patched
patched 5/5
prefs: seeded SerialNumber + SerialNumber-Sig
```

Check that the file on disk still holds the original prologue:

```sh
od -An -tx4 -j $((0xcc11c)) -N 8 /Applications/Filza.app/Filza
# d101c3ff a9016ffc
```

Open Filza, then Preferences and CONTACT: the License row should read `FULL ACTIVATED`. The screenshot in `docs/activated.png` shows that state.

## Helper

```sh
/usr/libexec/filzacrack/filzacrackctl status     # live bytes at the five offsets
/usr/libexec/filzacrack/filzacrackctl prefs      # seed preferences as mobile
/usr/libexec/filzacrack/filzacrackctl restore    # undo a file patch
/usr/libexec/filzacrack/filzacrackctl patch      # file patch; triggers the integrity dialog
```

`status`, `patch`, and `restore` find Filza through `FILZA_BIN`, then `/Applications`, then a `.jbroot-*` scan. `patch` checks all five original prologues first, keeps a `.filzacrack.bak` backup, and verifies each write.

## Uninstall

```sh
filzacrackctl restore 2>/dev/null || true
dpkg -r com.filzacrack.ios27
```

`prerm` runs `restore` as well. Once the package is removed, the next Filza launch is unactivated.

## License

MIT. See `LICENSE`.