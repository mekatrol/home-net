# Live BotClock mode control

## Overview

The clock checks `~/.config/botclock/mode.conf` for content changes twice a
second. The file affects the clock application only; it never changes the Pi's
system time. Changes do not require a restart. Missing, invalid, unknown or
incomplete files select normal behaviour. To avoid a temporary default while
editing, write a temporary file in the same directory and rename it into place.

```sh
# Create bot config directory and set default mode
mkdir -p ~/.config/botclock
printf 'mode=default\n' > ~/.config/botclock/mode.tmp
mv ~/.config/botclock/mode.tmp ~/.config/botclock/mode.conf
```

For a different file, pass `--mode-file /path/to/file` when starting BotClock.
Only the provisional Builder behaviours currently implemented can be selected;
this file does not provide unimplemented weather or animations.

## Sleep

```sh
printf 'mode=sleep\n' > ~/.config/botclock/mode.tmp
mv ~/.config/botclock/mode.tmp ~/.config/botclock/mode.conf
```

`sleep` forces the provisional sleep pose once outstanding digit work finishes.
`wave` triggers one provisional wave when the file content changes. Select a
different mode before selecting `wave` again to retrigger it. To set the
displayed hour and minute (seconds continue from the system clock):

## Time

```sh
printf 'mode=time\ntime=12:34\n' > ~/.config/botclock/mode.tmp
mv ~/.config/botclock/mode.tmp ~/.config/botclock/mode.conf
```

Changing that time again lets the worker rebuild the digits. To test the date,
set a month and day in `MM-DD` format (February 29 is accepted):

## Date

```sh
printf 'mode=date\ndate=12-04\n' > ~/.config/botclock/mode.tmp
mv ~/.config/botclock/mode.tmp ~/.config/botclock/mode.conf
```

The worker rebuilds the requested date, puts the ladder away, then rebuilds the
actual local date. The time remains driven by the system clock throughout.
Change the file contents to run another date test.

## Effects

To test the sky and birds without changing the displayed time or date, use one
of these values in `mode.conf`:

- `mode=sky-day` shows the daytime sun and drifting cloud.
- `mode=sky-night` shows the moon and stars.
- `mode=birds` shows the daytime sky and starts both birds immediately. They
  seek available top digit bars and fly away if the worker approaches. If no
  top bar is available they wait until one appears.

For example:

```sh
printf 'mode=birds\n' > ~/.config/botclock/mode.tmp
mv ~/.config/botclock/mode.tmp ~/.config/botclock/mode.conf
```

Select another mode and then `birds` again to restart the bird test. Sky test
modes do not force the worker awake or change the time and date animations.
To return to real time and ordinary behaviour immediately:

```sh
printf 'mode=default\n' > ~/.config/botclock/mode.tmp
mv ~/.config/botclock/mode.tmp ~/.config/botclock/mode.conf
```
