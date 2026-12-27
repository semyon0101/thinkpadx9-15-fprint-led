# ThinkPad X9-15 Gen 1, Synaptics 06cb:019d

Run the test from the project directory as a regular user.

```sh
bash x9-fprint test
```

For both outcomes, run `bash x9-fprint test --both`. Use an unenrolled finger for the first prompt and an enrolled finger for the second. The initial sudo prompt is separate.

For a real enrollment with the temporary library, see [Fingerprint enrollment](readme.md#fingerprint-enrollment). The enrolled print persists after the test.

The script keeps temporary files under `/run`. On normal exit it removes the temporary configuration and restarts the service with its previous settings. A reboot clears any files left after a forced termination.

Run `bash x9-fprint install` to keep the local build active or `bash x9-fprint uninstall` to restore the system library. Each command restarts fprintd. Wait for other fingerprint operations to finish first.

Only fprintd receives the custom `LD_LIBRARY_PATH`. **Updates.** This local build includes only the Synaptics driver. Your package manager does not update it. When upgrading libfprint or fprintd, restore the system library, check patch compatibility, and rebuild. Use trusted sources because a system service loads the library.

The patch sends USB `LED_EX2` commands during identification, enrollment, and deletion on Synaptics `06cb:019d`. The profiles come from the default table in [Synaptics Windows driver 6.0.19.1167](https://www.catalog.update.microsoft.com/Search.aspx?q=USB%5CVID_06CB%26PID_019D). In that version of `synaWudfBioUsb167.dll`, the table starts at file offset `0x107360`. Building and running the patch on Linux requires no Windows files. Each record occupies 124 bytes.

| Event | Record | Effect |
|---|---:|---|
| Check interrupted before a result | 0 | Return to the normal power indicator |
| Waiting for a finger | 1 | Steady green until the next LED event, with no fixed timeout |
| Enrollment stage advanced | 2 | Brief brightness change lasting 500 ms |
| Enrollment retry | 3 | Three flashes in one second, alternating every 166 ms |
| Match | 4 | Brief brightness change lasting 500 ms |
| No match or scan retry | 5 | Three flashes in one second, alternating every 166 ms |
| Delete succeeded or the print was already absent | 4 | 500 ms success effect |
| Reader rejected deletion | 5 | Three flashes in one second |

The driver starts the result profile when the reader reports the outcome. The reader handles the timing. Enrollment uses records 2 and 3, which are byte-for-byte identical to records 4 and 5. The driver schedules the next green light with a GLib timer and defers the USB command while the bulk endpoints are busy. Windows settings may vary with device configuration and driver version.

## White LED diagnostics

The helper adds `RuntimeDirectory=x9-fprint-led` and an `ExecStopPost` recovery command on the X9-15 Gen 1. While the patch controls the white LED, it keeps a marker at `/run/x9-fprint-led/white-off`. If fprintd exits with this marker present, systemd attempts to restore white. The helper does not change sysfs permissions. Without write access the driver can still send color commands.

Use `systemctl cat fprintd.service` to check the drop-in and `journalctl -u fprintd.service -b` to check for power LED write failures. To test color contrast, use `bash x9-fprint test --both` with the previous installation removed. The standalone USB test below only controls the color LED. Testing the deletion effect on a real print would remove it.

## Build

Use a clean source tree from [libfprint 1.94.100 at the tested revision](https://gitlab.freedesktop.org/libfprint/libfprint/-/tree/e7d5dff00aec813df43ed8d13dcd5b5e6ee1ca9b). Set `LIBFPRINT_SRC` to its absolute path and run these commands from the project directory.

```sh
set -e
src=${LIBFPRINT_SRC:?}
patch -d "$src" -p1 < x9-led.patch
meson setup "$src/build-x9" "$src" -Ddrivers=synaptics -Ddoc=false -Dintrospection=false -Dgtk-examples=false
ninja -C "$src/build-x9"
meson test -C "$src/build-x9" --suite unit-tests
mkdir -p build
cp -L "$src/build-x9/libfprint/libfprint-2.so.2" build/libfprint-2.so.2
sha256sum build/libfprint-2.so.2 > build/checksum
```

## Standalone USB test

This test requires libusb development files. It turns the LED green for three seconds without requesting a fingerprint scan. Run it while the reader is idle.

```sh
cc -Wall -Wextra -Werror x9-led.c -lusb-1.0 -o x9-led
sudo ./x9-led --test
```
