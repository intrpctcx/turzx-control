# TURZX Control

Open-source Windows app for the **TURZX 2.8" round USB screen** (USB `1CBE:0028`, 480 × 480), written in C++.
You don't need the official software: this app talks to the screen directly over USB.

- **`TurzxControl.exe`**: the desktop app (live preview, drag-and-drop Designer, search, tray icon)
- **`turzx-cli.exe`**: the same engine on the command line (scripts, scheduled tasks)

No dependencies and nothing to install. Everything uses parts of Windows (WinUSB, GDI+, CNG, PDH).
The screen already uses Microsoft's **WinUSB** driver (it shows up as `TURZX1.0` in Device Manager), so you don't need Zadig or any other driver.

![Designer](docs/designer.png)

## Download

Get `TurzxControl.exe` from the [latest release](../../releases/latest), put it in a folder of its own and run it.
The app finds the screen by itself and retries every 2 seconds if it is unplugged.

> Only one program can drive the screen at a time: close any other app that uses it.

## What it can show

| Page | What the screen shows |
|---|---|
| **Dashboard** | Time, date, CPU / GPU / RAM rings, GPU temperature (NVIDIA), network speed, disk space |
| **Image / GIF** | PNG, JPG, BMP, TIFF or animated GIF. Fill the screen, show the whole picture, or stretch it |
| **Text** | Your own text, sized automatically, with live data such as `{time}` or `{cpu}%` |
| **Designer** | Your own screen, built by dragging widgets around (see below) |

Click a page to send it to the screen right away (a dot marks the one being shown).
**Screen & settings** has brightness, screen off, orientation (0/90/180/270°), frames per second, JPEG quality and startup options.
Closing the window keeps the app running in the notification area. Use **Quit** to stop it, and the screen goes back to its built-in display.

## Designer

Build your own screen, and the result shows up live on the device while you edit.

