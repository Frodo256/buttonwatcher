# ButtonWatcher

A root systemd service for AsteroidOS 3.0 (Qt 6) that watches the TicWatch Pro
(catfish) lower button and publishes single, double and long press gestures on
the system D-Bus as `org.asteroidos.ButtonWatcher`.

Verified on the TicWatch Pro 2020 at `192.168.1.233` (2026-12-24).

## Hardware notes

On catfish the lower button is `multi_function_key` (GPIO 98), declared in the
kernel DTS (`common-8909.dtsi`) with `linux,code = <139>` (`KEY_MENU`). It shows
up as the only key on `/dev/input/event2` (`gpio-keys`); the touchscreen is
`event1` and the upper power key is `event0` (`qpnp_pon`). AsteroidOS maps
keycode 139 to `MenuKB` in `keys.kmap`, but the lower button has no assigned
function on this installation.

ButtonWatcher reads `/dev/input/event2` passively (`O_RDONLY | O_NONBLOCK`, no
`EVIOCGRAB`), so other evdev clients are unaffected. If the configured device is
missing, it falls back to scanning `/dev/input/event*` for a device reporting
the same keycode.

## Gestures

| Gesture | Signal | Detection |
| --- | --- | --- |
| Single press | `SinglePress()` | One press/release, no second press within 350 ms |
| Double press | `DoublePress()` | Second press starts within 350 ms of the previous release; emitted on the second release |
| Long press | `LongPress()` | Button held for 700 ms or longer; cancels a pending single/double press |

Auto-repeat events (`value == 2`) are ignored, and a release without a matching
press (e.g. button held during boot) is ignored. A triple press produces
`DoublePress()` followed by `SinglePress()`.

Every gesture is additionally emitted as `Gesture(QString name)` with values
`singlepress`, `doublepress` or `longpress`. Timings can be overridden with
`--long-press-ms` and `--double-press-ms`.

Gesture logging is disabled by default to avoid journal writes on battery power.
Enable it for debugging with `QT_LOGGING_RULES=buttonwatcher.gesture.debug=true`.

## D-Bus API

- Service: `org.asteroidos.ButtonWatcher`
- Object path: `/org/asteroidos/ButtonWatcher`
- Interface: `org.asteroidos.ButtonWatcher`
- Methods: `Device() -> QString`, `KeyCode() -> int`
- Signals: `SinglePress()`, `DoublePress()`, `LongPress()`, `Gesture(QString)`

The system D-Bus policy allows any local user to receive signals and call the
methods, so unprivileged apps can subscribe directly. Watch gestures from the
watch with:

```sh
dbus-monitor --system "type='signal',sender='org.asteroidos.ButtonWatcher'"
```

Or with `gdbus`:

```sh
gdbus monitor --system --dest org.asteroidos.ButtonWatcher
```

## Installed files

- `/usr/sbin/buttonwatcher`
- `/usr/lib/systemd/system/buttonwatcher.service`
- `/etc/dbus-1/system.d/org.asteroidos.ButtonWatcher.conf`

## Build and install

Build with the Qt 6 cross-compile SDK:

```sh
source "$HOME/oecore-x86_64-qt6/environment-setup-armv7vehf-neon-oe-linux-gnueabi"
unset LD_LIBRARY_PATH
cmake -S . -B build-qt6 -DCMAKE_INSTALL_PREFIX:PATH=/usr \
  -DCMAKE_PROGRAM_PATH="$SDKTARGETSYSROOT/usr/bin"
cmake --build build-qt6 --target package
scp build-qt6/buttonwatcher-0.1.0.ipk ceres@192.168.1.233:/home/ceres/ipks/
ssh -t ceres@192.168.1.233 "sudo opkg install --force-reinstall /home/ceres/ipks/buttonwatcher-0.1.0.ipk"
ssh ceres@192.168.1.233 "sudo systemctl enable --now buttonwatcher.service"
```

Check the service log with `journalctl -u buttonwatcher.service -f`. Reload D-Bus
(`sudo systemctl reload dbus`) if the policy file is installed without a reboot.

## Options

`/usr/sbin/buttonwatcher --help` prints:

```
Usage: buttonwatcher [--device /dev/input/event2] [--keycode 139]
                     [--long-press-ms 700] [--double-press-ms 350]
```

If the evdev device later disappears or fails on read, the service resets any
in-progress gesture and reconnects with exponential backoff (0.5 s to 8 s) to
avoid repeated wakeups while the device is absent.

## Power usage

The service is entirely event-driven: it blocks in `epoll` on a single evdev fd
(`/dev/input/event2`, which carries only the lower button), the system D-Bus
connection and the signal self-pipe. No polling, no periodic work, and no timers
are armed while idle. Gesture timers use `Qt::CoarseTimer` so the kernel can
batch wakeups, and per-gesture journal logging is off by default. On suspend the
process is frozen; gesture timing uses `CLOCK_MONOTONIC` so suspend/resume does
not create spurious events. Measured idle cost on the watch: ~110 ms CPU over
9 minutes, ~528 KB private RSS.
