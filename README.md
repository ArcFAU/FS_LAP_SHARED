# FS Lap — driver-in-the-loop simulator for the FAUmax

<img src="Docs/logo.png" alt="FS Lap logo" width="120">

FS Lap is High Voltage Motorsports' driver-in-the-loop (DIL) simulator, built in Unreal Engine 5 for the vehicle dynamics team. You drive the FAUmax τ (2026) on the FSG endurance track, an open paddock or a city circuit, with a keyboard, a gamepad or a steering wheel such as the Moza R3. A 600 Hz vehicle model runs underneath. It is checked against the team's lap time simulation (LTS).

This repository is the team's shared copy. It is updated from the development repository each time work is committed there. This document is updated with it.

> Synced from development commit `c5af109` on 2026-12-17.

---

## Contents

1. [What you can do with it](#1-what-you-can-do-with-it)
2. [Getting started](#2-getting-started)
3. [Driving](#3-driving)
4. [The vehicle model](#4-the-vehicle-model)
   - [4a. The complete LTS and lap data](#4a-the-complete-lts-and-lap-data)
   - [4b. Driving the team's ADTM](#4b-driving-the-teams-adtm)
   - [4c. The event tracks](#4c-the-event-tracks)
   - [4d. SIL: the car's VCU drives the motors](#4d-sil-the-cars-vcu-drives-the-motors)
5. [The car model and the CAD](#5-the-car-model-and-the-cad)
6. [Vehicle data in this repository](#6-vehicle-data-in-this-repository)
7. [Project layout](#7-project-layout)
8. [Tests](#8-tests)
9. [Rebuilding generated assets](#9-rebuilding-generated-assets)
10. [Limits and plans](#10-limits-and-plans)
11. [What is not in this repository](#11-what-is-not-in-this-repository)
12. [Change log](#12-change-log)

---

## 1. What you can do with it

- **Hot lap:** the car as the team's data describes it, on the FSG endurance track, with FS Rules penalties (cone down +2 s, off course +10 s, track cut = lap does not count), sector times, the gap to the LTS lap and to your own best lap, and ghost cars for both.
- **Tracks:** FSG, FS Czech and FS France, chosen in the menu's **TRACK** row for hot lap, SIL and arcade (section 4c).
- **SIL (VCU):** the car's VCU firmware drives the four motors through the team's SIL, on the ADTM (section 4d).
- **Arcade:** the same track with more grip and power and a forgiving handling layer. No penalties.
- **Erlangen:** the whole city of Erlangen inside its official boundary, from official open data: the Bavarian 1 m terrain model and 3D buildings (© Bayerische Vermessungsverwaltung, CC BY 4.0), roads, bridges, land use and trees from OpenStreetMap (© OpenStreetMap contributors). A timed circuit of 2,674 m and moving traffic; drive anywhere in the city.
- **Free roam:** an open paddock with a skidpad and an acceleration strip. 0–100 km/h and 75 m are timed from every standing start.
- **Setup:** change the aero package, mass, power, tyres, brakes and chassis (18 parameters, section 4). Best laps are kept per mode and setup.
- **Replay:** watch your best lap from roadside cameras.
- **The complete LTS as the reference:** the team's lap time simulation (MATLAB) computes the reference lap for your current setup, with the point-mass, single-track or dual-track model (section 4a).
- **Lap data:** every completed lap is saved at 600 Hz (CSV) and in the LTS run format, and `tools/lts/compareLaps.m` compares it with an LTS lap or another driven lap (section 4a). `tools/lts/lapsToMat.m` writes them as MATLAB `.mat` files. `Submit runs.bat` sends your laps to the team (section 2).
- **The team's ADTM as the car:** drive the team's Advanced Dual Track Model live instead of FS Lap's own model, compiled into the game (section 4b).

## 2. Getting started

### Just drive it: no Unreal Engine needed

1. **Download** the newest `FSLap-<date>-Win64.zip` from [Releases](https://github.com/ArcFAU/FS_LAP_SHARED/releases/latest).
2. **Unzip** it to a folder you can write to, e.g. `Documents\FS Lap` (not `Program Files`: the game saves your laps and settings in its own folder).
3. **Double-click `FSLapUE.exe`.** If Windows says a DLL such as `MSVCP140.dll` is missing, install Microsoft's C++ runtime once ([vc_redist.x64.exe](https://aka.ms/vs/17/release/vc_redist.x64.exe)), then start it again.

That is all: no Epic Games Launcher, no Unreal Engine, no Git. You need a 64-bit Windows 10/11 PC with a DirectX 12 graphics card (table below). For a wheel, install its own driver (Moza Pit House for the R3) and set its rotation to 220°, the car's own lock, in both the driver and the game's **Wheel rotation** row.

- **Your laps and settings** are in `FSLapUE\Saved` inside that folder. **To update**, unzip the new version into a new folder and copy `FSLapUE\Saved` over from the old one; deleting the old folder deletes the laps you have not sent.
- **Sending your laps:** `Submit runs.bat` is in the zip too. It needs [Git for Windows](https://git-scm.com/download/win) with Git LFS and a GitHub account with write access (see "Send your laps to the team" below).

The rest of this section is for building FS Lap from its source: the vehicle dynamics team, and anyone who changes it.

### What you need

| | Minimum (tested) | Better |
|---|---|---|
| OS | Windows 10/11, 64-bit | |
| GPU | GTX 1650 4 GB (about 65–75 fps at 1080p) | RTX 3060 or better |
| RAM | 16 GB (32 GB tested) | 32 GB |
| Disk | about 70 GB: engine 50 GB, project and caches | SSD |

Software:
- **Unreal Engine 5.8.4** from the Epic Games Launcher.
- **Visual Studio 2022** (or Build Tools) with "Game development with C++", MSVC v14.50 and a Windows 10/11 SDK.
- **Git** with **Git LFS** (`git lfs install` once). The Unreal assets are stored in LFS.
- **Python 3.11 or newer**, only for the tools in `tools/`: `py -m pip install -r requirements-tools.txt`.

### Get it and build it

```powershell
git lfs install
git clone https://github.com/ArcFAU/FS_LAP_SHARED.git
cd FS_LAP_SHARED
# build the editor target once (replace the engine path with yours)
& "<UE>\Engine\Build\BatchFiles\Build.bat" FSLapUEEditor Win64 Development "-Project=$PWD\FSLapUE\FSLapUE.uproject" -WaitMutex
```

`<UE>` is your engine folder, for example `C:\Program Files\Epic Games\UE_5.8`. If Unreal asks which engine to use when you open `FSLapUE.uproject`, choose 5.8.

### Run it

- **Double-click `Play FS Lap.bat`.** It starts the game the way its settings say: borderless full screen on a first run. If your engine is not at `D:\UE\UE_5.8`, set the `UE_ROOT` environment variable to your engine folder first. The first start compiles shaders and takes several minutes; later starts take about a minute.
- **Or open `FSLapUE\FSLapUE.uproject`** in the Unreal Editor and press Play.

### Update it

**Close the game and double-click `Update FS Lap.bat`.** It gets the newest version from this repository (`git pull`), shows what is new and rebuilds the game. If your engine is not at `D:\UE\UE_5.8`, set `UE_ROOT` as for `Play FS Lap.bat`.

Your laps, settings, keys and wheel calibration are in `FSLapUE\Saved`, which git never touches, so they stay. Changes you made to files in the repository (Unreal rewrites the engine line in `FSLapUE.uproject`, for example) are put aside and put back (`git pull --autostash`). **Don't delete the folder and clone it again to update:** that deletes `FSLapUE\Saved` and the laps you have not sent.

### Send your laps to the team

Every lap you complete is saved in `FSLapUE\Saved\Runs\<session>\` (a session starts when you pick a mode; its folder name is the start time and the mode). Laps you don't finish (restart, menu, cut) are not saved.

**Double-click `Submit runs.bat`.** The first time it asks your name and remembers it (`FSLapUE\Saved\driver.txt`). It then sends every lap not sent yet to the branch [`runs`](https://github.com/ArcFAU/FS_LAP_SHARED/tree/runs) of this repository, as `<your name>/<session>/lap_NN.csv.gz` and `lap_NN.run.json.gz` (about 3 MB a lap, stored in Git LFS, so a normal clone of `main` does not download them). Run it as often as you like: what was sent once is not sent again.

- **What you need:** a GitHub account with write access to this repository: ask the owner to add you. The first submission opens a GitHub login in the browser (Git Credential Manager, part of Git for Windows).
- **What goes up:** the lap files, your name as typed, and nothing else: the commits carry your name and no e-mail address. **This repository is public**, so anyone can see them.
- **If sending fails** (no internet, no access), the laps are kept and go up the next time.
- **What is in a lap:** the columns of the CSV and the run format are in section 4a. Each `.run.json` also says which vehicle model drove (`calculationKernel`) and which FS Lap version (`fslapVersion`: the version in `VERSION.txt`).
- **Getting all laps** (the vehicle dynamics team): `git clone --branch runs --single-branch https://github.com/ArcFAU/FS_LAP_SHARED.git FS_LAP_RUNS`, later `git pull` in it. Python's `pandas.read_csv("lap_01.csv.gz")` reads a lap as it is; in MATLAB, `gunzip` it first.

### Make a stand-alone build

```powershell
& "<UE>\Engine\Build\BatchFiles\RunUAT.bat" BuildCookRun "-project=$PWD\FSLapUE\FSLapUE.uproject" -noP4 -platform=Win64 -clientconfig=Development -build -cook -stage -pak -archive -nodebuginfo "-archivedirectory=$PWD\dist"
```

Copy the whole `dist\Windows` folder to the simulator PC and run `FSLapUE.exe`. That PC needs no engine. `tools\make_release.ps1` zips it for the Releases page, with `Submit runs.bat`.

## 3. Driving

| Action | Keyboard | Gamepad (Xbox layout) |
|---|---|---|
| Throttle / brake | W / S or Up / Down | right / left trigger |
| Steer | A / D or Left / Right | left stick |
| Handbrake | Space | A |
| Back on track (pause menu: restart); in Erlangen onto the nearest street, facing the way you were going | R | |
| Camera: chase, cockpit (fixed to the car), cockpit with head movement, hood, nose (each press goes to the next) | C | |
| Look at the car from its left / right / front (while held; back to your camera on release; Num Lock on) | Numpad 4 / 6 / 8 | |
| Pause | Esc or P | Start |
| Replay of the best lap (in the pause menu) | B | Y |
| Back to the menu (in the pause menu) | M | |
| Whole map: the track, or all of Erlangen with its streets, and where the car is (press again to close) | Tab | |
| Menu: choose / change / confirm | arrow keys, Enter | D-pad, A |
| Menus with the mouse | point at a row and click; in **SETUP**, click raises a value and right-click lowers it; **BACK** at the top right; the pause menu's items are buttons | |
| Close FS Lap | menu → **QUIT** | |
| Display, sound and keys | menu → **SETTINGS** | |

**Settings (menu → SETTINGS):**
- **Display:** window (borderless full screen or a window), resolution, graphics quality (low to epic; `custom` when the quality groups differ), VSync and a frame rate limit. Each change applies at once and is saved by the engine (`GameUserSettings.ini`); the game starts the way it was left, and on a first run in borderless full screen. Borderless full screen always uses the desktop's resolution; the resolution row sizes the window. Exclusive full screen is not offered: the game hangs in it when another window takes the focus.
- **Sound:** master volume in steps of 10 %.
- **Keys:** throttle, brake, steer left and right, handbrake, back on track / restart, camera, pause, replay, menu-from-pause and the whole map. Select a key row, press **Enter**, then the new key; **Esc** keeps the old one. A key another row uses is refused, and so are the menu keys (arrows, Enter) and the numpad view keys. The arrow keys keep driving, **Esc** keeps pausing, and the gamepad keeps its buttons. The last row puts all keys back and takes the wheel buttons off. The key help on screen shows your keys.
- **Wheel buttons:** while a key row waits for its new key, press a wheel button instead: it becomes that action's button next to its key, and the row shows `wheel button N`. Press the action's own button again to take it off; a button another action has is refused. Throttle, brake and the two steering rows take a button as full throttle, full brake or full lock while it is held; the other actions act on the press.
- Volume and keys are saved with the best laps. The keyboard tests press the default keys and ignore saved keys.

**Steering wheel (DirectInput wheels such as the Moza R3):**
1. Plug the wheel in. The game finds it within about 2 seconds, also while it is running.
2. Menu → **SETUP** → row **Steering wheel** → press **Right** to open the wheel setup.
3. Follow the six steps, pressing **Enter** after each: hands off the wheel and feet off the pedals; turn the wheel right as far as you want full steering lock; press the throttle fully; press the brake fully; hold the wheel button you want for **back on track** (the R key); hold the wheel button you want for the **camera** (the C key). On the two button steps, **Enter** with nothing held means no button. **No pedals connected:** press **Enter** on the throttle and brake steps without pressing anything; then **W / S** (or a gamepad's triggers) are throttle and brake while the wheel steers. **Wheel buttons as pedals (temporary):** on the throttle step, hold the wheel button you want for throttle and press **Enter**; the same on the brake step. A button gives full throttle or full brake, nothing in between. The screen lists the buttons held.
4. **Esc** goes back. The setup is saved and used from then on. The keyboard and gamepad keep working and win while they are pressed.

**Wheel rotation (steering 1:1 with the car):** setup row **Wheel rotation**, off by default. Set it to the rotation your wheel's software uses, lock to lock (Moza Pit House, Fanatec), 180°, 220° (the car's own), then 270° to 1080° in steps of 90°. Then your wheel angle is the car's steering wheel angle: the car reaches full lock at ±110° (220° lock to lock, the ADTM's value), at any speed, with a fixed ratio and no steering assist. On the ADTM the angle goes straight into the model. On FS Lap's own model, full lock gives the setup's maximum road wheel angle. Best: set the wheel's software and this row to 220°, so the wheel's end stop is the car's lock. **If that feels too direct** (it is the real car's ratio, about 4:1): set this row lower than the wheel's real rotation. With the wheel at 360° and the row at 180°, you turn the wheel twice as far for the same corner. **Below 220° the car never reaches full lock** (the row says how much it reaches): at the team event an R3 at 180° reached 82 %, 20.5° of the 25°, and ran out of lock in the FSG hairpin in every lap.

With **Wheel rotation off**, the calibrated right turn is the car's full steering lock. The ratio is fixed here too, at any speed; only in arcade does the lock still shrink with speed.

The wheel steers the car without any smoothing; the keys and the gamepad are smoothed. With a wheel, **Driver assist** no longer reshapes the steering (it still brakes for bends and cuts the drive in them: flat out in a bend at about 50 km/h it lets through 25 kW instead of 75; it is **off** by default once your wheel is set up, and the last setup row switches it on): the steering assist gave little steering around the centre and then a lot into a bend, which suits keys and felt numb and then sudden on a wheel. Every driving action can have a wheel button (SETTINGS, **Wheel buttons** above). The wheel setup's two button steps set the buttons of back on track and the camera; a wheel setup saved before 2026-11-14 keeps working without them.

**The driver's view (menu → SETTINGS):** three rows set the cockpit camera to your seat and screen.
- **Cockpit view, eye height** and **eye forward:** move the eye point from the model driver's, in steps of 10 mm (±200 mm up or down, ±300 mm forward or back).
- **Onboard view angle:** see the next paragraph; it applies to the cockpit, hood and nose cameras.

**Onboard view angle (for a rig):** SETTINGS row **Onboard view angle**. By default the onboard camera shows 60° vertically and widens to 63° with speed. For a true-to-scale view, set the angle your screen really covers: 2 × atan(screen height / (2 × distance from your eyes to the screen)). A screen 34 cm high at 70 cm is 27°, for example. **Right** from default starts at 60°, then **Left / Right** change it in steps of 2° between 16° and 90°; below 16° it goes back to default. The angle is then fixed at every speed, and it is saved. The chase camera is not affected.

**Force feedback:** setup row **Force feedback**, off by default. It works on both vehicle models.
- **What you feel:** the vehicle model's steering torque while you drive: the ADTM's `T_Steering` (section 4b), or on FS Lap's own model a fit to it. It builds up to the front tyres' grip limit and then drops: the light wheel tells you the front is sliding. FS Lap adds a small pull to the centre in proportion to the front cornering force, for the feel only, because the ADTM's torque alone fades to nothing past the limit. There is no force in menus, the pause menu, replays or with the autopilot.
- **Strength:** **Right** raises it in steps of 10 %. At 100 %, the largest torque on the ADTM's AI hot lap (25.5 Nm at the steering wheel) is the wheel's strongest force; the wheel's own maximum is set in Pit House. Changes in force are smoothed: full force takes 0.2 s to build.
- **First try:** hold the wheel and start at 10 %. In a corner the wheel must pull back towards the centre. If it pulls further into the corner, go back to off and press **Left** once more: `10 %, reversed`. Wheel drivers do not all push the same way.
- **Exclusive access:** while force feedback is on, FS Lap takes the wheel exclusively, so other programs cannot send it effects. A controller without force feedback stays shared, and the row says so.
- **Not usable yet on the Fanatec Porsche 911 GT3 RS:** as soon as the force effect starts, the wheel runs to the right lock and holds there, even at zero force and in the pause menu. That comes from the wheel's driver, not from the ADTM's torque. Keep force feedback off on that wheel. Not yet tried on the R3.
- **If you feel nothing, or the wheel pulls by itself:** open the wheel setup (SETUP → **Steering wheel** → **Right**) with **Force feedback** above 0. The screen shows a line `Force feedback: ...` with how far it got:
  - `this controller reports no force feedback to Windows`: the wheel's driver is missing or the wheel has no force feedback;
  - `no exclusive access ...: another program holds the wheel`: close the other program that uses the wheel and start FS Lap again;
  - `the constant force effect was refused` or `start refused`: the wheel did not accept the force; the numbers behind it are each step's result code (0 is fine);
  - `running ..., last send 0`: FS Lap is sending. Then press **Right** or click **TEST FORCE**, hands off the wheel: it pushes gently one way for 0.6 s and then the other (15 % of the wheel's strongest force). The test does not need the ADTM.
  - Send a photo of that screen to the maintainer if it does not work: the line says where it stops.
- **Known effect:** with the front tyres locked or sliding at full lock, the ADTM's own torque pushes further into the turn (up to about 3.6 Nm). The added pull to the centre normally outweighs it.

## 4. The vehicle model

- **Model:** a single-track (bicycle) model at 600 Hz with load transfer, a tyre grip envelope (peak μ at 600 N, load sensitivity, peak slip angle), aero downforce and drag with an aero balance, four motors with a system power limit, brake balance, roll-stiffness distribution and torque vectoring. In Hot lap, driver assists (brake, traction and steering help) can be switched on or off in the setup; laps with and without them are kept apart.
- **Where it comes from:** it is a port of the team's HoMo-LAP lap simulator (web, MATLAB and Simulink versions). The C++ core in `FSLapUE/Plugins/HoMoLapPhysics` has no Unreal types and builds on its own (`tools/physics_test`).
- **Check:** the built-in AI driver laps the FSG endurance track in **77.405 s** with the stock car. This is checked on every change (`tools/validate.ps1`). The stored LTS reference lap is 75.06 s and is shown in the HUD; it follows the centreline and corners at 13.9 m/s² at most, so good drivers beat it by up to 18 s (`tools\logs\README.md`, finding 8). The complete LTS (single-track) gives 74.952 s for the stock car (section 4a).
- **Data:** vehicle parameters of the τ (vehicle-params), the LTS vehicle file, and CFD aero packages.

**Setup parameters (setup screen):** aero package, downforce ClA, drag CdA, aero balance, car mass, driver mass, front weight share, CoG height, system power limit, motor torque (each of 4), gear ratio, peak μ at 600 N, load sensitivity exponent, peak slip angle, brake balance (50–85 % front), maximum brake force, drive torque shift to the front (−60 to +60 %, on top of the split by axle load; not on the ADTM), front roll-stiffness share, torque-vectoring authority, steering lock, and the driver assists. **R** restores the stock car.

**Aero packages:** Tau 2026 (LTS vehicle file: ClA 5.40, CdA 1.70, 50 % front); Tau 2026 (vehicle-params: 4.90, 1.40, 55 %); Upsilon 2027 CFD baseline 1011 (5.64, 1.90, 50 %); Upsilon 2027 CFD best V4_K (6.94, 1.96, 45 %); Tau 2026 without downforce.

**Car geometry in the model:** wheelbase 1.53 m, track 1.24 m front / 1.20 m rear, CoG height 0.293 m, 50 % on the front axle, wheel radius 0.202 m. These match the CAD (section 6).

### 4a. The complete LTS and lap data

**What the LTS is here.** The team's LTS (`laptimesimulation`) is a quasi-steady-state solver: it computes the fastest speed profile for a track from the car's limits. It cannot be driven. FS Lap uses it as the **reference lap**: the HUD gap, the sector deltas and the LTS ghost car. The game's own 600 Hz model stays the one you drive.

**Using it:**
1. Menu → **SETUP** → row **LTS reference**. **Left / Right** chooses `stored lap` (the built-in 75.06 s lap, the default), `point mass`, `single track` or `dual track`.
2. When you leave the setup, FS Lap sends the current setup to the LTS as a job. The row shows `starting MATLAB … s`, then `running … s`, then the lap time. The HUD and the ghost switch to the new lap when it is ready.
3. A job takes about 1 minute, plus about 45 s the first time while MATLAB starts. MATLAB keeps running in the background for 30 minutes after the last job. Results are cached per model and setup, so a setup you used before is instant.

**What is passed to the LTS:** driver and car mass, CoG height, front mass share, ClA, CdA, aero balance, tyre μ and load sensitivity, front roll-moment share, system power, motor torque, gear ratio and brake balance. Everything else comes from the LTS's own vehicle file (`vehicles/`).

**What you need:** MATLAB (R2024b tested) with the Optimization Toolbox, and a checkout of `laptimesimulation` that has the job interface (`+lts/+viewer/worker.m`). FS Lap finds them through two environment variables:

| Variable | Default |
|---|---|
| `FSLAP_LTS_ROOT` | `D:\VD\laptimesimulation` |
| `FSLAP_MATLAB` | the newest `C:\Program Files\MATLAB\R20*\bin\matlab.exe` |

FS Lap only adds the LTS folders to the MATLAB path; it does not change the checkout. Jobs and results are in `FSLapUE\Saved\LTS\` (`queue\`, `runs\<job>\case_001.json`). If a job fails, the row says so and names the log file.

**Lap data.** Every lap completed in Hot lap, Arcade or Erlangen is saved to `FSLapUE\Saved\Runs\<date>_<time>_<mode>\` as two files. Laps that are not completed are dropped.
- **`lap_NN.csv`:** every simulation step (600 Hz). Columns: `time_s, distance_m, x_m, y_m, heading_rad, vx_mps, vy_mps, speed_mps, yawRate_radps, ax_mps2, ay_mps2, steerInput, steer, roadWheelAngle_rad, throttle, brake, handbrake, power_kW, lateralOffset_m, slipFront, slipRear, grass`. `steerInput` is the driver's input and `steer` is what the car does with it, after the assists.
- **`lap_NN.run.json`:** the same lap at 100 Hz in the LTS run format (`homo-lts.run.v1`), so the team's LTS tools can read it. `lap.curvature_1pm` and `lap.lateralAcceleration_mps2` follow the LTS sign convention, which is opposite to the game's. The block `fslap` adds the mode, the lap result (time, penalties, sectors), the setup, the reference in use and all channels in the game's own signs.

**Comparing laps in MATLAB:**

```matlab
addpath('tools/lts')
c = compareLaps('FSLapUE/Saved/Runs/<session>/lap_01.run.json', 'FSLapUE/Saved/LTS/runs/<job>/case_001.json', SavePng="compare.png");
```

It plots speed, the time gap, lateral acceleration and the driver's inputs over distance, and prints lap and sector times. Either file can be a driven lap or an LTS lap. The second lap's distance is scaled to the first lap's track length, because the LTS track and the game's centreline differ by a few metres. For the stock car, the AI lap is 2.45 s slower than the single-track LTS lap (77.405 s against 74.952 s). The point-mass LTS gives 71.037 s and the dual-track LTS 77.817 s.

**Offline co-simulation with the Advanced Dual Track Model (ADTM):**

```matlab
addpath('tools/lts')
r = adtmReplay('FSLapUE/Saved/Runs/<session>/lap_01.run.json', SavePng="adtm.png");
```

It drives the logged lap again with the team's ADTM (40 states, TMeasy tyres, double-wishbone kinematics), open loop: the driver's inputs are replayed and nobody corrects the car, as when the team replays real-car logs. It plots both cars over time (speed, yaw rate, lateral acceleration, front wheel angle) and their paths. It prints the RMS differences and writes `lap_NN.adtm_input.csv` in the ADTM's input format, which the ADTM's own start script can load.

How the inputs are converted:

| FS Lap | ADTM |
|---|---|
| road wheel angle | steering wheel angle `delta_D`, from the ADTM's own steering kinematics, so the front wheels turn as in FS Lap |
| brake pedal × `Fb`, split by `brakeFront` | brake pressures `p_BFA` / `p_BRA` (bar), through the ADTM's piston area, disc radius and pad friction |
| throttle pedal | `throttle`, capped at FS Lap's system power (the ADTM limits each motor, not the 80 kW system) and zero while braking |
| aero package (ClA, CdA, balance) | copied into the ADTM vehicle |

Everything else (mass, tyres, suspension) comes from the ADTM's vehicle file (`FAUmaxTau.m` by default). The road friction scaling defaults to `default_mu0.7`, as in the team's ADTM setups. Options: `AdtmRoot`, `Vehicle`, `EnvConditions`, `SimFreq`. The ADTM folder comes from `FSLAP_ADTM_ROOT` (default `D:\FSLap_VD\advanced-dual-track-model`); its MATLAB project is opened, nothing in it is changed.

For the stock AI lap, a 77 s lap takes about 1 minute. The speed differs by 0.61 m/s RMS and the yaw rate by 0.12 rad/s RMS. The ADTM covers 1075 m against FS Lap's 1103 m, and its path drifts away from the track, as any open-loop replay does.

**Closed loop:** `adtmReplay(..., Mode="closed")` has a driver model drive the ADTM along the path driven in FS Lap. At each step it takes FS Lap's steering and pedals at the same distance, then corrects them:
- **Steering:** for the heading error, and for the lateral error (Stanley steering);
- **Pedals:** towards FS Lap's speed at that distance.

It compares both cars over distance:
- speed;
- time gained or lost;
- how far the ADTM is off the path;
- the front wheel angle its driver needed, against FS Lap's (more angle means the ADTM car understeers more);
- the paths.

It stops if the car is more than 5 m off the path. For the stock AI lap: the ADTM takes 77.630 s against FS Lap's 77.400 s to the last logged point. It is at most 1.51 m off the path (in the fast section around 420–560 m), and it needs slightly more steering. The run takes about 1 minute. It does not write the ADTM input file, because the inputs depend on the ADTM's own response.

### 4b. Driving the team's ADTM

You can drive the team's Advanced Dual Track Model (ADTM) itself, live, with the wheel, instead of FS Lap's own model.

**Using it:** Menu → **SETUP** → row **Vehicle model** → **Left / Right** switches between `FS Lap (single track)` and `ADTM (team, dual track)`.
- **Modes:** it applies in hot lap and free roam. Arcade and Erlangen keep FS Lap's own model, because their handling layer belongs to FS Lap.
- **Records:** laps on the ADTM keep their own best laps and ghosts.
- **Lap files:** `calculationKernel` names the ADTM and its source.

**How it works:**
- **Compiled into the game:** the ADTM's MATLAB code (`f_vehicleModel`: 40 states, TMeasy tyres, double-wishbone kinematics) is turned into C++ by MATLAB Coder (`tools/adtm/adtm_codegen.m`, into `Plugins/HoMoLapPhysics/Source/HoMoLapPhysics/Private/ADTM`). The game steps it with the ADTM's own Runge-Kutta scheme at 600 Hz.
- **No MATLAB needed while driving.** One step takes about 40–60 µs, about 4 % of one CPU core.
- **What FS Lap still does:** it reads the wheel, pedals and keys exactly as before (pedal ramps, driver assists, steering lock), and it keeps the lap rules, cones, penalties, timing and the world.
- **What the ADTM does:** it moves the car.
- **Input conversion,** the same as in `adtmReplay.m` (section 4a):
  - the road wheel angle becomes the ADTM steering wheel angle through the ADTM's own steering kinematics;
  - the brake becomes front and rear pressures through `Fb` and `brakeFront`;
  - the throttle is capped at the system power;
  - grass sets the road friction to 0.62.
- **Moving the car:** when the game moves the car (restart, back on track, a wall), the ADTM starts again from there, settled on its springs.

**What comes from where:**
- **From FS Lap's setup, as it is:** aero (ClA, CdA, balance), brake force and split, and system power.
- **From FS Lap's setup, as a change to the team's value:** car and driver mass, weight on the front axle, CoG height, motor torque, the tyres' peak μ, the front share of the roll stiffness and the gear ratio. FS Lap's stock setup drives the team's ADTM exactly as its vehicle file has it (240 kg, for example, although the row shows 172 + 80 kg). Each step away from stock moves the ADTM's value by the same amount (mass, weight share, CoG height) or the same factor (motor torque, gear ratio; peak μ scales the road friction). The spring pretension follows the mass and the weight split, as in `f_vehicleParameters`.
  - **Roll stiffness, front:** each axle's roll stiffness in the ADTM is (corner spring / 2 + roll spring) × track². The team's car has no roll springs, and its corner springs give the front 64.4 % of the roll stiffness. A change of the row moves stiffness from one axle's roll spring to the other's: the total roll stiffness and the ride rates stay, only the split changes, as on FS Lap's own model. One of the two roll springs then has a negative rate, so that axle is softer in roll than its corner springs alone would be. A real car gets the same split by adding an anti-roll bar at the stiffer end, which also raises the total.
- **From the ADTM vehicle file baked in at generation:** everything else, including tyres, suspension, inertias and the motors' power and speed. Today that is `FAUmaxTau.m` with `default_mu0.7`.
- **Not used by the ADTM:** load sensitivity and peak slip angle (the TMeasy tyres have their own data, not these two numbers) and torque vectoring (the ADTM gives every motor the same slip control). With the ADTM chosen, these setup rows say `(not on the ADTM)`.
- **No handbrake:** the handbrake does nothing on the ADTM, as on the real car.
- **Four motor torques (for the VCU, not used in the game yet):** the core's input can carry four motor torque commands (`Input::motorTorques`, `Tm`, Nm at each motor, FL FR RL RR) instead of the throttle. The ADTM then runs `adtm_step_torque`: the ADTM's own input path for torque commands from outside (its Simulink mode), which skips its own torque control and keeps the motor limits. The hydraulic brakes still come from the pedal. This is the input the car's VCU firmware will drive through the SIL; FS Lap's own model ignores it.
- **Force feedback:** from the ADTM's `T_Steering` (section 3). On the AI hot lap it peaks at 25.5 Nm and pulls the wheel back towards the centre 89 % of the steered time.

**Results with the stock car:**

| | FS Lap's own model | ADTM |
|---|---|---|
| AI hot lap | 77.405 s | 77.620 s, valid, 0.56 m at most off the centreline |
| 0–100 km/h | 1.577 s (arcade free roam) | 2.19 s |
| 75 m | 3.075 s | 3.54 s |
| Top speed | | 118 km/h, the motor speed limit |
| Frame rate in game | 74–75 fps | 73.7 fps |

The ADTM's 77.620 s matches the offline closed-loop replay (77.630 s).

**After the team changes the ADTM or its vehicle file:**
1. In MATLAB (needs MATLAB Coder): `addpath('tools/adtm'); adtm_codegen` (options: `AdtmRoot`, `Vehicle`, `EnvConditions`).
2. Check it against the MATLAB code: `adtm_codegen(Mex=true); adtm_check`. On the stock data, compiled and MATLAB agree to 1.9e-14.
3. Build the game and run `tools\physics_test\adtm.bat`.

Without the generated folder, FS Lap builds as before and the row says `ADTM not built yet`. The generated code carries MathWorks' sponsored-licence notice.

- **The road under the ADTM (2026-11-16):** the ADTM runs on its 3D road (`use3DRoad`): FS Lap hands it the ground's heights as a 6 x 6 m window on its 0.1 m grid around the car, moved with the car (`tools\adtm\adtm_road.m`, `HoMoLapAdtm.cpp`), so its tyres meet the real slope and camber, and a restart settles the car on the slope where it stands. On a flat track the heights are zero and the laps are those of before (77.627 s). `adtm_check` also stands the car on a 10 % slope: it pitches by atan 0.1 and rolls back at 0.80 m/s after 1 s with the brakes off (gravity alone 0.98); with 20 bar it creeps at 0.06 m/s (TMeasy has no static friction).
  - **Rolled over:** past 40 deg of roll or pitch the car stops where it is, upright, as after a crash (on FS Czech the AI spun into the bank beside the climb and rolled; past that state the generated code crashed).
  - **The team's `f_roadMu`** is called with three arguments in `f_roadContact` but uses a fourth (`t`) in its error message; MATLAB Coder refuses that. `tools\adtm\f_roadMu.m` is FS Lap's copy with only that message changed, used for the code generation; the team's repository is not changed. It can go once the team fixes theirs.

### 4c. The event tracks

Menu → **TRACK** (LEFT / RIGHT or ENTER) chooses the track for hot lap, SIL and arcade; the menu's background drives it. Erlangen and free roam keep their own. Best laps are kept per track.

| Track | Where it comes from | Length | Reference (gold ghost, "vs ... lap") |
|---|---|---|---|
| **FSG** | the LTS's centreline (`source\fsg_track.json`), mirrored back (see below) | 1103 m | the LTS lap (75.06 s), or the lap the LTS computes for your setup (section 4a) |
| **FS Czech** (Most) | the owner's drawing of the line, placed on the Czech survey office's orthophoto; heights from their terrain model DMR 5G (9 m of climb) | 989 m | Sigma 2025, 70.20 s (rear-wheel drive, the car before Tau) |
| **FS France** 2026 | Tau's endurance log (`3081-Endu.asc`) | 1165 m | Tau 2026, 84.00 s |

- **FSG:** the LTS's track had a wrong sign and was mirrored. FS Lap mirrors it back, turns it as the real site lies and starts it at the real start line, in the bottom right corner (`tools\track_to_ue.py`, `fsg_line`). Mirroring changes no lap time; the AI laps it in 77.40 s as before. How it was found: the line rebuilt from Tau's FSG 2026 log (`tools\logs\track_from_log.py fsg`) matches the mirrored LTS track (rms 15 m; unmirrored 46 m), and its standing start lands 632 m into the LTS lap. The LTS lap is moved to start there as well (a flying lap repeats); so is any lap the LTS computes for a setup.
- **From a log (FS France; the FSG check):** the logs have no GNSS, so the line is dead reckoning: heading from the yaw rate, distance from the motor speeds, scaled by the log's own check (lateral acceleration = yaw rate x speed) separately under power and off it. The lap length comes from the curvature's repeating pattern; the lap whose ends meet best is the line (FS France: within 5 m after the heading is made exactly one turn; its gyro reads about 2 % low). Its bends agree with the logged steering (r = 0.92). The start line is where the car stood when the endurance began; the reference is the car's fastest flying lap from it.
- **FS Czech, from the official Czech map data** (`tools\logs\track_fscz.py`):
  - **The line:** the owner's drawing on a satellite picture, matched to the orthophoto of the Czech survey office (CUZK, Ortofoto CR) by correlating the edges of both pictures (one clear match at x1.88). The line then has real coordinates: 989 m, in true metres and with north up. The matched line lies on the polygon's roads everywhere (checked on the orthophoto).
  - **The heights:** CUZK's terrain model DMR 5G (1 m grid, about 0.2 m accurate), along the line and as a 1 m grid 60 m around it. The climb on the top straight (the drawing's "up hill", 286 to 294 m above sea level) and the descent on the left (its "down hill", up to 13 % over 10 m) come out where the owner marked them. Across the road the ground is level within 3 %, so the line is on the road, not on the bank.
  - **Sigma's log** (`FSCZ2025Endurance.csv` in the team ADTM's inputs) gives only the reference lap: its gyro drifts (0.82-1.04 turns per lap) and its distances come out 13-14 % short of the real line. Its laps, rebuilt with their drift taken out, lie on the line within 5-6 m (rms) once scaled up by that much.
  - **Data credit:** orthophoto and DMR 5G (c) CUZK, open data (CC BY 4.0). The satellite picture the owner drew on is not in the repository; its traced line is (`vehicle-data\tracks\fscz_drawing.json`).
- **What a track is not:** the centreline between the cones. The logs give the driven line; the road width (4 m) and the cones are FS Lap's.
- **The AI there:** FS Czech 77.10 s at stock power on FS Lap's model (Sigma: 70.20 s; the AI is no expert on a tight, hilly track), FS France 76.59 s (Tau: 84.00 s). On the ADTM the AI spins on FS Czech (also with the hills taken away) and needs about 124 s: its speed plan does not suit the ADTM on that track. A driver is not affected.
- **Hills in the vehicle models:** FS Lap's own model takes the ground's slope as gravity along the ground and lighter tyre loads (rolling 1 s down the steepest part of FS Czech gains what the energy says, within 10 %). The ADTM drives its 3D road (section 4b).
- **Rebuild:** `python tools\logs\track_from_log.py fsf` (or `fscz`; `fscz-trace <picture>` traces a new drawing), `python tools\track_to_ue.py`, the import with `FSLAP_IMPORT=tracks`, a build. A new event: a log or a drawing with a known length.

### 4d. SIL: the car's VCU drives the motors

Menu → **SIL (VCU)**: a hot lap on the ADTM in which a VCU, not FS Lap, decides the four motor torques. FS Lap sends the driver's pedals and steering and the car's state (speeds, yaw rate, accelerations, motor speeds) over UDP each frame. The VCU's inverter commands come back: a speed setpoint and two torque limits per motor, as the car's Ephorus inverters get them. FS Lap then runs each inverter's speed loop between those limits at every physics step (the team's inverter model: PI 0.05 / 0.3, 18.8 Nm) and drives the ADTM with the four torques. The hydraulic brakes stay the pedal's.

1. Start the bridge first: `tools\sil\run.bat` (stand-in VCU) or `tools\sil\run.bat <path to vcu_full.dll>` (the car's firmware).
2. Choose **SIL (VCU)**. The line at the top of the screen says which VCU answers and the four inverters' states, or `waiting for the VCU` while nothing answers; then the motors give no torque.

- **The car's firmware (`--dll`):** the bridge runs the team's own closed loop from `vehicle-controls\03_SIL\vcu_full` (read, never changed): the virtual start without a car log (BMS, TS, starter), the Ephorus inverter emulator and every CAN, IMU and pedal frame the VCU takes. Only the vehicle model and the driver are FS Lap. The VCU first runs its start-up as fast as it can, then in real time once the loop closes. `vcu_full.dll` is built by `vcu_full\build.sh` from the team's `software` repository. **Not run yet:** no `vcu_full.dll` exists here, so expect the first run to need fixes.
- **The stand-in (no argument):** no firmware: the throttle asks for up to 18.8 Nm per motor within 80 kW, the inverters are always in Drive, no regeneration and no traction control. It is there to test FS Lap's side; its AI lap is 78.08 s (the ADTM's own torque control: 77.62 s).
- **Brake pressures to the VCU:** FS Lap has a brake pedal, not pressures; full pedal is sent as 40 bar front and 17 bar rear, a guess near the logs' range.
- The packet layout is at the top of `tools\sil\fslap_sil.py`. SIL laps are kept apart from other best laps and logged as mode `sil`.

## 5. The car model and the CAD

- **Bodywork, wings, undertray and wheels:** exported from the team's livery model in Blender (`tools/export_ue.py`, `tools/bake_livery_uv.py`) with the livery baked in.
- **Mechanical parts:** suspension (wishbones, pushrods, rockers, dampers, anti-roll bar), uprights, brakes, hubs, the AMK motors, main and front hoop, firewall, dash display and the team's steering wheel. They come from the 2026 NX model (`000_EV_CAD_Gesamtmodell`):
  1. Exported part by part to STL with NX Open, from a copy and never from the SVN checkout.
  2. Assembled in Blender with the assembly positions.
  3. Reduced to about 240,000 triangles and added to the game car (`tools/cad_to_ue.py`).
- **How they move:** the uprights, calipers and motors steer with the front wheels; the discs and hubs spin with the wheels; everything else is fixed to the body.
- **Steering wheel:** at its CAD position, 32.7 cm ahead of mid-wheelbase and 52 cm high, tilted −11.8°. It turns with the steering input.
- **Export rules:** the CAD export follows the assembly's MODEL reference sets. It leaves out bodies that are only linked copies of other parts, and it resets each part's working coordinate system before export. `tools/cad/README.md` explains the whole pipeline and its pitfalls.

## 6. Vehicle data in this repository

`vehicle-data/`:
- **`hardpoints.csv` / `.json`:** 34 suspension points of the 2026 car from the suspension skeleton (`S_0000_SKEL.prt`).
  - Points: wishbone inner and outer points, tie rods and toe links, pushrods, rocker pivots, dampers, rear anti-roll bar, wheel centres, contact patches and the CoG.
  - Frame: mm; x forward from the rear axle, y to the left, z up from the ground. The right side mirrors y.
  - The dampers lie across the car: the inner damper points are past the centre line.
- **`tracks/`:** the event tracks other than FSG with their reference laps (`fscz.json`, `fsf.json`) and the trace of the owner's FS Czech drawing (`fscz_drawing.json`); section 4c, `tools\logs\track_from_log.py`.
- **`TAU_SKEL_Import.csv`:** the suspension design table that drives the skeleton. It holds wheelbase, half tracks, CoG, trail, scrub, caster, kingpin, camber, roll-centre heights, anti-pitch and anti-dive, pickup offsets, steering geometry, rocker and damper geometry, and tube diameters.

## 7. Project layout

```text
FSLapUE/                          Unreal project
  FSLapUE.uproject
  Config/                         engine, input and packaging settings
  Source/FSLapUE/                 game flow, car presentation, HUD, wheel input (FSLapWheel), LTS jobs (FSLapLts), lap logging (FSLapLog), the SIL link (FSLapSil), tests (Dev/)
  Plugins/HoMoLapPhysics/         the vehicle model, track data, lap rules and AI driver (plain C++); the ADTM wrapper (HoMoLapAdtm) and its generated code (Private/ADTM)
  Content/FS/Generated/           imported assets: car, CAD parts, track, city, sound, materials (Git LFS)
tools/                            conversion, import and test scripts
  cad/                            NX Open and Blender scripts for the CAD export (README inside)
  physics_test/                   stand-alone build and test of the vehicle model (adtm.bat: the ADTM)
  adtm/                           MATLAB Coder generation of the ADTM for the game (adtm_codegen.m) and its check (adtm_check.m)
  lts/                            MATLAB: compareLaps.m (driven laps against LTS laps), adtmReplay.m (driven laps through the ADTM), lapsToMat.m (lap files as .mat)
  logs/                           the car's logs against the simulator (validate.py) and the event tracks from the logs (track_from_log.py)
  sil/                            the SIL bridge (fslap_sil.py, run.bat)
vehicle-data/                     suspension hardpoints and design table, the event tracks (tracks/)
Play FS Lap.bat                   starts the game
Update FS Lap.bat                 gets the newest version and rebuilds it; your laps and settings stay
Submit runs.bat                   sends your laps to the branch runs
VERSION.txt                       the FS Lap version (written by the sync); the game puts it into every lap file
```

The main classes:
- **`AFSLapVehiclePawn`:** runs the 600 Hz simulation, input, menus, cameras, sound, effects, replay and saving best laps.
- **`AFSLapHUD`:** draws the HUD and menus, with the colours and fonts of `FSLapStyle.h` (the team's design system).
- **`FFSLapWheel`:** reads DirectInput wheels. It searches for them on a worker thread.
- **`FFSLapLts`:** sends LTS jobs to a MATLAB worker through a file queue and reads the results.
- **`FFSLapLog`:** records each lap and writes the CSV and run files on a worker thread.
- **`HoMoLap::Simulation`:** the vehicle model and lap rules. `Simulation::external` lets another vehicle model move the car.
- **`HoMoLap::MakeAdtm`:** the team's ADTM as that model.

## 8. Tests

All tests run from PowerShell in the repository root. Close the Unreal Editor first.

| Command | What it checks |
|---|---|
| `tools\validate.ps1` | Builds the vehicle model alone and runs the AI in sim, arcade, free roam and city mode. The lap times must match (sim 77.398 s, arcade 75.359 s, Erlangen 73.972 s) with no wall contacts; in Erlangen also the bridges (right from above and below) and the R key (onto the nearest street; beside every 100 m of main road the car must be able to drive away), and the car must fly over the sharpest crest on the main roads and land again. No Unreal needed. |
| `tools\validate.ps1 -Game` | The above, plus the in-game tests below |
| `tools\slice_test.ps1 -Mode sim` (or `arcade`, `city`, `free`) | Starts the real game, lets the AI drive a lap and takes photos from around the car. Results in `FSLapUE\Saved\SliceTest\<mode>\results.txt`: lap times, fps, average and 95th-percentile frame time, the longest frame and the number of frames over 100 ms (hitches). |
| `tools\slice_test.ps1 -Mode czech` (or `france`) | The in-game hot lap on that event track, with the car's lap there as the reference (`reference=Sigma 2025 70.200`, `Tau 2026 83.996`). |
| `tools\slice_test.ps1 -Mode sil` | The SIL mode with the stand-in VCU, which the script starts and stops: the AI laps the ADTM on the inverters' torques (`sil=SIL: stand-in VCU ... inverters drive drive drive drive`). |
| `data\physics_test\ailap.exe events` (after `run.bat`) | The AI on every event track after FSG without Unreal: a valid lap at stock power and a clean one at a Tau endurance's power. |
| `tools\slice_test.ps1 -Mode keys` | Presses every key through the game and checks what each did, the mouse in the menus, the key rebinding with a pretend wheel's button, the track row, and the window and resolution settings included (108 steps). Each line also reports the frame rate and the car's speed. |
| `python tools\logs\validate.py` | Compares the car's logged test days with both vehicle models: standing starts, powertrain, braking, grip against speed, the FSG endurance. Needs the logs and the DBC; see `tools\logs\README.md` for the setup and the findings. |
| `python tools\logs\lap_gap.py <lap>.run.json` | Why a driven FSG lap is faster than the LTS lap: the driver's line or the grip used. Needs `validate.py` run once. Result: `tools\logs\README.md`, finding 8. |
| `tools\slice_test.ps1 -Mode lts` | Has the real LTS compute the single-track reference for the stock car (needs MATLAB, section 4a), then lets the AI drive a hot lap against it. Checks the reference (`reference=LTS 1-track 74.952`) and the lap files (`lap_log=`). |
| `tools\physics_test\adtm.bat` | The ADTM in the game's core without Unreal: the AI laps the FSG track (77.620 s), the car is moved and must carry on, and a free-roam standing start (0–100 km/h in 2.185 s, with the assists on). The steering torque must pull back towards the centre most of the time. The setup must reach the ADTM: 40 kg more and 75 % motor torque both slow the standing start (2.418 s and 2.402 s). A wheel with **Wheel rotation** set must steer 1:1. It must run faster than real time. Needs the generated code. |
| `tools\slice_test.ps1 -Mode adtm` | The in-game hot lap with the ADTM as the vehicle model (`vehicle_model=ADTM ...`). Add `-Adtm` to any other mode to run it with the ADTM. |

Add `-Engine <UE>` if your engine is not at `D:\UE\UE_5.8`.

## 9. Rebuilding generated assets

The assets in `FSLapUE/Content` are already built; you only need this to change them. The sources are not all in this repository.

| Asset | Tool | Needs |
|---|---|---|
| Body, wheels, livery | `tools/export_ue.py`, `tools/bake_livery_uv.py` | the team's livery model in Blender |
| CAD parts, steering wheel | `tools/cad/*` (NX), then `tools/cad_to_ue.py` (Blender), then `FSLAP_IMPORT=cad` | NX 2412 with a licence, a copy of the team CAD |
| Tracks | `tools/logs/track_from_log.py`, then `tools/track_to_ue.py` | the FSG centreline from HoMo-LAP; for the others the car logs; for FS Czech the drawing's trace and internet access to CUZK's services |
| Erlangen | `tools/erlangen_fetch.py`, then `tools/erlangen_to_ue.py`, then `FSLAP_IMPORT=erlangen` (resumes: only tiles whose file changed) | internet (Bavarian open data, Geofabrik); about 9 minutes, the import about 30 s per tile |
| Road textures | `tools/fetch_environment_assets.py` (CC0, Poly Haven) | internet |
| Sound | `tools/extract_audio.py`, `tools/make_sound_loops.py`, `tools/import_sound_ue.py` | the test-day videos |

The Unreal imports run through `tools\run_editor_script.ps1 import_ue.py FSLAP_IMPORT_OK`. Set `FSLAP_IMPORT` to `cad`, `erlangen`, `environment` or `tracks` (every track's ground) to import just that part.

## 10. Limits and plans

**Not there yet:** force feedback on FS Lap's own model (it has none; only the ADTM gives it), a four-wheel model with suspension kinematics (the hardpoints are ready for it), a Pacejka tyre model, real-car data overlays, and triple-screen or curved-screen views (the onboard view angle for one flat screen can be set). The LTS reference covers FSG only; on the other tracks the reference is a car's lap from its log. FS Austria, FS East, FS Spain and FS Italy are not there: no layout with a usable scale was found (no team logs, nothing published).

**Compared with the car's logs (2026-11-14):** see `tools\logs\README.md`. Open from it: the as-logged power and torque as a preset, and the steering lock (the logs show about ±100°, the simulator uses ±110°).

**Proposed next, in order, pending the team's answers:**
1. **Force feedback, tried on the Moza R3:** check the direction and the strength with a driver (section 3).
2. **Rig basics, tried on the rig:** the 1:1 steering (setup row **Wheel rotation**) and the onboard view angle (SETTINGS row **Onboard view angle**) are there (section 3); both need a driver's check on the R3 rig.
3. **The ADTM's tyres from FS Lap's setup.** (Mass, weight split, CoG height, motor torque, peak μ, roll stiffness split and gear ratio are there, section 4b.)
4. **Better vehicle model:** a four-wheel model and the tyre model, or live co-simulation with the team's Simulink model.
5. **VD tools:** standard test manoeuvres with automatic metrics, setup A/B blind tests, and real-car data overlays.

## 11. What is not in this repository

- **HoMo-LAP:** the web and MATLAB lap simulator.
- **Development notes and logs.**
- **The raw CAD:** neither the SVN model nor the STL exports.
- **The sound source videos.**
- **Local caches and builds:** `data/`, `dist/`, `Saved/`, `Intermediate/`.

Ask the simulator's maintainer if you need any of these.

## 12. Change log

Newest first.

- **2026-12-17 (the team's look):** the menus, the HUD and the name prompt follow High Voltage Motorsports' design system: Montserrat and Michroma, near-black panels, square corners, one red. The timing colours changed: **white** = faster, **red** = slower or invalid, a **dark red band** = penalty. The old green, gold and purple are gone; the gold ghost car stays. Colours and fonts are in `FSLapStyle.h`, the font files with their open licences in `Content/FS/Fonts`.
- **2026-12-15, night (party mode):** started with `-FSLapParty` (`"Play FS Lap.bat" -FSLapParty`), the game asks who is driving before every hot lap, SIL or arcade run from the menu and keeps everything driven, also unfinished laps, under that name in `FSLapUE\Saved\RunsParty`. `Submit runs.bat` does not send that folder. `tools\party_results.ps1` lists each driver's best lap. Free roam and Erlangen are not saved in this mode. Not in the v2026-12-15b zip.
- **2026-12-15, evening (a second team driver's feedback):**
  - **Driver assist** is off by default when a steering wheel is set up. Laps without it keep their own best times.
  - **Force feedback on FS Lap's own model too,** and no more dead wheel past the grip limit: the wheel still goes lighter there, but keeps pulling to the centre up to full lock.
  - **Inputs on screen:** brake and throttle bars and a steering bar at the speed display.
  - **Screens with Windows scaling (125 %, 150 %):** the game now sees the screen's real resolution. Before, the resolution steps were wrong and the mouse missed menu rows. This may also be the cause of the flicker when switching to borderless full screen; that is not confirmed. On such a screen the game now draws more pixels: if it runs slower, lower the graphics quality.
  - **Cockpit view:** the eye point is 50 mm lower. If you changed **Cockpit view, eye height** before, set it again.
  - **Sound:** the tyre squeal is quieter (-4 dB), and the sound has a second buffer (21 ms) against short dropouts.
- **2026-12-15 (a team driver's feedback):**
  - **Steering wheel, fixed ratio:** with **Wheel rotation** off (the default), the car's lock used to shrink with speed, so still hands turned the front wheels 7.5° at 30 km/h and 2.8° at 100 km/h: the car tightened under braking and ran wide on power. Now the ratio is the same at every speed. Keys, gamepad and arcade are unchanged.
  - **Drive torque, shift to the front:** a new setup row moves drive torque between the axles on FS Lap's own model. 0 is the split by axle load, as before. An axle never gives more than its two motors can.
  - **Brake bias** is the setup row **Brake balance, front** (it was there before).

- **2026-11-27 (team event feedback):**
  - **Drive without Unreal Engine:** a ready-to-run zip of the game is on the [Releases](https://github.com/ArcFAU/FS_LAP_SHARED/releases/latest) page (section 2, "Just drive it"). Unzip and start `FSLapUE.exe`; `Submit runs.bat` works from it too.
  - **Logo:** FS Lap has its own logo, also as the game's Windows icon.
  - **Erlangen:** one block of buildings (tile `SM_Erl_B_10_5`) kept the importer's own materials and was drawn grey in the stand-alone game. It uses the city's materials now, and the import stops if a tile keeps its own again. The release zip was replaced.
  - **Driver's view fixed to the car:** the cockpit camera no longer sways, rolls or turns into corners, so the cones stay steady in view. The old moving view is the next camera on **C**.
  - **Erlangen bridges:** a car on a bridge over walls (noise walls below it) is no longer held fast by them. The bridges' sides and undersides are no longer drawn with a smeared texture.
  - **Crests (FS Lap's own model, e.g. Erlangen):** the car goes light over a crest and leaves the ground where the crest falls away faster than gravity and downforce can pull it down; it flies until it lands, without tyre grip. The ADTM is unchanged.
  - **Open tarmac:** FSG, FS Czech and FS France have no darker road strip any more. As at a real event the course is open tarmac marked only by its cones.
  - **Lap files:** a lap's `track.name` is now its own track's ("FS Czech", "FS France", "Erlangen"); FSG keeps the LTS's `A_FSGend_3.mat`. Before, FS Czech and FS France laps were named as FSG's.
  - **Wheel rotation:** 220°, the car's own lock, is a choice now, and below it the row warns that the car can't reach full lock. At the event the R3 was set to 180° and every driver ran out of lock in the FSG hairpin; that was most of the "grip comes and goes" there.

- **2026-11-19 (Erlangen):**
  - **The city mode is the whole of Erlangen** from official open data (section 1): real terrain, 61,270 buildings and structures, roads, 166 bridges you can drive over and under, land use, 165,000 trees, 636 traffic cars, and the city boundary as a barrier. It replaces the generated city.
  - **Tab** shows the whole map (the track, or all of Erlangen), with the car on it.
  - The Erlangen minimap turns with the car.
  - **R in Erlangen** puts the car on the nearest street instead of back on the circuit.
  - Best laps in Erlangen are kept per circuit.

- **2026-11-16 (tracks):**
  - **FSG fixed:** the LTS's FSG track was mirrored (a wrong sign); it is mirrored back, lies as the real site does, and starts at the real start line (section 4c). The AI lap stays 77.40 s. Best laps driven on the mirrored track are kept in the save file but no longer shown, because their ghosts would leave the road.
  - **FS Czech and FS France:** two more tracks, chosen with the menu's new **TRACK** row (LEFT / RIGHT or ENTER) for hot lap, SIL and arcade.
  - **FS Czech from the official map data, with its hills:** placed on the Czech orthophoto (989 m) and with the heights of the DMR 5G terrain model (9 m of climb). Both vehicle models drive the hills; the ADTM now always runs on its 3D road (flat tracks give it zero heights; their laps are unchanged).

- **2026-11-15 (SIL, wheel buttons, .mat):**
  - **SIL (VCU):** a new mode in which a VCU drives the four motors through `tools\sil\run.bat`; tested with a stand-in VCU, the car's firmware needs `vcu_full.dll` (section 4d).
  - **Wheel buttons for every action** in SETTINGS (section 3). The menu has two more rows, so SETUP, SETTINGS and QUIT moved down.
  - **`.mat` lap files:** `tools/lts/lapsToMat.m`.

- **2026-11-15 (setup on the ADTM):** the front roll stiffness share and the gear ratio now act on the ADTM too (section 4b); the stock car is unchanged. The ADTM code was regenerated: its setup input has 9 values instead of 7.

- **2026-11-15 (lap collection):** `Submit runs.bat` sends your laps to the team (the branch `runs` of this repository), and `Update FS Lap.bat` updates and rebuilds the game without touching your laps or settings (section 2). Every lap file now names the FS Lap version it was driven with (`fslapVersion`, from the new `VERSION.txt`).

- **2026-11-15 (later):** the ADTM can be driven by four motor torques, the input the VCU firmware will use (section 4b). Not used in the game yet. The ADTM code was regenerated with a second step function, `adtm_step_torque`; the stock car is unchanged (77.620 s).

- **2026-11-15 (driver feedback):**
  - **Force feedback:** the wheel is reset and its motor switched on when force feedback starts (two standard commands that were missing); the wheel setup shows a status line and has a **TEST FORCE** button (section 3).
  - **Mouse:** a window that changes size or place no longer selects the row that ends up under a resting cursor.
  - **Cameras:** **C** cycles chase, cockpit, hood and nose.
  - **The driver's view:** SETTINGS has eye height, eye forward and the onboard view angle (moved there from SETUP).
  - **Steering on a wheel:** the steering assist no longer reshapes wheel input; it felt numb around the centre and then turned in sharply.
  - **Crashes while recording the screen:** most likely the exclusive full-screen problem fixed on 2026-11-14; update and start with `Play FS Lap.bat`.

- **2026-11-14 (morning):**
  - **The setup reaches the ADTM:** car and driver mass, weight on the front axle, CoG height, motor torque and peak μ now act on the ADTM, as changes to the team's values (section 4b). Rows that cannot act on it say `(not on the ADTM)`. The stock car is unchanged (AI lap 77.620 s). The ADTM code was regenerated: `adtm_step` and `adtm_init` take 7 values instead of the 3 aero values.
  - **Settings screen:** menu → **SETTINGS** has display, sound and key settings, with rebinding of the driving keys (section 3).
  - **No exclusive full screen any more:** `Play FS Lap.bat` no longer passes `-fullscreen`, and the game always uses borderless full screen. In exclusive full screen the game hung at the menu (flickering, frozen) whenever another window took the focus while it started, for example a click on a second monitor.
  - **Map:** the car is an arrow that points along its heading.
  - **Onboard view angle:** a new setup row fixes the onboard camera's vertical angle to what the rig's screen covers (section 3).
  - **Wheel buttons:** the wheel setup has two more steps that bind a wheel button to back on track and to the camera (section 3).

- **2026-11-14 (night):** first comparison with the car's logs: `tools\logs` decodes the CAN logs and compares them with the simulator. Findings in `tools\logs\README.md`: the skidpad grip and top speed agree; the simulator has more power and torque than the car showed (80 kW and 21 Nm against about 66 kW and 18.9 Nm) and launches harder; the car's steering ratio is 3.9-4.1 against the simulator's 4.25-4.38; downforce and limit braking are not confirmed by the logs; the simulator's FSG track is not the 2026 layout.
- **2026-11-14 (later):** temporary: the wheel's buttons can be throttle and brake, chosen in the wheel setup's pedal steps (section 3).
- **2026-11-14 (driver feedback):**
  - **Steering lag fixed:** the wheel went through the keyboard's smoothing, so the car followed it up to 0.24 s late. A wheel now steers directly.
  - **Wheel rotation:** a new setup row for steering 1:1 with the car (section 3).
  - **Mouse:** the menus, setup, wheel setup and pause menu work with the mouse.
  - **QUIT:** a new menu item closes FS Lap.
  - **Force feedback:** the row now says when the vehicle model is not the ADTM, which sends no force.

- **2026-11-13 (night, view keys):** hold numpad 4, 6 or 8 to see the car from its left, right or front; letting go returns to the chase or onboard camera.
- **2026-11-13 (night, fix):** the wheel setup no longer takes the steering as a pedal. A wheel without a centring spring stays turned after the steering step, and the pedal steps then picked the steering axis, so turning right braked. Setups saved that way count as not set up: do the wheel setup again.
- **2026-11-13 (night, later):** the wheel setup accepts a wheel without pedals: Enter on the throttle and brake steps with nothing pressed, then the keys or a pad drive the pedals.
- **2026-11-13 (night):** force feedback from the ADTM's steering torque, setup row **Force feedback** (section 3). Off by default; not yet tried on a force feedback wheel.
- **2026-11-13 (evening):** drive the team's ADTM (section 4b). It is compiled into the game with MATLAB Coder and chosen in the setup row **Vehicle model** (hot lap and free roam). New tests: `tools\physics_test\adtm.bat`, slice test mode `adtm` and the `-Adtm` switch.
- **2026-11-13 (later):** the complete LTS and lap data (section 4a).
  - **LTS reference:** the setup row **LTS reference** has the team's LTS compute the reference lap for the current setup (point-mass, single-track or dual-track model).
  - **Lap logging:** every completed lap is saved as a 600 Hz CSV and an LTS run file.
  - **`tools/lts/compareLaps.m`:** compares driven and LTS laps.
  - **Test mode `lts`.**
  - **`tools/lts/adtmReplay.m`:** offline co-simulation through the team's Advanced Dual Track Model. It replays a driven lap open loop, or drives the ADTM along the driven path with a driver model (`Mode="closed"`).
- **2026-11-13:** FS Lap becomes a driver-in-the-loop simulator for the vehicle dynamics team.
  - **CAD parts:** the car's mechanical parts and the team's steering wheel come from the 2026 NX model.
  - **Driver figure:** removed.
  - **Freeze fix:** the game no longer freezes for half a second every 2 s while no wheel is attached (the wheel search runs on a worker thread).
  - **Visuals:** motion blur is off, so the spinning tyres no longer smear. Skid marks sit on the surface under them. The road lines no longer look lifted.
  - **Tests:** they report hitches.
- **2026-11-12:**
  - **Wheel and pad support:** steering wheels (DirectInput, with a wheel setup screen) and Xbox-style gamepads.
  - **Maps:** the real-city maps (Erlangen, Nürnberg) are removed; the maps are the FSG track, free roam and the generated city.
- **2026-11-08 to 11-11:** the Unreal project, the car with its livery, the vehicle model port (AI lap 77.405 s), HUD, menus, setup editor, ghosts, replay, sound, the generated city with traffic, and the packaged build.
