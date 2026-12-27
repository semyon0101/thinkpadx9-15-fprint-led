# ThinkPad X9 fingerprint LED for Linux

This **libfprint** patch turns the power button LED green while the reader waits for a finger. A match briefly changes the brightness. A failed scan triggers three flashes. The reader runs these effects in response to USB commands.

Verification tested with `fprintd-verify` on a **ThinkPad X9-15 Gen 1** running Arch Linux with a **Synaptics 06cb:019d** reader. The USB commands target this reader ID. The helper enables white LED control only on the ThinkPad X9-15 Gen 1. Other laptop models remain untested.

## Before you start

Check that your USB ID matches and that the stock driver recognizes an enrolled finger.

```bash
lsusb -d 06cb:019d
fprintd-verify
```

The first command should list the reader. The second should report `verify-match`. The patch adds LED feedback during identification, enrollment, and deletion. It leaves the matching algorithm, template storage, and PAM configuration unchanged.

## Build from source

Work from the project directory as a regular user. You need a C/C++ compiler, Meson, Ninja, pkg-config, patch, and development files for GLib and libgusb. The helper uses systemd, fprintd, and sudo. On Arch Linux, `usbutils` provides `lsusb`.

If you already built the library locally, run `sha256sum -c build/checksum` and skip to the temporary test. After cloning the project, build the library from source.

