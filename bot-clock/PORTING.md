# BotClock development status

BotClock runs on the tested Raspberry Pi Model B+ (ARMv6) using an RGB565 Linux
framebuffer. The current Builder scene displays a worker, carries digit bars
when the time changes, has a provisional sleeping pose and waves on tap. The
touch device is optional. Runtime mode controls are described in
[MODE_TESTING.md](MODE_TESTING.md).

The Builder scene also has a drifting cloud, a sun or moon, stars, and birds that
perch on digit bars. Day and night follow the local clock and the Builder sleep
schedule; sunrise, sunset, moon phase and weather are not yet location-based.

The application remains in development. The worker's idle activities and
transitions, live weather, extra faces, alarms, settings,
audio and web interface are not complete. Frame rate and long-term reliability
have not been measured. The framebuffer device and systemd service paths must
be checked for each installation; see [README.md](README.md).
