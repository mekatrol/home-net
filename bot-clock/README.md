# BotClock

BotClock is a work-in-progress native Linux clock. Its provisional Builder
scene has a worker who carries digit bars, sleeps, and waves, with a local-time
animated sky and birds. Weather, additional
animations, faces, settings, alarms and the web interface are not yet complete.

## Hardware

The current installation was built on a Raspberry Pi Model B+ Rev 1.2 (ARMv6,
512 MB RAM), running 32-bit Raspberry Pi OS Lite. Its display uses `fb_ili9340`
at 320 × 240 and an STMPE610 resistive touchscreen. The board was configured
using the `pitft28-resistive` overlay; this is not proof that a different board
with similar markings uses the same wiring. Verify its controller and pinout
against its documentation before enabling the overlay. Device numbers can
change between boots.

## Install the operating system

1. Use [Raspberry Pi Imager](https://www.raspberrypi.com/software/) to write
   Raspberry Pi OS Lite (32-bit). Select a device and OS compatible with the
   actual Pi. Enable SSH, set the hostname, username and password, and choose
   `Australia/Sydney` in Imager's OS customisation. The instructions below
   assume the username is `pi`.
2. Connect the display with the Pi powered off, connect Ethernet, power on,
   and connect using `ssh pi@<pi-hostname>` (or use the Pi's IP address).
3. Install the build and diagnostic tools:

   ```sh
   sudo apt update
   sudo apt full-upgrade -y
   sudo apt install -y build-essential cmake git pkg-config fbset evtest
   sudo timedatectl set-timezone Australia/Sydney
   ```

   Check free space with `df -h /`. The tested system was ARMv6; avoid
   ARMv7-only compiler flags. No desktop environment is required.

## Configure and verify the display

First inspect the overlay documentation installed on the Pi:

```sh
dtoverlay -h pitft28-resistive
```

Only continue with this overlay if the actual hardware is compatible and the
installed documentation supports the parameters. The Pi's overlay help and
`/boot/firmware/overlays/README` (or `/boot/overlays/README`) are authoritative
for its installed firmware; see also the [Raspberry Pi overlay reference](https://github.com/raspberrypi/firmware/blob/master/boot/overlays/README).

Find the active boot configuration, make a backup, and edit it:

```sh
if [ -f /boot/firmware/config.txt ]; then
  BOOT_CONFIG=/boot/firmware/config.txt
else
  BOOT_CONFIG=/boot/config.txt
fi
sudo cp -a "$BOOT_CONFIG" "$BOOT_CONFIG.botclock-backup"
sudo nano "$BOOT_CONFIG"
```

Inspect existing SPI and display settings before adding a second overlay. On
the tested installation, the following under an `[all]` section worked:

```ini
[all]
dtparam=spi=on
dtoverlay=pitft28-resistive,rotate=90,speed=16000000,fps=30
```

Save and reboot with `sudo reboot`. If needed, restore the backup using the
appropriate path, for example:

```sh
sudo cp -a /boot/firmware/config.txt.botclock-backup /boot/firmware/config.txt
sudo reboot
```

After reconnecting, identify the TFT rather than assuming its number:

```sh
cat /proc/fb
for f in /sys/class/graphics/fb*; do
  echo "=== $f ==="
  cat "$f/name" "$f/virtual_size"
done
fbset -fb /dev/fb1 -i  # substitute the TFT device you identified
dmesg | grep -Ei 'stmpe|touch|pitft|ili934|spi|fb'
```

The tested framebuffer is `/dev/fb1`, `fb_ili9340`, 320 × 240, RGB565. The
native backend currently accepts RGB565 only and checks the framebuffer format
before writing. Do not point it at an HDMI framebuffer unintentionally.

Check touch using `cat /proc/bus/input/devices` and `sudo evtest`. If STMPE610
is detected in `dmesg` but `stmpe-ts` is absent, try `sudo modprobe stmpe_ts`.
If this makes touch work, load it at boot:

```sh
echo stmpe_ts | sudo tee /etc/modules-load.d/botclock-touch.conf
```

Touch is optional; the clock runs without it. A single tap sends the worker
toward that horizontal position after any pending clock-bar changes. The worker
returns to the most recently tapped position after later time changes. A double
tap toggles the hour format. Touch uses the rotated display�s ABS_Y axis, calibrated from edge readings
on the existing clock. Other installations may need different calibration. Display and touch
drivers must not compete with a separate userspace SPI driver.

## Build and run

Copy this directory to `~/projects/botclock` on the Pi, preserving its directory
structure, or clone the repository and copy this subdirectory there. The fixed
paths in the supplied service assume that location and the `pi` account.

```sh
cd ~/projects/botclock
cmake -S . -B build-botclock -DBUILD_TESTING=ON -DCMAKE_BUILD_TYPE=Release
cmake --build build-botclock -j2
ctest --test-dir build-botclock --output-on-failure
./build-botclock/botclock --framebuffer /dev/fb1
```

Replace `/dev/fb1` with the positively identified TFT device. `pi` needs access
to the framebuffer (`video` group) and, for touch, the input device (`input`
group). The program defaults to Australia/Sydney unless `TZ` is set; Linux
system time and operating-system time synchronisation are used. Ctrl+C stops a
foreground instance. A colour diagnostic is available as
`./build-botclock/botclock-display-test /dev/fb1`.

Runtime modes can test the daytime sky, night sky, birds, sleep, wave, time
and date without restarting. For example, set `mode=birds` in the mode file
to start the birds immediately. See [MODE_TESTING.md](MODE_TESTING.md) for
commands and details. These modes do not change the system clock.

## Start on boot

Review [systemd/botclock.service](systemd/botclock.service). It assumes the
`pi` user, `/home/pi/projects/botclock`, and `/dev/fb1`; change these if your
installation differs. The program runs as `pi`, not root. The service retries
after failure, which allows time for the framebuffer to appear during boot.

```sh
cd ~/projects/botclock
sudo install -m 644 systemd/botclock.service /etc/systemd/system/botclock.service
sudo systemctl daemon-reload
pkill -x botclock || true  # stop a manually started copy
sudo systemctl enable --now botclock.service
systemctl status botclock.service --no-pager
journalctl -u botclock.service -n 30 --no-pager
```

Disable automatic startup with `sudo systemctl disable --now botclock.service`.
After rebuilding the program, use `sudo systemctl restart botclock.service` to
load the new executable. Mode-file changes do not require a restart.

## Update an existing clock over SSH

Once the service is installed, run an update from this directory on your
computer. The scripts copy the project files to the clock, build and run the
tests there, then restart `botclock.service` and check that it is active. The
build starts clean so preserved archive timestamps cannot leave an old executable
in place. A
failed copy, build or test stops the update before the restart. Existing remote
files that are no longer in the project are not deleted. The scripts use separate SSH connections for the build and service restart,
and default to the private key `~/.ssh/botclock_codex`. SSH key
authentication must already be configured on the device. An encrypted key may
ask for its passphrase; load it into an SSH agent to avoid that prompt. SSH and
tar are required locally, and tar and CMake are required on the device. The account must have sudo permission
to restart `botclock.service`; the restart prompts for its password if needed.

On Windows PowerShell:

```powershell
.\update-clock.ps1
# Optional: specify the SSH destination, remote project path and private key.
.\update-clock.ps1 -TargetHost pi@bot-clock.lan -RemoteDirectory /home/pi/projects/botclock -IdentityFile "$HOME/.ssh/botclock_codex"
```

On Linux or macOS:

```sh
sh ./update-clock.sh
# Optional arguments: SSH destination, remote project path, private key.
sh ./update-clock.sh pi@bot-clock.lan /home/pi/projects/botclock ~/.ssh/botclock_codex
```

The defaults match the supplied service. If you change the remote project
path, update the installed service's `WorkingDirectory` and `ExecStart` to
match. The scripts do not install or modify the service.

If the clock does not appear after a reboot, check the service and display:

```sh
systemctl status botclock.service --no-pager
journalctl -u botclock.service -b -n 80 --no-pager
cat /proc/fb
```

If systemd reports that `botclock.service` could not be found, install and
enable it using the commands above. Installing the service requires sudo; a
manual launch alone does not enable startup after reboot. Confirm that the
framebuffer listed in `/proc/fb` matches the device in the service file.

For the existing `bot-clock.lan` installation, the SSH key may have a
non-default name. If it is not configured in your SSH client, specify it
explicitly, for example `ssh -i ~/.ssh/botclock_codex pi@bot-clock.lan`.

## Display a message

Write a single line to `~/.config/botclock/message.txt`. The clock checks this
file twice a second, independently of the mode file. For example:

```sh
mkdir -p ~/.config/botclock
printf "%s\n" "Happy Birthday" > ~/.config/botclock/message.txt
```

Letters are displayed as uppercase 14-segment characters; digits, spaces,
hyphens, apostrophes and commas are supported. Longer messages scroll, up to
256 characters. Remove or empty the file to clear the message. Use
`--message-file path` to choose a different file.
