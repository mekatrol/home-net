# Live BotClock mode control

## Available modes

| Mode | Purpose |
| --- | --- |
| `default` | Normal operation, equivalent to having no mode override. |
| `sleep` | Force the worker's sleep pose after pending digit work. |
| `wave` | Trigger a single wave. |
| `time` | Override the displayed hour and minute. |
| `date` | Run a one-time date change test. |
| `sky-day` | Show the daytime sky. |
| `sky-night` | Show the night sky. |
| `birds` | Show the daytime sky and start the birds immediately. |

## Using the mode file

The clock checks `~/.config/botclock/mode.conf` for content changes twice a
second. Changes do not require a restart and never change the Pi's system time.
For a different file, pass `--mode-file /path/to/file` when starting BotClock.

Create the directory first:

```sh
mkdir -p ~/.config/botclock
```

The examples write a temporary file in the same directory and rename it into
place, preventing a partial write from temporarily selecting default behaviour.
Blank lines and whole-line comments beginning with `#` are allowed. Missing,
invalid, unknown or incomplete files select default behaviour. Unknown or
repeated keys are invalid. Only the provisional Builder behaviours currently
implemented can be selected; this file does not provide unimplemented weather
or animations.

## default

`default` selects normal operation, just as if no mode override were set. The
clock uses local system time and its ordinary sky and animations. Removing the
mode file also selects default operation.

```sh
printf 'mode=default\n' > ~/.config/botclock/mode.tmp
mv ~/.config/botclock/mode.tmp ~/.config/botclock/mode.conf
```

## sleep

`sleep` forces the provisional sleep pose once outstanding digit work finishes.

```sh
printf 'mode=sleep\n' > ~/.config/botclock/mode.tmp
mv ~/.config/botclock/mode.tmp ~/.config/botclock/mode.conf
```

## wave

`wave` triggers one provisional wave when the file content changes. Select a
different mode before selecting `wave` again to retrigger it.

```sh
printf 'mode=wave\n' > ~/.config/botclock/mode.tmp
mv ~/.config/botclock/mode.tmp ~/.config/botclock/mode.conf
```

## time

`time` overrides the displayed hour and minute using a 24-hour `HH:MM` value;
seconds continue from the system clock. Changing the value lets the worker
rebuild the digits.

```sh
printf 'mode=time\ntime=12:34\n' > ~/.config/botclock/mode.tmp
mv ~/.config/botclock/mode.tmp ~/.config/botclock/mode.conf
```

## date

`date` tests a month and day in `MM-DD` format (February 29 is accepted). The
worker rebuilds the requested date, puts the ladder away, then rebuilds the
actual local date. Time remains driven by the system clock throughout. Change
the file contents to run another date test.

```sh
printf 'mode=date\ndate=12-04\n' > ~/.config/botclock/mode.tmp
mv ~/.config/botclock/mode.tmp ~/.config/botclock/mode.conf
```

## sky-day

`sky-day` shows the daytime sun and drifting cloud without changing the time or
date. It does not force the worker awake.

```sh
printf 'mode=sky-day\n' > ~/.config/botclock/mode.tmp
mv ~/.config/botclock/mode.tmp ~/.config/botclock/mode.conf
```

## sky-night

`sky-night` shows the moon and stars without changing the time or date. It does
not force the worker awake.

```sh
printf 'mode=sky-night\n' > ~/.config/botclock/mode.tmp
mv ~/.config/botclock/mode.tmp ~/.config/botclock/mode.conf
```

## birds

`birds` shows the daytime sky and starts both birds immediately without changing
the time or date. They seek available top digit bars and fly away if the worker
approaches. If no top bar is available, they wait until one appears. This mode
does not force the worker awake. Select another mode and then `birds` again to
restart the test.

```sh
printf 'mode=birds\n' > ~/.config/botclock/mode.tmp
mv ~/.config/botclock/mode.tmp ~/.config/botclock/mode.conf
```
