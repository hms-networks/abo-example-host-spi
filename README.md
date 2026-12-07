# Anybus ONE Fast SPI on a PC

This project runs the HMS **Anybus ONE Fast SPI host driver** in a console
application on a Windows PC. A Microchip **MCP2210** USB-to-SPI bridge acts as
the SPI master.

```
 PC (VS Code project)                      USB            MCP2210            SPI        Anybus ONE SoM
 console app (one_spi)                                     SCK  ───────────────────────── SCLK
   └─ abo-host (HMS)                                       MOSI ───────────────────────── MOSI
        └─ port_mcp2210.c                                  MISO ───────────────────────── MISO
             └─ mcp2210.c ─ hidapi ─ Windows HID ─────────  GPx  ───────────────────────── CS
                                                            GND  ───────────────────────── GND
```

HMS's host library **abo-host** (the Fast SPI driver, the message channel and
the parameter server) is included unchanged as a Git submodule in
`lib/abo-host/`; its README describes how to use it in your own application.
This project adds the PC around it: a port for the SPI master, which
implements the library's `abo_port.h` (`port/mcp2210/`), and the console
application in `app/`.

The application is an example **drive**, written for the configuration in
`config/`. Install its HIFF file on the SoM and run the program.

## The configuration

`config/` and `anybus_studio/` hold one Anybus Studio run:

| Folder | What it holds |
|---|---|
| `config/` | The headers the build includes, from Studio's `host_interface_files/`: `abo_spi_config.h` (the SPI frame), `abo_msgc_config.h` (the message channel) and `host_params.h` (the host parameters). |
| `anybus_studio/unsigned_hiff/` | `anybus_one_0.3.1.hiff`, the configuration to install on the SoM. |
| `anybus_studio/electronic_device_description_files/` | The GSDML file for PROFINET and the EDS file for EtherNet/IP, for the PLC's engineering tool. |
| `anybus_studio/support_artifacts/` | `anybus_studio_configuration.json`, the configuration Anybus Studio generated the rest from. |

