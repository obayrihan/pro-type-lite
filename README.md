# Pro Type Lite

A lightweight native Windows utility for the original Razer Pro Type. Monitor its battery over Bluetooth or the 2.4 GHz receiver (`1532:0249`) and remap keys using an interactive keyboard. It has a normal resizable window and taskbar entry. No account, service, network connection or administrator rights are needed.

Download **ProTypeLite-Setup.exe** from the [latest release](https://github.com/obayrihan/pro-type-lite/releases/latest). The installer selects the native build for Windows on Arm or Intel and AMD PCs. It installs for your account and adds a Start menu shortcut. Portable ARM64 and x64 executables are also available. The builds are unsigned.

![Pro Type Lite showing the 3D keyboard and saved key mappings](docs/screenshots/key-mappings.png)

| Bluetooth battery status | 2.4 GHz receiver diagnostics |
| --- | --- |
| ![Device details showing a Bluetooth battery reading](docs/screenshots/bluetooth-details.png) | ![Device details showing charging status and diagnostics over the receiver](docs/screenshots/receiver-details.png) |

## Inspect the keyboard

Scroll over the keyboard to tilt it between 0° and 48°. **Top view** gives a straight overhead view. **3D view** returns to the default 24° view. You can select keys in either view. Some secondary legends hide at steep angles or small window sizes to keep the main labels legible.

Pro Type Lite builds the case, switch housings and sculpted keys as a 3D mesh, then caches the rendered view. The white glow is part of the rendering and does not change the keyboard’s lighting. The model approximates the original US Pro Type from the supplied photos, [Razer’s product photography](https://www.razer.com/mena-en/gaming-keyboards/razer-pro-type) and [RTINGS’ review photos](https://www.rtings.com/keyboard/reviews/razer/pro-type). It does not include the Ultra wrist rest.

## Remap a key

1. Click the source key, then the destination key. The source turns blue and the destination turns lavender.
2. Open **To** to pick a media or browser action or disable a key. **From** also lists keys outside the drawn layout.
3. Choose **Save mapping**. Turn on **Remapping** to activate your assignments.
4. Click a saved assignment to edit it or the trash icon to remove it. Preferences can clear all assignments.

**Remapping affects all keyboards**, including the laptop keyboard, even when the receiver is unplugged. Minimize to keep mappings active. By default, closing the window keeps the app and mappings active in the tray. Choose **Exit** from the tray menu to end the session. The app remembers the switch and rules for the next launch. If a mapping causes trouble, use the mouse to turn the switch off or exit from the tray.

The layout shows US key labels. Windows handles the active input language. The editor supports one key to one key, including separate left and right modifiers and both Enter keys. Fn stays in the keyboard firmware. Elevated apps, raw input, secure screens and some system shortcuts may bypass remapping. The app does not store typed input or write mappings to the keyboard.

## Battery

The app refreshes every minute, after a device change or wake, and on **F5** or the refresh button. **Device details** shows the last check, the two replies and the active font. If the level is unavailable, wake the keyboard, check the receiver and refresh. An unavailable or invalid reply is never shown as a flat battery.

Pro Type Lite checks the receiver identity, HID usage and report length on MI_00. It issues only the battery and charging queries, checks their command, status, transaction ID and checksum, and rounds the 0–255 reading to a percentage. The display is an estimate based on the receiver's value. Protocol references include [BatteryTray](https://github.com/qu1ncky/BatteryTray/blob/main/src/providers/razer_peripheral.rs) and [the OpenRazer device discussion](https://github.com/openrazer/openrazer/issues/1238).

## Preferences and local files

- The low-battery alert flashes the taskbar once on crossing the selected threshold. The default is 15%.
- **Open at sign-in** is initially off. When enabled it adds a per-user Windows Run entry and starts minimized. Turn it off before moving or deleting the executable.
- For compatibility with Cosynapse, settings live in `%LOCALAPPDATA%\Cosynapse\settings.txt`. To reset them manually, quit and rename that file.
- The app uses Segoe UI Variable on Windows 11. Without it, it loads a local `SF-Pro.ttf` beside the executable or in Downloads, then checks installed SF families. The Apple font stays outside the distributed app. The fallback is [Inter](https://github.com/rsms/inter/releases/tag/v4.1), included under the [SIL Open Font License](assets/Inter/LICENSE.txt). Keycap legends use the supplied Titillium Web Regular face, distributed under the [SIL Open Font License](assets/TitilliumWeb/OFL.txt). The title bar and system icons are native Windows elements.

## Build and verify

The source uses C++20, Win32, Direct2D, DirectWrite and the Windows HID APIs. Close the running app before replacing the executable. From PowerShell 7 on Windows, run the following command to download the pinned LLVM-MinGW compiler into a temporary cache, verify its hash, build both targets and run tests.

```powershell
.\build.ps1 -FetchToolchain -Test
```

Use `-CompilerBin` to point to an existing LLVM-MinGW bin directory. Select `-Target arm64` or `-Target x64` to build one version. Use `-Live` to include a real receiver query. Test files and rendered window previews go to `build`. The tests use simulated keystrokes with a mock output and register a Windows hook with no bindings. They never type into other apps or modify your saved mappings.

Build both architectures before compiling the installer with Inno Setup 7.

```powershell
ISCC.exe installer/ProTypeLite.iss
```
