# ButtonWatcher
Part of my quest to make my TicWatch pro the device I want it to be. This is a hobby project I made for personal use and published here in case it helps someone. Mostly vibe coded and only tested on my specific watch, I can't guarantee that it will work for you and that it wont break something.

I'm open to suggestions on how to improve this.

ButtonWatcher is a root systemd service for AsteroidOS 3.0 (Qt 6) on the TicWatch Pro 2020. That reads the state of the lower button and publishes single, double and long press gestures on the system D-Bus as `org.asteroidos.ButtonWatcher`.

## Build and install
Cross-build with the Qt 6 nightly SDK, then install the generated .ipk on the watch with opkg.
