// Experimental LED_EX2 test only for the ThinkPad X9's 06cb:019d.
// Profile layout: github.com/vojtapl/synaTudorMiS/blob/main/rev/notes/led-ex2-default-profiles.md
#include <libusb-1.0/libusb.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

static int led(libusb_device_handle *dev, int waiting)
{
    unsigned char cmd[125] = {0x39}, reply[64];
    for (int i = 0; i < 6; i++)
        cmd[5 + i * 20 + 7] = 0x20;
    if (waiting) {
        // synaWudfBioUsb167 6.0.19.1167, initial table at file offset 0x107360.
        cmd[1] = 0xb8; cmd[2] = 0x0b; // Limit the waiting event to 3000 ms.
        cmd[5] = cmd[6] = 0xff;
        cmd[9] = 7;
        cmd[10] = cmd[13] = cmd[14] = 0x3c;
    }
    if (!dev)
        return fwrite(cmd, 1, sizeof cmd, stdout) != sizeof cmd;
    int n = 0;
    int r = libusb_bulk_transfer(dev, 0x01, cmd, sizeof cmd, &n, 1500);
    if (!r && n == sizeof cmd)
        r = libusb_bulk_transfer(dev, 0x81, reply, sizeof reply, &n, 1500);
    else if (!r)
        r = LIBUSB_ERROR_IO;
    if (r || n != 2) {
        fprintf(stderr, "USB %s (%d bytes)\n", libusb_error_name(r), n);
        return 1;
    }
    int status = reply[0] | (reply[1] << 8);
    fprintf(stderr, "%s status 0x%04x\n", waiting ? "waiting" : "idle", status);
    return status;
}

int main(int argc, char **argv)
{
    if (argc == 2 && !strcmp(argv[1], "--dry-run"))
        return led(NULL, 1) || led(NULL, 0);
    if (argc != 2 || strcmp(argv[1], "--test")) {
        fprintf(stderr, "Usage: %s --dry-run | --test\n", argv[0]);
        return 2;
    }
    int r = libusb_init(NULL);
    if (r) {
        fprintf(stderr, "libusb_init: %s\n", libusb_error_name(r));
        return 1;
    }
    libusb_device_handle *dev = libusb_open_device_with_vid_pid(NULL, 0x06cb, 0x019d);
    if (!dev) {
        fprintf(stderr, "Cannot open 06cb:019d\n");
        libusb_exit(NULL);
        return 1;
    }
    r = libusb_claim_interface(dev, 0);
    if (r)
        fprintf(stderr, "Claim: %s\n", libusb_error_name(r));
    else {
        r = led(dev, 1);
        if (!r) {
            sleep(3);
            r = led(dev, 0);
        }
        libusb_release_interface(dev, 0);
    }
    libusb_close(dev);
    libusb_exit(NULL);
    return r != 0;
}
