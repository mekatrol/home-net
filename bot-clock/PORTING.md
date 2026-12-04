# BotClock development status

BotClock runs on the tested Raspberry Pi Model B+ (ARMv6) using an RGB565 Linux
framebuffer. The current Builder scene displays a worker, carries digit bars
when the time changes, has a provisional sleeping pose and waves on tap. The
touch device is optional. Runtime mode controls are described in
[MODE_TESTING.md](MODE_TESTING.md).

The application remains in development. The worker's idle activities and
transitions, weather and sky effects, birds, extra faces, alarms, settings,
audio and web interface are not complete. Frame rate and long-term reliability
have not been measured. The framebuffer device and systemd service paths must
be checked for each installation; see [README.md](README.md).