- **15 widget types**: text, ring gauge, needle dial, progress bar, graph (line, area or bars), stat tile, analog clock, image / GIF, icon (100+ symbols), rectangle, circle, polygon / star, line, calendar and CPU cores.
- **Drag and drop**: drag widgets from the *Add* tab onto the screen, move them, and resize them with the 8 handles. Hold Shift to keep the ratio and Alt to turn snapping off.
- **Smart guides** snap to the screen center and edges and to other widgets. A 10 px grid is also available.
- **Properties for everything**: position, size, rotation, opacity, colors, fonts, gradients, shadows, glow, segments, ticks, numbers and more. Drag a number box sideways to change it, or scroll the mouse wheel over it.
- **Live data everywhere**: any widget can show CPU, GPU, RAM, temperatures, clocks, network, disk I/O, battery, uptime, per-core load and more.
- **Layers**: reorder, hide or lock widgets. Select several with Ctrl+click or by dragging a box around them, then align or distribute them.
- **Undo / redo**, copy / paste, duplicate, right-click menu and keyboard shortcuts.
- **Background**: solid color, radial or linear gradient, or a picture with fill / fit / stretch and darkening.
- **8 templates** to start from: System monitor, Big clock, Stat tiles, GPU focus, Analog clock, Minimal, Calendar and Blank.
- Layouts are saved automatically as plain `.ini` files in `layouts\`. Drop a `.ini` on the window to open it.

### Search with assist (Ctrl+K)

Press **Ctrl+K** (or `/`) anywhere and type what you want, in plain words:

| You type | You get |
|---|---|
| `red cpu gauge` | a red ring gauge already bound to CPU usage |
| `big blue download graph top` | a large blue network graph at the top of the screen |
| `gpu temprature` | GPU temperature widgets (typos are fine) |
| `clok` | digital and analog clocks |
| `heart icon` | heart icons |
| `brightness 40` | sets the brightness to 40 % |
| `template` | the layout templates |

While you type, the search:

- **completes the word** in gray (press Tab to accept it);
- **suggests words to add** as chips (colors, sizes, places, data);
- **ranks results** by what you most likely mean, combining a widget, a data source, a color, a size and a place.

The same search picks the data for a gauge or graph, and the icon for an icon widget.

### Keyboard shortcuts (Designer)

| Keys | Action |
|---|---|
| Ctrl+K or / | Search and add anything |
| Ctrl+Z / Ctrl+Y | Undo / redo |
| Ctrl+C / Ctrl+V / Ctrl+X / Ctrl+D | Copy / paste / cut / duplicate |
| Delete | Delete the selection |
| Arrows (Shift: ×10) | Nudge by 1 px |
| [ and ] | Send to back / bring to front |
| Ctrl+L / Ctrl+H | Lock / hide |
| Ctrl+A, Esc | Select all, deselect |
| G | Toggle the grid |

## Live data variables

Usable in any text (Text page, Designer texts, gauge labels...). They update live.

| Topic | Variables |
|---|---|
| Time | `{time}` `{time_s}` `{time12}` `{hh}` `{mm}` `{ss}` `{date}` `{date_iso}` `{date_long}` `{date_full}` `{weekday}` `{weekday_short}` `{month_name}` `{month_short}` `{day_num}` `{month_num}` `{year}` |
| CPU | `{cpu}` `{cpu_mhz}` `{cpu_ghz}` `{cores}` `{core0}`...`{coreN}` `{acpi_temp}` `{cpu_name}` |
| RAM | `{ram}` `{ram_used}` `{ram_total}` `{ram_free}` |
| GPU (NVIDIA) | `{gpu}` `{gpu_temp}` `{gpu_mem}` `{gpu_mem_used}` `{gpu_mem_total}` `{gpu_power}` `{gpu_fan}` `{gpu_clock}` `{gpu_name}` |
| Network | `{net_down}` `{net_up}` (with unit), `{net_down_kb}` `{net_up_kb}` `{net_down_mbit}` `{net_up_mbit}` |
| Disks | `{disk_c}` (% used), `{disk_c_free}`, `{disk_c_total}` (GB): one set per drive letter. `{disk_read}` `{disk_write}` |
| Other | `{battery}` `{uptime}` `{uptime_h}` `{processes}` `{hostname}` `{user}` |

`{cpu:1}` shows one decimal. A value that isn't available shows as `--`.

**Your own data**: `{file:C:\path\data.txt}` shows the content of a text file (absolute path, or relative to the layout folder) and reloads it whenever it changes. Any script can push data to the screen this way (weather, stocks, unread mail...):

```powershell
"12 °C, sunny" | Set-Content .\layouts\note.txt
```

## Command line

```powershell
.\turzx-cli.exe list
.\turzx-cli.exe info
.\turzx-cli.exe image "C:\Pictures\photo.jpg" --fit cover
.\turzx-cli.exe image "C:\Pictures\loop.gif"           # runs until Ctrl+C
.\turzx-cli.exe text "Hello!\nIt is {time}" --color "#22D3EE"
.\turzx-cli.exe dashboard                              # Ctrl+C to stop
.\turzx-cli.exe layout layouts\default.ini --seconds 60
.\turzx-cli.exe layout template:analog
.\turzx-cli.exe brightness 60
.\turzx-cli.exe release                                # back to the built-in display
.\turzx-cli.exe render layout preview.png template:tiles   # PNG preview, no screen needed
.\turzx-cli.exe templates
.\turzx-cli.exe search "red cpu gauge"
```

Options: `--rotation 0|90|180|270`, `--quality N` (JPEG), `--fps N`, `--seconds S`, `--hold S`, `-v` (logs every USB exchange).

## Settings file

Settings are saved in `TurzxControl.ini` next to the exe.
If 100 % brightness still looks dim, set `brightness_scale=255` in the `[general]` section: some firmware versions expect values from 0 to 255.

## Building from source

You need Visual Studio 2022 or 2026 with the **Desktop development with C++** workload (or the Build Tools). Run:

```powershell
.\build.bat
```

It builds `TurzxControl.exe` and `turzx-cli.exe` in the project folder (static runtime, x64).

| Source | Role |
|---|---|
| `src/turzx_device.*` | USB protocol (WinUSB + DES-CBC through CNG) |
| `src/layout.*`, `src/catalog.*` | Layout model, widget catalog, templates, search / assist engine |
| `src/renderer.*` | Drawing (GDI+): dashboard, image, text and every widget |
| `src/sysinfo.*` | System measurements (PDH, NVML, IP Helper) |
| `src/engine.*` | Background thread that renders and sends frames |
| `src/ui.*`, `src/designer.cpp`, `src/palette.cpp`, `src/gui_main.cpp` | Desktop app |
| `src/cli_main.cpp` | Command line |

## Protocol notes

Based on community reverse engineering: [open-turzx](https://github.com/RexPhoe/open-turzx), [turing-smart-screen-python](https://github.com/mathoudebine/turing-smart-screen-python) and [turing-smart-screen-cli](https://github.com/phstudy/turing-smart-screen-cli).

- Bulk transfers on endpoints `0x01` (out) and `0x81` (in).
- Every command is a 500-byte header: `[0]` = command, `[2..3]` = `1A 6D`, `[4..7]` = milliseconds since midnight, then the parameters.
- The header is encrypted with DES-CBC (key = IV = `slv3tuzx`, PKCS7 padding to 504 bytes) inside a 512-byte block that ends with `A1 1A`.
- Data (the JPEG) follows that block, unencrypted.
- The screen answers with 512 bytes: `[0]` = the command, `[1]` = `0xC8` when it went well.
- Sequence: `10` (query) → `51` (mode 0) → `123` → `51` (mode 2), then for each frame `52` + `101` (JPEG, big-endian size at `[8..11]`). On exit: `51` (mode 0) → `123`.

Other TURZX sizes (4.6", 5.2", 8", 8.8", 9.2", 12.3") are recognized by their USB product ID, but only the 2.8" round screen has been tested.

## License

[MIT](LICENSE). This project is not affiliated with TURZX.