Replace both folders with a new run, never one file of it. Install the HIFF
file on the SoM, see
[Install a configuration on the evaluation board SoM](https://anybus-one.docs.hms-networks.com/en/install-a-configuration-on-the-evaluation-board-som.html).

The configuration is a drive:

| Name | Where | Values |
|---|---|---|
| ControlDataSet | IO channel, from the network | Control (UINT16), Reference Speed (UINT16) |
| StatusDataSet | IO channel, to the network | Status (UINT16), Actual Speed (UINT16) |
| Active protocol | SPI frame, from the host, UINT8 | 0 PROFINET, 1 EtherNet/IP |
| Min Speed | Host parameter HPAR0, PARAM 0x0004, UINT16, Get and Set | Default 10 |
| Max Speed | Host parameter HPAR0, PARAM 0x0005, UINT16, Get and Set | Default 10000 |
| Voltage | Host parameter HPAR0, PARAM 0x0006, UINT16, Get | - |

The networks reach the host parameters acyclically: PROFINET as records of the
submodules, EtherNet/IP as attributes of class 0x64, instance 1.

The drive in `app/main.c` sets Active protocol to the protocol you choose (see
[Starting up](#starting-up)). Status is the Control word. Actual Speed is the Reference
Speed held within Min Speed and Max Speed, and 0 stops the drive.
`app/app_msgc.c` serves the host parameters over the message channel (see
[Message channel](#message-channel)).

For a configuration of your own, see
[Your own configuration](#your-own-configuration).

## Run the program

### What you need

| | |
|---|---|
| Anybus ONE Engineering Unit EVK | The evaluation kit with the Anybus ONE SoM. See [About the Anybus ONE evaluation kit (EVK)](https://anybus-one.docs.hms-networks.com/en/about-anybus-one-evaluation-kit--evk-.html). |
| MCP2210 | A Microchip USB-to-SPI bridge, e.g. the [MCP2210 Breakout Module (ADM00419)](https://www.microchip.com/en-us/development-tool/adm00419). |
| The configuration | `anybus_studio/unsigned_hiff/anybus_one_0.3.1.hiff` installed on the SoM. See [The configuration](#the-configuration). |
| VS Code | Extensions: **C/C++** and **CMake Tools**. VS Code offers both when you open the folder. |
| CMake ≥ 3.21 | Ships with Visual Studio. With MSYS2 you can also install it via `pacman`. |
| A C compiler | **Either** Visual Studio 2022 / Build Tools ("Desktop development with C++"), **or** MSYS2 UCRT64: `pacman -S mingw-w64-ucrt-x86_64-{gcc,gdb,ninja,cmake}` with `C:\msys64\ucrt64\bin` on `PATH`. |
| Git + internet on first configure | CMake downloads and builds **hidapi 0.15.0** as a static library. |
| No device driver | The MCP2210 is a USB HID device, so Windows' built-in driver is used. Microchip's DLL is not needed. |

### Wiring

| ONE SoM | MCP2210 | Notes |
|---|---|---|
| SCLK | SCK | |
| MOSI | MOSI (SDO) | |
| MISO | MISO (SDI) | |
| CS | GP2 by default | Any GP0–GP8 pin works; choose it with `--cs` or `ONE_MCP2210_CS_PIN`. The port makes that pin a chip select in the MCP2210's **volatile** settings. NVRAM is never written. |
| GND | GND | Required. |

**Clock:** the MCP2210 shifts MSB first only, at up to 12 MHz. The port clocks
at **1 MHz** by default (`ONE_MCP2210_BITRATE_HZ`), which is reliable over
jumper wires. Change it with `--bitrate`, `MCP2210_BITRATE` or
`ONE_MCP2210_BITRATE_HZ`. In all three, `0` selects about 3 MHz,
clamped to the range the configuration allows
(`ABO_SPI_MIN_FREQUENCY_HZ` … `ABO_SPI_FREQUENCY_HZ`).

### Getting started

abo-host is a Git submodule in `lib/abo-host`, so clone with
`--recurse-submodules`:

```
git clone --recurse-submodules https://github.com/hms-networks/abo-example-host-spi.git
```

If you already cloned without it, fetch abo-host from inside the repository:

```
git submodule update --init --recursive
```

1. **Open the folder:** in VS Code, choose *File → Open Folder…* and select the
   repository folder. Install the **C/C++** and **CMake Tools** extensions if
   VS Code suggests them.
2. **Select the presets:** VS Code may not ask for a preset, so select them in
   the status bar at the bottom of the window:
   - Click the **configure preset** (it shows *No Configure Preset Selected* at
     first) and pick **MSVC x64 (Visual Studio 2022 / Build Tools)** or
     **MinGW-w64 GCC + Ninja (MSYS2 UCRT64)**, to match your compiler.
   - Click the **build preset** and pick **Debug**.

   You can also do this from the Command Palette (`Ctrl+Shift+P`) with
   *CMake: Select Configure Preset* and *CMake: Select Build Preset*.
3. **Build:** press `Ctrl+Shift+B`. The output appears in the panel at the
   bottom of the window. The first build takes longer, because CMake downloads
   and builds hidapi.
4. **Check that the MCP2210 is found:** plug in the MCP2210 and close
   Microchip's *MCP2210 Utility* if it is open. Then:
   1. Open the **Terminal** menu in the menu bar at the top of the window and
      choose **Run Task…**. (Or press `Ctrl+Shift+P`, type `Tasks: Run Task`
      and press `Enter`.)
   2. Choose **List devices** from the list that opens at the top of
      the window.
   3. The result appears in the **Terminal** panel at the bottom of the window.
      Each connected MCP2210 is listed. If more than one is listed, note the
      serial number of the one you want and pass it with `--serial`: add it to
      `"args"` in `.vscode/launch.json`, or set the `MCP2210_SERIAL`
      environment variable.
5. **Run on hardware:** open the **Run and Debug** view (`Ctrl+Shift+D`), pick
   *Debug (MSVC)* or *Debug (MinGW gdb)* to match your preset in the drop-down
   at the top, and press `F5`. *Debug (MinGW gdb)* opens the program in a
   console window of its own, where you answer its questions. Or, without the
   debugger, run the task *Run one_spi (Ctrl+C to stop)* the same way as in
   step 4; it runs in the Terminal panel.

#### Starting up

A host normally starts first, holds the ONE in reset, and releases the reset
when it is ready. The ONE EVK does not let the program control the ONE's reset,
so the program asks you to do it:

1. It asks for the network protocol, unless you give it with
   `--protocol profinet` or `--protocol ethernetip`. The ONE reads it from the
   SPI frame once, at its start.
2. It asks you to reset the ONE, and sends nothing on SPI until you press
   Enter. A ONE that already runs has synchronised its message channel with an
   earlier run, and takes a new one as a protocol error.
3. After Enter it starts the SPI cycle and the message channel.

Wait about 3 seconds after the reset before you press Enter. A ONE that
receives SPI frames while it starts can miss every frame from the host; no
network protocol starts then, and the message channel stays down. Stop the
program and start again.

#### Program output

At start the program lists the configuration: the frame, the IO channels, the
message channel and the host parameters. After the questions it prints a line
for each event, with the time since you pressed Enter:

```
[    0.2s] SPI online
[    0.3s] Message channel up
[    0.3s] Control 0x1111, Reference Speed 0 (substitute), Actual Speed 0
[    0.5s] Message channel protocol version 1, message types 0x01
[    0.6s] Configuration ID 0x6B78D8F4: the device runs the configuration this program was built for
[    4.2s] ControlDataSet opened
[    4.2s] StatusDataSet  opened
[    4.3s] Control 0x0001, Reference Speed 15000 (valid), Actual Speed 10000
[    9.0s] SPI errors: crc +1 (1)
```

- `SPI online` and `SPI offline: device lost`: the ONE answers, or stopped
  answering.
- An IO channel `opened` or `closed`.
- The command from the network when it changes: Control and Reference Speed,
  `valid`, or `substitute` (the data of the channel's offline action), and the
  Actual Speed the drive answers with.
- `SPI errors`: the driver's error counters that went up, with their totals.
  The errors while connecting are left out. `rep` and `late` are not errors and
  are shown only with `--verbose`: on a PC a cycle starts a whole cycle time
  late now and then.
- The port's own events, e.g. `[mcp2210] opened serial ...`.
- The message channel's events, see [Message channel](#message-channel).

At exit, also after a Configuration ID mismatch, the program prints the
driver's nine counters and the MCP2210's transfer totals. Send these with a
support case.

With `--stats` it also prints a status line per second:

```
   12.0s ONLINE    33 fr/s | usb  2.1/ 3.0/ 6.8 ms | acc=395 xfer=0 short=0 layout=0 crc=0 rep=0 idle=0 late=0 lost=0
```

- `fr/s` is the number of frames accepted in the last second.
- `usb` shows the min / average / max time of one transfer.
- The counters after it are the driver's nine counters.
- A second line follows with the message channel's counters.

`--dump` does what `--stats` does, and also prints the last frame received on
MISO (`to-host`) and the last frame sent on MOSI (`from-host`) in hex, header
and CRC included. Both are the raw wire frames, so `to-host` shows what the
ONE sent even when the driver rejected it.

#### Turning on `--dump`

`--dump` is a command-line option of the `one_spi` program (see
[Command line](#command-line)). How you pass it depends on how you start the
program:

- **`F5` (debugger):** `--dump` is already on. The debug configurations in
  `.vscode/launch.json` pass it in `"args"`. Remove it there to turn it off.
- **The task *Run one_spi (Ctrl+C to stop)*:** `--dump` is off. This task runs
  `one_spi` without options.
- **From a terminal:** run the built program with the option. In VS Code, open
  a terminal with *Terminal → New Terminal* and run, from the repository
  folder:

  ```
  build\msvc\Debug\one_spi.exe --dump     # MSVC preset
  build\mingw\one_spi.exe --dump          # MinGW preset
  ```

  Stop it with `Ctrl+C`.

### Command line

```
one_spi [--list] [--serial <sn>] [--cs <0..8>] [--bitrate <Hz>]
        [--vid <hex>] [--pid <hex>] [--protocol <name>] [--seconds <n>] [--stats]
        [--dump] [--verbose] [--pause-every <s>] [--pause-for <s>]
```

`one_spi --help` lists the options.

You can set most options in three ways. If a setting is given in more than one
place, the later one in this list wins:

| Option | 1. CMake cache variable (built in) | 2. Environment variable | 3. Command line |
|---|---|---|---|
| MCP2210 serial number | `ONE_MCP2210_SERIAL` (empty: first found) | `MCP2210_SERIAL` | `--serial` |
| Chip-select pin | `ONE_MCP2210_CS_PIN` (default `2`) | `MCP2210_CS` | `--cs` |
| SPI clock in Hz | `ONE_MCP2210_BITRATE_HZ` (default `1000000`) | `MCP2210_BITRATE` | `--bitrate` |
| USB vendor ID | – | `MCP2210_VID` | `--vid` |
| USB product ID | – | `MCP2210_PID` | `--pid` |

#### Command-line options

Add them after the program name when you run it from a terminal, for example
`build\msvc\Debug\one_spi.exe --cs 3 --dump`. For `F5`, add them to `"args"` in
`.vscode/launch.json`, for example `"args": ["--cs", "3", "--dump"]`.

#### Environment variables

These are read when the program starts, so set them in the terminal you run it
from. In PowerShell (the default VS Code terminal on Windows):

```
$env:MCP2210_CS = "3"
build\msvc\Debug\one_spi.exe
```

The variable stays set until you close that terminal. For `F5`, add it to the
debug configuration in `.vscode/launch.json` instead:

```
"environment": [ { "name": "MCP2210_CS", "value": "3" } ]
```

#### CMake cache variables

These are compiled into the program as its defaults, so you need no options
when you run it. Change them in one of these ways, then build again
(`Ctrl+Shift+B`):

- **In VS Code:** press `Ctrl+Shift+P`, run *CMake: Edit CMake Cache (UI)*,
  change the value and save. Then run *CMake: Configure*.
- **From a terminal:** reconfigure with `-D`, for example
  `cmake --preset msvc -DONE_MCP2210_CS_PIN=3`.

The values stay in the build folder until you delete it or run
*CMake: Delete Cache and Reconfigure*.

### Timing limits of a USB bridge

Every MCP2210 transfer needs at least two USB full-speed HID round trips. That
is roughly **2–4 ms per frame** on a quiet PC, with occasional spikes above that
on Windows. The frame length makes almost no difference.

The configuration in `config/` uses a **50 ms cycle** with **8 host-loss
cycles**, a host-loss timeout of **400 ms**. Down to a **10 ms cycle** with
**25 host-loss cycles**, a host-loss timeout of **250 ms**, suits this bridge:

- A 10 ms cycle leaves room for the 2–4 ms transfer, so `late` should stay low.
  It may rise now and then during a Windows USB spike.
- Only a USB spike over 250 ms makes both ends declare the other lost.

This setup is a bench and bring-up tool, not a real-time host.

### Choosing the cycle time

Because of the [timing limits of a USB bridge](#timing-limits-of-a-usb-bridge),
keep the **cycle time at 5–10 ms or more** for bring-up on a PC. With a shorter
cycle, `late` climbs steadily and loss becomes likely. If the host-loss timeout
(cycle × host-loss cycles) is under 20 ms, the build prints a reminder
(`#pragma message`).

## Message channel

`one_spi` runs HMS's **message channel** (msgc) in the message channel area of
the SPI frame, in the same loop as the cyclic data. The message channel part
is in `app/app_msgc.c`. It does three things:

- **Checks the configuration.** Once the link is up, it asks the ONE for its
  Configuration ID (*Get Stream Configuration*) and compares it with the one in
  `abo_msgc_config.h`. If they differ, the device runs another configuration
  than the program was built for, and the program stops.
- **Serves the host parameters.** The ONE asks the host for a parameter of
  host parameter group HPAR0 with a Get or Set. The parameter server of
  abo-host takes the request apart and calls the application with the
  parameter's OBJ, SLOT and PARAM, as in `0A.00.0004`. The program holds the
  parameters in RAM, starting at the configuration's defaults, and prints each
  Get and Set. The ONE checks a Set against the configuration's access and
  limits before it forwards it. The host checks what the configuration cannot
  say: a Min Speed above Max Speed is answered *above max*, and a Max Speed
  below Min Speed *below min*.
- **Follows the link.** It prints the link coming up or going down. Once it is
  up, it sends a *Get Version* request and prints the ONE's protocol version.

abo-host sizes every buffer from `abo_msgc_config.h`.

When the ONE sends a Get or Set, an event line like
`GET Min Speed -> 10` or `SET Max Speed = 5 -> below min, Min Speed is 10`
follows. With `--stats`, a line with
the message channel's counters follows the driver's status line each second.
On a good link the `retx`, `dup`, `gap` and `perr` counters stay at zero.

**A lost host.** `--pause-every 20` stops the SPI cycle every 20 seconds, for
3 seconds or the time given with `--pause-for`. The ONE finds the host lost and
answers a network read or write of a host parameter with an error; after the
pause the message channel carries on where it stopped. Stopping and restarting
the program is different: the message channel link never restarts during
operation, so the ONE finds an error in the new link and the channel stays down
until the ONE is reset. The same happens when the ONE restarts while the
program runs. Start the program again, and reset the ONE when it asks.

## Your own configuration

The application uses the names and IDs of the configuration in `config/`
directly. For a configuration of your own:

1. Create it in Anybus Studio, with the SPI host interface. If you have not
   used Anybus Studio before, see
   [Create your first configuration in Anybus Studio](https://anybus-one.docs.hms-networks.com/en/create-your-first-configuration-in-anybus-studio.html).
   Choose the cycle time as described in
   [Choosing the cycle time](#choosing-the-cycle-time).
2. Replace `config/` and `anybus_studio/` with that run, in the same folders,
   and install the HIFF file on the SoM. With a header from
   another run, the device discards every frame and the `layout` counter
   climbs, or the program stops at start-up because the Configuration ID
   differs.
3. Change `FillBeforeFirstCycle()` and `UseTheFrame()` in `app/main.c` to the
   accessors `abo_spi_config.h` names after your data sets and values. This
   example's are:

   ```c
   /* After each accepted frame. */
   control = ABO_SPI_CONTROLDATASET_Get_CONTROL(&oneLink);
   isLive = ABO_SPI_CONTROLDATASET_IsDataValid(&oneLink);

   ABO_SPI_STATUSDATASET_Set_ACTUAL_SPEED(&oneLink, actualSpeed);
   ABO_SPI_STATUSDATASET_SetProducerGood(&oneLink, true);
   ```

   - For data the host sends, set each value with `..._Set_<VALUE>()`, then
     report them as good with `..._SetProducerGood()`. Until then the ONE does
     not use them.
   - For data the host receives, read each value with `..._Get_<VALUE>()`.
     `..._IsDataValid()` tells you whether the values are live.
4. Change `GetParameter()` and `SetParameter()` in `app/app_msgc.c` to your
   host parameters: their group (OBJ), PARAM, size and byte order, as Anybus
   Studio shows them.

## Reference

### Files

| Path | What it is |
|---|---|
| `lib/abo-host/` | Git submodule with HMS's host library: the Fast SPI driver, the message channel and the parameter server. Unchanged. See its README. |
| `config/` | The headers of the configuration the example is written for. See [The configuration](#the-configuration). |
| `anybus_studio/` | The rest of the same Anybus Studio run: the HIFF file, the GSDML and EDS files, and the Studio configuration. |
| `port/common/pc_port.h/.c` | What every PC port offers on top of `abo_port.h`: options, device list, readiness and transfer statistics; the port's event printer. |
| `port/common/abo_settings.h` | The settings of abo-host, the driver and msgc for the PC ports: all defaults, one thread and no DMA. A port with an `abo_settings.h` of its own uses that instead. See the abo-host README, "Settings". |
| `port/common/pc_clock.c/.h` | Microsecond clock (QueryPerformanceCounter / CLOCK_MONOTONIC) and sleep. |
| `port/mcp2210/` `port_mcp2210.c` | **The MCP2210 port** (`ONE_PORT=mcp2210`). `ABO_PORT_OpenSpi()` with `Transfer` / `NowUs` on the MCP2210, plus configuration, statistics and auto-reconnect. |
| `port/mcp2210/` `mcp2210.c/.h` | MCP2210 HID protocol on hidapi: chip and SPI settings, chunked 0x42 transfers, cancel. |
| `app/main.c` | The drive and the main loop with CLI, events, status line, Ctrl+C. Built as `one_spi`. |
| `app/app_msgc.c/.h` | The message channel part of `one_spi`: Configuration ID check, the host parameters, link events and Get Version. |
| `app/app_log.c/.h` | Event lines with the time since the start, and the rules of the listings. |
| `.vscode/` | Build/list/run tasks and debug configurations for MSVC, MinGW and Linux. |
| `.github/workflows/` | The CI build: the `msvc` preset on Windows. |
| `CMakeLists.txt` | The build: abo-host, the port `ONE_PORT` names and `one_spi`. |
| `CMakePresets.json` | `msvc`, `mingw` (Windows), `linux` and `ci` (GCC + Ninja) presets. |

### Troubleshooting

| What you see | Likely cause |
|---|---|
| `Configuration ID mismatch` at start-up | The SoM runs another configuration. Install `anybus_studio/unsigned_hiff/anybus_one_0.3.1.hiff`. |
| `Message channel up` never shows, and no network protocol runs | The ONE was not reset before Enter, or was reset less than about 3 seconds before it. Start the program again, see [Starting up](#starting-up). |
| `open: device could not be opened` | Another program has the MCP2210 open, e.g. MCP2210 Utility. |
| `open: device not found` | Wrong VID/PID (if it was reprogrammed: `--vid/--pid`), or not plugged in. The port retries every second. |
| `idle` climbing, `acc=0` | MISO is not driven: the ONE is unpowered or not started, MISO is unconnected, or CS is on the wrong GP pin. |
| `rep` climbing steadily (with `--verbose`) | The cycle time is too short for the ONE. Not an error now and then. |
| `crc` climbing | Signal integrity. Lower `--bitrate`, shorten wires, check GND, and check that the SPI mode matches. |
| `layout` climbing | The headers the program was built with do not match the configuration on the SoM. Install the HIFF file in `anybus_studio/unsigned_hiff/`, or replace `config/` and `anybus_studio/` with one Anybus Studio run. |
| `late` climbing, frames still accepted | Normal over USB with short cycle times. See [Timing limits](#timing-limits-of-a-usb-bridge). |
| `lost` climbing while frames arrive | USB latency spikes exceed the host-loss timeout. Use a longer cycle time, see [Choosing the cycle time](#choosing-the-cycle-time). |
| `SPI bus not available` | Another SPI master is driving the bus. |
| `chip select GP9 or ... out of range` | `--cs` or `--bitrate` is outside what the MCP2210 takes. |
