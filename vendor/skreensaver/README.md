# Skreensaver 0.2.3

Skreensaver brings 14 MusiK visualizers to KDE Plasma 6 on Wayland. Choose a visualizer, rotate through effects, or let the animation respond to music playing on your system.

## Install on Arch Linux

From the extracted Skreensaver directory, build and install for your user account.

```bash
sudo pacman -S --needed base-devel cmake qt6-base qt6-wayland wayland wayland-protocols libglvnd
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX="$HOME/.local"
cmake --build build --parallel
cmake --install build
```
then copy build directory's skreensaver to where you want it.
Alternatively you can just run

```
chmod +x ./install.sh
./install.sh
```
and it does all of the upper and installs it under ~/.local/bin.

For audio-reactive visuals, install `libpulse` to provide `parec`. Audio capture works with PulseAudio or PipeWire's PulseAudio server.

```bash
sudo pacman -S --needed libpulse
```

## Use Skreensaver

1. Open **Skreensaver** from the application menu or run `~/.local/bin/skreensaver`.
2. Pick a **Visualizer**, or select **Random** to choose one at each start. Enable **Switch visualizers automatically** and set the **Switch interval** (1–3600 seconds) to rotate through effects. All displays switch together.
3. Choose **Preview** to try the current settings immediately. Press Esc to close the preview.
4. Select **Enable automatic screensaver**, set the **Idle timeout**, and click **Apply**. The default is 300 seconds. Use 5 seconds for a quick test. Applying the settings updates the timer immediately and enables startup at subsequent Plasma logins.

When KWin reports that the idle timeout has elapsed, Skreensaver opens on each display. Mouse movement or keyboard input dismisses it. Plasma controls screen locking and display power management. To see the animation before the screen locks or turns off, set a shorter idle timeout in Skreensaver. Locking the session closes the animation.

**React to system audio** listens to the default output during a preview or screensaver session. Music from a browser or player drives the animation, and Golden Torus responds to its frequency spectrum. Audio is analyzed in memory. During silence, the visuals use an internal pulse. Skreensaver selects the default output each time a session starts.

**Close** hides the settings window and leaves the timer running. The system tray menu provides **Settings**, **Preview** (using the saved preferences), and **Quit**. When upgrading, quit the running version before launching the new one.

To disable automatic activation, clear **Enable automatic screensaver** and click **Apply**. With the default XDG paths, preferences are stored in `~/.config/Skreensaver/Skreensaver.conf`.

## Windows audio
Enable **React to system audio** and start Preview while audio plays on the default Windows playback device. Windows uses native WASAPI loopback; parec is not required. Check the terminal for WASAPI startup or capture errors.
