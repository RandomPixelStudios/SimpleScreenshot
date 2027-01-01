# SimpleScreenshot

Screenshots, annotations and screen recording for Arch Linux and Ubuntu. Written in C++20 with Qt 6.
The interface is available in English and German.

![Workspace](docs/workspace.png)
![Editor](docs/editor.png)

## Features

- **Capture:** region with magnifier, window, full screen, last region, delay, scrolling content (X11), text, colours
- **Edit:** arrow, line, rectangle, ellipse, pen, highlighter, text, speech bubble, numbered steps, magnifier, blur, pixelate,
  spotlight, inserted images, crop, rotate, flip, resize. Annotations stay editable after saving.
- **Effects:** gradient background, shadow, thin line or torn paper as a frame, watermark
- **Video:** MP4 with system or microphone sound; trim, mute, change speed, convert to GIF
- **Workspace:** folders, search, drag and drop into other programs, join images, pin images to the screen
- **Documents:** turn captures into a step-by-step guide as PDF, web page or ODT (LibreOffice, Word)
- **Share:** clipboard, email, print, export as PNG, JPG, WebP and PDF
- **Shortcuts:** every shortcut can be changed in the settings, with search and conflict check
- Dark and light appearance, tray icon

## Install

Updates arrive with your normal system updates.

**Ubuntu 24.04**

```sh
sudo curl -fsSLo /usr/share/keyrings/randompixelstudios.gpg https://randompixelstudios.github.io/repositoryservices/randompixelstudios.gpg
echo "deb [signed-by=/usr/share/keyrings/randompixelstudios.gpg] https://randompixelstudios.github.io/repositoryservices/apt ./" | sudo tee /etc/apt/sources.list.d/randompixelstudios.list
sudo apt update && sudo apt install simplescreenshot
```

**Arch Linux**

```sh
curl -fsSL https://randompixelstudios.github.io/repositoryservices/randompixelstudios.asc | sudo pacman-key --add -
sudo pacman-key --lsign-key A618CCE0569DE5E250336A9CC42B2AB93BFBAF64
printf '\n[randompixelstudios]\nServer = https://randompixelstudios.github.io/repositoryservices/arch\n' | sudo tee -a /etc/pacman.conf
sudo pacman -Syu simplescreenshot
```

Already using the [Random Pixel Studios repository](https://github.com/RandomPixelStudios/repositoryservices)?
Then only the last line is needed.

## Usage

Default keys, all of them can be changed under Settings → Shortcuts:

| Key | Action |
|---|---|
| Print | Region (click selects the window, Enter the whole monitor, Esc cancels) |
| Shift+Print | Window |
| Ctrl+Print | Full screen |
| Ctrl+Shift+Print | Last region |
| Super+Print | Start/stop recording |

Every command also works in the terminal and for custom desktop shortcuts:
`simplescreenshot region | window | full | repeat | scroll | record | ocr | color | clipboard | pin | show | settings | edit FILE | quit`

## X11 and Wayland

| | X11 | Sway | Other Wayland desktops (not yet tested) |
|---|---|---|---|
| Window | click in the selection | click in the selection | dialog of the desktop |
| Video | region, window or monitor | region, window or monitor | monitor or window through the dialog of the desktop |
| Scrolling capture | yes | no | no, Wayland does not allow controlling other windows |
| Shortcuts | direct | direct | through the portal, otherwise set them in the system settings |

**Sway** needs `grim`, for videos also `wf-recorder`. While SimpleScreenshot runs, its global shortcuts replace bindings
for the same keys in your Sway config (for example `bindsym Print exec grim`). To start it with Sway, add
`exec simplescreenshot --background` to the config.

**Other desktops** need their portal: `xdg-desktop-portal-gnome`, `-kde`, `-hyprland` or `-wlr`.

## Privacy

Nothing is uploaded. To keep annotations editable, the **original without blurring** is stored in
`~/.local/share/simplescreenshot/edits/`, readable only by you. The saved picture itself does not contain it.

## Build from source

```sh
# Ubuntu
sudo apt install g++ cmake ninja-build dpkg-dev file qt6-base-dev libqt6svg6-dev libxcb1-dev libxcb-xtest0-dev
cmake -S . -B build -G Ninja -DCMAKE_INSTALL_PREFIX=/usr && cmake --build build
ctest --test-dir build --output-on-failure
(cd build && cpack) && sudo apt install ./build/simplescreenshot_*.deb

# Arch
sudo pacman -S --needed base-devel cmake ninja
cd packaging/arch && makepkg -si
```

## Releasing

Raise the version in `CMakeLists.txt` and `packaging/arch/PKGBUILD`, update `docs/release-notes.md`, then push a tag
such as `v1.0.1`. The packages are built, released and picked up by the package repositories within about an hour.

## License

[MIT](LICENSE)
