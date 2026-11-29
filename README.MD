# Public Transport Information and Interaction on ESP32

Project in **PA1484 Software Engineering**, Blekinge Institute of Technology (BTH), autumn 2026. **Group 12:** Albert Rogö, Anton Öhlander, Felix Forsman, Jeremy Andersson, Paulius Galiauskas.

## Introduction

A public transport display for the Karlskrona region, running on a LilyGO T4-S3 (ESP32-S3 with an AMOLED touchscreen).

- **What it does:** shows live departures for any stop, lets the user filter by transport type, and finds the journey between two stops that arrives first, including where to change.
- **What problem it solves:** a small, always-on screen (for example at home or on campus) that answers "when does my bus leave?" and "how do I get there?" without opening a phone app.
- **Technologies:** ESP32-S3 (LilyGO T4-S3), C++ with the Arduino framework, PlatformIO in Visual Studio Code, LVGL for the touchscreen interface, ArduinoJson, the Trafiklab Realtime API (departures and stop search) and Trafiklab ResRobot v2.1 (journey planning).
- **Main functionality:** four screens that you swipe between: start, settings, departures and journey. Stops are chosen in a full-screen stop picker, from five saved stops or by searching for any stop.

## Getting started

### Prerequisites

- A LilyGO T4-S3 board and a USB-C data cable
- [Visual Studio Code](https://code.visualstudio.com/) with the **PlatformIO IDE** extension
- A Wi-Fi network or phone hotspot (the board cannot connect to eduroam)
- A free account on [developer.trafiklab.se](https://developer.trafiklab.se) with a project that has two API keys:
  - **Trafiklab Realtime APIs**, for departures and stop search
  - **ResRobot v2.1**, for the journey screen

### Installation

1. Clone the repository:
   ```
   git clone https://github.com/fefo25bth/PA1484_Project1.git
   ```
2. Open the folder in Visual Studio Code and wait until PlatformIO has installed the libraries (this can take several minutes the first time).
3. Copy `project/secrets.example.h` to `project/secrets.h` and fill in:
   - `WIFI_SSID` and `WIFI_PASSWORD`
   - `TRAFIKLAB_API_KEY`: the Trafiklab Realtime APIs key
   - `RESROBOT_API_KEY`: the ResRobot v2.1 key
4. `secrets.h` is listed in `.gitignore` and must never be committed.

## Building and running

### Build and upload

1. Connect the board with the USB cable.
2. Put the board in upload mode: hold **BOOT**, press **RST**, release **BOOT**. This is needed before every upload.
3. Click **Upload** (→) in the PlatformIO toolbar. Build only is the ✓ button.
4. Press **RST** once after the upload to start the program.
5. Open the serial monitor at 115200 baud to see Wi-Fi, Trafiklab and journey messages.

### Startup

1. The start screen is shown first.
2. The board connects to Wi-Fi (up to 15 seconds).
3. A test request is sent to Trafiklab for each saved stop; the results are printed in the serial monitor.
4. Live departures are loaded for the saved default stop and transport type.

### How to use it

Swipe left and right to move between the screens:

1. **Start screen:** project name, firmware version, group number and members.
2. **Settings:**
   - **Stop:** tap to open the stop picker.
   - **Transport type:** All, Bus, Train or Ferry.
   - **Show departures**, **Save as default** and **Reset to default**.
   - **Status:** Wi-Fi connection and live data status ("updated N s ago" or an error), updated every second.
3. **Departures:** upcoming departures for the chosen stop (time, line, destination, status). Delayed departures are yellow, cancelled ones red. **Change stop** goes back to Settings.
4. **Journey:** tap **From** and **To** to choose two stops, then **Find journey**. The screen shows the journey that arrives first: the arrival time, the number of changes, and the departure time at the start and at every stop where you change.

**Stop picker:** a full-screen pop-up used for every stop choice. Tap one of the five saved stops (Campus Gräsvik, Karlskrona C, Karlskrona centrum, Handelshamnen, Lyckeby centrum), or tap the search field, type part of a stop name, press ✓ and tap a result. **Close** leaves without changing the stop. A stop found by search can also be saved as the default.

Text on the screen is shown without å, ä and ö (for example "Grasvik"), since the built-in fonts do not have these letters.

## Features

User stories from the project description (v5). Our requirement IDs on the Scrum board are in brackets.

- [x] US1.1: As a user, I want to see a starting screen displaying the project name, current program version, group number, and members' names. (FR-01)
- [x] US1.2B: As a user, I want to see the departure screen showing departure data: departure time, line, destination, and departure status for any destinations in Karlskrona using live data from Trafiklab. (FR-02)
- [x] US2.1: As a user, I want to navigate between different screens by sliding a finger over the touchscreen. (FR-03)
- [x] US3.1: As a user, I want to access a settings screen. (FR-04)
- [x] US3.2C: As a user, I want to search and select different stops for US1.2B. (FR-05)
- [x] US3.3: As a user, I want to select a transport type (bus, train, ferry, and all) using a dropdown. (FR-06)
- [x] US3.4: As a user, I want to save my current settings as the default and have them restored when the device restarts. (FR-07)
- [x] US3.5: As a user, I want to reset my current settings to the stored default settings. (FR-08)
- [ ] US4.1: As a user, I want the live departure data to update automatically in 60 seconds. (FR-09, in review)
- [ ] US4.2B: As a user, I want to manually refresh the departure data with a button in the settings screen. (FR-10, in review)
- [x] US4.3: As a user, I want to see the current Wi-Fi connection and live data status on the settings screen. (FR-11)
- [x] US5.1: As a user, I want to access a journey selection screen. (FR-12)
- [x] US5.2B: As a user, I want to search for and select a starting stop and a final destination stop for US5.3. (FR-13)
- [x] US5.3B: As a user, I want to see the top matching journey, based on arrival time to the final destination, that shows the departure time for each intermediate stop where I must change transportation. (FR-14)

Non-functional requirements:

- [x] NF1: The code follows our [coding standard](docs/coding-standard.md). (NF-01)
- [x] NF2: The code is documented with inline comments and Markdown documentation. (NF-02)
- [x] NF3: Trafiklab terms are followed and the data source is attributed on the screen and below. (NF-03)
- [x] NF4: The BTH/LilyGO skeleton files are unchanged; all our code is in `project/`. (NF-04)
- [x] NF5: Quality assurance through pull request reviews and manual tests, recorded in the [test log](docs/testing.md). (NF-05)

## Versions

| Version | Content |
| --- | --- |
| v0.4.0 | Start, settings and departure screens with demo data, swipe navigation (FR-01, FR-03, FR-04) |
| v0.4.1 | Trafiklab test request for all stops, output in the serial monitor (part of FR-02) |
| v0.5.0 | Live departures for the chosen stop, transport type filter, Trafiklab attribution (FR-02, FR-05, FR-06, NF-03) |
| v0.6.0 | Save settings as default and reset to default (FR-07, FR-08) |
| v0.7.0 | Stop picker with search, Wi-Fi and live data status, journey screen (FR-05, FR-11, FR-12, FR-13, FR-14) |
| v0.7.1 | Automatic update every 60 s and manual refresh button (FR-09, FR-10), in review |

Work is planned and tracked on our [Scrum board](https://github.com/users/fefo25bth/projects/1).

## Project structure

| Path | Content |
| --- | --- |
| `project/project.ino` | Our application code |
| `project/secrets.example.h` | Template for `secrets.h` (Wi-Fi and API keys) |
| `docs/` | Project documentation: coding standard and test log |
| `src/`, `boards/`, `platformio.ini` | Course template and board support. Not changed by us |

## How we work

- All changes go through a branch and a pull request with one approving review. `main` is protected.
- Code follows our [coding standard](docs/coding-standard.md).
- Test results are recorded in the [test log](docs/testing.md).

## Data source and attribution

- Departures and stop search: Trafiklab.se Realtime APIs, licensed under [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/). The attribution "Data: Trafiklab.se (CC BY 4.0)" is shown on the departure and journey screens.
- Journey planning: Trafiklab ResRobot v2.1, data available under [CC0 1.0](https://creativecommons.org/publicdomain/zero/1.0/).

---

*The rest of this README is the original guide from the course template.*

# How to get started

This project will work regardless of the operating system you use, and there are appended guides for each below. Each of these tutorials is done on a fresh install of Visual Studio Code, which is the IDE you must use to complete this project. Setting up and configuring the project will take multiple minutes, up to 15 min so be patient with the software.

## PlatformIO

1. Install Visual Studio Code
    - Visit [Visual Studio Code's website](https://code.visualstudio.com/download) and download the latest version or use the package manager of your system.
    - Run `Visual Studio Code` and follow the steps.
2. Install the correct extension.
    - Head over to the extensions tab on your left.
    - Search for ["PlatformIO IDE"](https://marketplace.visualstudio.com/items?itemName=platformio.platformio-ide) and install it.

## How to run the program

1. Open the locally cloned repository with Visual Studio Code
    - If the "Do you trust the authors of the files in this folder?" dialog appears, click on "Yes, I trust the authors"
2. Open up the file `project/project.ino`
3. Connect your ESP32 to your computer via a USB cable.
4. Build and upload the project to the device. See screenshot.

screenshot

---

# What to add where

Your code belongs in the `/project` folder. The only place you should add, change, or remove things from is the [**/project**](project/project.ino) folder. Changing anything else might break the code and cause a lot of headaches for all involved parties. The `project.ino` file is the entry point for the application.

You are meant to write a small application for the computer that retrieves the weather for a given location, and most of that code belongs in your own functions and the `void loop()` function at the bottom of the `project.ino` file.

## How to Connect to WiFi

The T4-S3 has built-in Wi-Fi, but it cannot connect to eduroam. Use another network or a phone hotspot.

Add or modify the `project/secrets.h` file, then set the SSID (network name) and password.

```
static const char* WIFI_SSID     = "SSID";
static const char* WIFI_PASSWORD = "PWD";
```

Never commit real credentials to GitHub. `project/secrets.h` is excluded by the supplied `.gitignore`.

---

# Troubleshooting

## The screen still shows the old interface, and touch does nothing

The board is probably still in upload mode. Tap **RESET/RST once**. A retained image on the AMOLED does not mean the application is running.

## Upload cannot connect

1. Stop PlatformIO Monitor with `Ctrl+C`.
2. Disconnect and reconnect the USB cable if the port is locked.
3. Repeat the BOOT/RESET upload-mode sequence.
4. Start Upload again.

## The screen is black

Open PlatformIO Monitor after resetting. Startup errors are printed at 115200 baud and also stored as `/debug.log` on the device.

## LilyGo tutorial

Visit LilyGO [link](https://github.com/Xinyuan-LilyGO/LilyGo-AMOLED-Series)