1. Download [libfprint 1.94.100 at the tested revision](https://gitlab.freedesktop.org/libfprint/libfprint/-/tree/e7d5dff00aec813df43ed8d13dcd5b5e6ee1ca9b) and extract it outside this project. Use a clean copy for each build.
2. Replace `/path/to/libfprint` with the extracted source directory. See [BUILD.md](BUILD.md) for build details and a standalone USB test.

```bash
export LIBFPRINT_SRC=/path/to/libfprint
(
  set -e
  src="${LIBFPRINT_SRC:?}"
  patch -d "$src" -p1 < x9-led.patch
  meson setup "$src/build-x9" "$src" -Ddrivers=synaptics \
    -Ddoc=false -Dintrospection=false -Dgtk-examples=false
  ninja -C "$src/build-x9"
  meson test -C "$src/build-x9" --suite unit-tests
  mkdir -p build
  cp -L "$src/build-x9/libfprint/libfprint-2.so.2" build/libfprint-2.so.2
  sha256sum build/libfprint-2.so.2 > build/checksum
)
```

## Test without installing

```bash
bash x9-fprint test --both
```

The script calls `sudo` when needed. Wait for the first fingerprint prompt and use a finger you have **not enrolled**. Two seconds after the first check finishes, use an **enrolled finger** for the second check. For a single check, run `bash x9-fprint test`.

The script keeps temporary files under `/run`. On normal exit it removes the temporary configuration and restarts the service with its previous settings. A reboot clears any files left after a forced termination.

## Fingerprint enrollment

With the patch installed, use the usual `fprintd-enroll -f FINGER` command. To try the patched library temporarily, first run `fprintd-list "$(id -un)"` and choose an unused finger. Replace the example below with that finger.

```bash
bash x9-fprint test --enroll left-index-finger
```

**Successful enrollment saves a real fingerprint.** The helper restores the previous library after the command exits. The enrolled fingerprint remains available. The helper checks the current user's enrolled fingers and asks for confirmation before starting.

The LED turns green while the reader waits for a touch. A new enrollment stage triggers a 500 ms effect. A repeated stage triggers the one-second retry pattern. Wait for green before touching again. At 100% the driver waits for the reader's final confirmation. Cancelling stops the timer and returns the LED to idle.

## Install and uninstall

| Action | Command |
|---|---|
| Install and run one check | `bash x9-fprint install` |
| Verify after installation | `fprintd-verify` |
| Restore the system library | `bash x9-fprint uninstall` |

Testing, installing, and uninstalling restart `fprintd`. Wait for any other fingerprint operations to finish first. Uninstall any previous local build before testing or installing a new one.

The helper checks the build checksum, copies the library to `/usr/local/lib/x9-fprint/`, and creates the systemd drop-in `/etc/systemd/system/fprintd.service.d/90-x9-fingerprint-led.conf`. It sets `LD_LIBRARY_PATH` for `fprintd` alone. After restarting the service, it checks `/proc/<PID>/maps` to confirm that the process loaded the local library. The system package stays in place.

**Updates.** This local build includes only the Synaptics driver. Your package manager does not update it. When upgrading libfprint or fprintd, restore the system library, check patch compatibility, and rebuild. Use trusted sources because a system service loads the library.

## White power indicator

On the X9-15 Gen 1, white light can wash out the green and red LEDs. The helper enables white LED control when the model matches and `/sys/class/leds/tpacpi::power/brightness` exists. Reinstall the helper configuration along with the new library when upgrading from a previous build.

The driver writes `0` before the waiting or deletion effect. White stays off between enrollment touches. A timer restores steady white (`255`) after the final 500 ms or 1000 ms effect. Cancelling restores white immediately. During verification, the driver's suspend handler clears the scan indication and its resume handler restarts it if the reader is still waiting. The driver uses the normal awake brightness because the firmware can light the button even when sysfs reports zero. A custom off or dim setting will therefore return to steady white.

Deletion feedback is a Linux extension that reuses the match and miss profiles. It follows the reader's response, including the driver's existing success handling for missing prints. No additional delete requests are sent. Local validation errors and USB transport failures do not generate deletion effects.

## How it works

The power button shows both power and fingerprint status. On the tested X9, Linux exposes brightness through `/sys/class/leds/tpacpi::power/`. The Synaptics USB controller provides a separate way to control the fingerprint indicator. No BIOS changes or direct writes to embedded controller registers are required.

```text
fprintd-verify → fprintd → libfprint → Synaptics driver → USB fingerprint reader
```

For this reader, libfprint handles verification through the driver's `identify()` operation. The [patch](x9-led.patch) sends an `LED_EX2` command just before identification starts. As soon as the driver receives the result, it selects the corresponding effect, even if the finger is still on the sensor.

| Event | Windows profile | Effect |
|---|---:|---|
| Waiting for a finger | 1 | Steady green until the next LED event, with no fixed timeout |
| Enrollment stage advanced | 2 | Brief brightness change lasting 500 ms |
| Enrollment retry | 3 | Three flashes in one second, alternating every 166 ms |
| Match | 4 | Brief brightness change lasting 500 ms |
| No match or scan retry | 5 | Three flashes in one second, alternating every 166 ms |
| Delete succeeded or the print was already absent | 4 | 500 ms success effect |
| Reader rejected deletion | 5 | Three flashes in one second |
| Check interrupted before a result | 0 | Return to the normal power indicator |

The profiles come from the default table in [Synaptics Windows driver 6.0.19.1167](https://www.catalog.update.microsoft.com/Search.aspx?q=USB%5CVID_06CB%26PID_019D). In that version of `synaWudfBioUsb167.dll`, the table starts at file offset `0x107360`. Building and running the patch on Linux requires no Windows files.

Each USB command contains 125 bytes. The first byte is the command code `0x39`. The next four bytes hold the duration in milliseconds in little-endian order. Six 20-byte action records follow. The driver sends the packet to endpoint `0x01` and reads the reply from endpoint `0x81`. Status `0x0000` means the sensor accepted the LED command. The fingerprint result arrives separately.

Like Windows profile 1, the waiting command uses a zero duration. The LED stays green until a result, cancellation, or another LED command changes it. Applications can still time out. If the service crashes before clearing the LED, the light may stay on. The driver clears its `led_active` flag on the final result so that finishing the operation does not cut the effect short.

## Files to keep in Git

| File | Purpose |
|---|---|
| [readme.md](readme.md) | Project overview and usage |
| [BUILD.md](BUILD.md) | Build and diagnostic instructions |
| [x9-led.patch](x9-led.patch) | Changes to the libfprint Synaptics driver |
| [x9-fprint](x9-fprint) | Temporary testing, installation, and rollback |
| [x9-led.c](x9-led.c) | Standalone three-second green LED test without scanning fingerprints |

These five files are enough to rebuild the project. Leave the generated `build/` directory, compiled `x9-led` executable, upstream libfprint sources, and Windows driver files out of Git.
