# Pioneer 3-DX Live Experiments Stack (ROS 2 Jazzy)
## Build from scratch → Auto-bringup on boot → Laptop operator dashboard

## Project provenance (where this started)

This work **started from** the original Pioneer 3-DX course repository by **z1910335**:
- Original repo (starting point): https://github.com/z1910335/Pioneer-3-DX-with-ROS-2

That original repo focused on a baseline bringup (base control + LiDAR + RViz + keyboard teleop).
**This repo extends it for live experiments**, adding:
- Headless bringup on boot (`systemd`) for field use
- Dual-camera pipeline (front OAK-D-Pro mono IR + rear USB camera)
- Standalone Qt operator dashboard (front IR mono + PiP rear + mini LiDAR + teleop + torch)
- Joystick (PS-style) control with deadzone, speed steps, torch, and trial recording buttons
- Per-trial LiDAR rosbag recording with automatic transfer to laptop
- Torch/cue light toggle via Pioneer DIGOUT (OD6) + relay, controlled from dashboard
- Laptop-first ops workflow (multi-machine ROS 2 + repeatable commands)
- Physical sensor mast (monopod + stack light + cue light + machined aluminum plates)

---

# 0) Hardware + network assumptions

## 0.1 Hardware
- Pioneer 3‑DX with onboard PC
- RPLIDAR A1 (USB) — mounted at top of mast on machined aluminum plate
- OAK‑D‑Pro (USB) — front camera, mounted on mast via CAMVATE 75mm VESA plate
- Rear USB webcam (Logitech Brio 101) — mounted on mast rear clamp
- IFOOTAGE Round Base Monopod A300 — primary sensor mast bolted to robot top deck
- LUBAN 3-layer stack light (no buzzer) — mounted below LiDAR on custom aluminum plate
- SmallRig RM01 mini LED cue light — mounted below front camera
- Insignia 4-port powered USB hub — mounted on robot base for RPLIDAR + rear camera
- 5V 1-channel relay module (optocoupler isolated) — wired to Pioneer User I/O OD6 (pin 14)
- SEAMAGIC rechargeable work light — wired through relay for torch toggle
- PS-style USB/Bluetooth gamepad (e.g. DualShock or clone) — on laptop
- Laptop on same network for operation

## 0.2 Network
- Robot and laptop on same Wi‑Fi/Ethernet subnet
- Robot IP: `192.168.1.11` | Laptop IP: `192.168.1.17`
- We use:
  - `ROS_DOMAIN_ID=7`
  - `rmw_cyclonedds_cpp`
  - subnet discovery

> **Note:** If IPs change (different network), update `laptop_ip` in `src/bag_recorder.cpp`
> and the `CYCLONEDDS_URI` peer address in `~/.bashrc` on both machines.

## 0.3 Workspace layout

The repo lives at `~/ros2_ws/src/pioneer3/` and contains all packages as subdirectories.
The dashboard app is at `pioneer3/pioneer_dashboard_app/`. There should be **no** standalone
`pioneer_dashboard_app/` directly under `src/` — if one exists from an earlier setup, delete it:
```bash
rm -rf ~/ros2_ws/src/pioneer_dashboard_app
```

---

# 1) Robot PC — Fresh install (Ubuntu 24.04 + ROS 2 Jazzy)

## 1.1 Install ROS 2 Jazzy
```bash
sudo apt update
sudo apt install -y ros-jazzy-desktop
source /opt/ros/jazzy/setup.bash
ros2 --help
```

## 1.2 Base tools + rosdep
```bash
sudo apt update
sudo apt install -y git make g++ cmake \
  python3-colcon-common-extensions python3-rosdep python3-vcstool
sudo rosdep init || true
rosdep update
```

## 1.3 Permissions (serial + camera)
```bash
sudo usermod -a -G dialout $USER
sudo usermod -a -G video $USER
```
Log out/in (or reboot).

## 1.4 Recommended DDS (robot + laptop)
```bash
sudo apt update
sudo apt install -y ros-jazzy-rmw-cyclonedds-cpp
```

---

# 2) Robot PC — Install sensor and camera dependencies

## 2.1 LiDAR (RPLIDAR A1) driver
We use `sllidar_ros2` in this stack.

```bash
cd ~/ros2_ws/src
git clone https://github.com/Slamtec/sllidar_ros2.git
```

> If your LiDAR ever shows `SL_RESULT_OPERATION_TIMEOUT`, see Troubleshooting §11.2.

## 2.2 Front camera (OAK‑D‑Pro): `depthai_ros_driver`
```bash
sudo apt update
sudo apt install -y ros-jazzy-depthai-ros-driver
```

### 2.2.1 OAK permissions (udev rules)
If you see "Insufficient permissions … X_LINK_UNBOOTED":
- Install depthai udev rules
- Replug camera or reboot

## 2.3 Rear camera (USB): `v4l2_camera`
```bash
sudo apt update
sudo apt install -y ros-jazzy-v4l2-camera v4l-utils
v4l2-ctl --list-devices
ls -l /dev/video*
```

---

# 3) Robot PC — Install ARIA (Pioneer base control)

This project uses ARIA to send velocity commands to the Pioneer base and to control digital output pins.

## 3.1 Install/build ARIA
Expected paths:
- Header: `/usr/local/Aria/include/Aria.h`
- Library: `/usr/local/Aria/lib/libAria.so`

```bash
ls /usr/local/Aria/include/Aria.h
ls /usr/local/Aria/lib | grep -i aria
```

If not present, build from source (AriaCoda or your lab's distribution) and verify the same paths exist.

---

# 4) Get this repo + build the robot workspace

## 4.1 Workspace
```bash
mkdir -p ~/ros2_ws/src
cd ~/ros2_ws/src
git clone https://github.com/kushtoby/Pioneer-3-DX-with-ROS-2.git pioneer3
```

## 4.2 Install ROS deps + build
```bash
cd ~/ros2_ws
rosdep install --from-paths src --ignore-src -r -y
colcon build --symlink-install
source install/setup.bash
```

---

# 5) Standard environment (robot + laptop)

Add to `~/.bashrc` on **BOTH** machines:
```bash
# ROS 2 Jazzy
source /opt/ros/jazzy/setup.bash

# Workspace overlay
if [ -f ~/ros2_ws/install/setup.bash ]; then
  source ~/ros2_ws/install/setup.bash
fi

# Multi-machine ROS2
export ROS_DOMAIN_ID=7
export RMW_IMPLEMENTATION=rmw_cyclonedds_cpp
unset ROS_LOCALHOST_ONLY
export ROS_AUTOMATIC_DISCOVERY_RANGE=SUBNET

# Qt platform (laptop only — needed if dashboard shows blank window)
export QT_QPA_PLATFORM=xcb

# Force CycloneDDS peer discovery by IP (required when multicast is unreliable)
# On laptop: point at robot IP
export CYCLONEDDS_URI="<CycloneDDS><Domain><Discovery><Peers><Peer address=\"192.168.1.11\"/></Peers></Discovery></Domain></CycloneDDS>"
# On robot: point at laptop IP instead (192.168.1.17)
```

Apply:
```bash
source ~/.bashrc
ros2 daemon stop
ros2 daemon start
```

> **When you change networks**, both IPs change. Update `CYCLONEDDS_URI` on both machines
> and `laptop_ip` in `src/bag_recorder.cpp`, then rebuild pioneer3 on the robot.

---

# 6) Robot bringup (manual)

The **robot** runs a single launch file (headless) that starts:
- base controller
- bag recorder
- LiDAR
- OAK front camera (RGBStereo pipeline — publishes mono IR + RGB)
- rear USB camera

```bash
source /opt/ros/jazzy/setup.bash
source ~/ros2_ws/install/setup.bash
ros2 launch pioneer3 pioneer3_robot.launch.py
```

## 6.1 Front camera — OAK-D-Pro in low-light / IR mode (recommended)

The OAK-D-Pro has an onboard IR flood light and a left/right mono camera pair that can see IR light.
For low-light and dark environments (dim ambient, dark corners), use the **mono left camera** with
IR flood enabled instead of the RGB camera.

The pipeline type is set to `RGBStereo` in `config/oak_rgb_only.yaml`, which enables both the RGB
and the mono cameras. The IR flood is set to 1200 mA.

**Dashboard default topic** (already set in code):
```
/oak/left/image_raw/compressed
```

This gives a clear greyscale image in complete darkness. The RGB feed remains available at
`/oak/rgb/image_raw/compressed` if color is needed.

### Why not RGB in low light?
The OAK-D-Pro RGB sensor has an IR cut filter — it physically blocks IR light. The mono cameras
do not. In dim red ambient + dark corner environments, the mono + IR flood combination gives
a far cleaner image than RGB at any exposure setting.

### Tuning IR flood brightness (rqt, live)
```
Plugins → Configuration → Parameter Reconfigure → oak node
→ camera.i_floodlight_brightness   (0–1500 mA, current: 1200)
```
This is an `i_` parameter — changes require a service stop/start or yaml edit + service restart.

---

# 7) Auto-start on boot (robot)

## 7.1 Start script
```bash
mkdir -p ~/bin
nano ~/bin/start_pioneer_robot.sh
```

Paste:
```bash
#!/usr/bin/env bash
set -e

source /opt/ros/jazzy/setup.bash
source /home/easel/ros2_ws/install/setup.bash

export ROS_DOMAIN_ID=7
export RMW_IMPLEMENTATION=rmw_cyclonedds_cpp
unset ROS_LOCALHOST_ONLY
export ROS_AUTOMATIC_DISCOVERY_RANGE=SUBNET

# Point CycloneDDS at laptop IP — update this if laptop IP changes
export CYCLONEDDS_URI="<CycloneDDS><Domain><Discovery><Peers><Peer address=\"192.168.1.17\"/></Peers></Discovery></Domain></CycloneDDS>"

exec ros2 launch pioneer3 pioneer3_robot.launch.py
```

```bash
chmod +x ~/bin/start_pioneer_robot.sh
```

## 7.2 systemd service
```bash
sudo nano /etc/systemd/system/pioneer_robot.service
```

Paste:
```ini
[Unit]
Description=Pioneer Robot Bringup + Sensors (headless)
After=network-online.target
Wants=network-online.target

[Service]
Type=simple
User=easel
WorkingDirectory=/home/easel/ros2_ws
ExecStart=/home/easel/bin/start_pioneer_robot.sh
Restart=on-failure
RestartSec=2

[Install]
WantedBy=multi-user.target
```

Enable:
```bash
sudo systemctl daemon-reload
sudo systemctl enable pioneer_robot.service
sudo systemctl start pioneer_robot.service
```

Check:
```bash
systemctl status pioneer_robot.service --no-pager
journalctl -u pioneer_robot.service -n 120 --no-pager -l
```

---

# 8) Laptop operator workflow (dashboard)

## 8.1 Verify robot topics are visible (laptop)
```bash
ros2 daemon stop && ros2 daemon start
ros2 topic list | egrep "(/scan|/oak/left/image_raw|/rear/image_raw)"
ros2 topic hz /scan --window 50
```

## 8.2 Run the dashboard (laptop)
```bash
source /opt/ros/jazzy/setup.bash
source ~/ros2_ws/install/setup.bash
ros2 run pioneer_dashboard_app pioneer_dashboard_app
```

Dashboard defaults:
- Front: `/oak/left/image_raw/compressed` (mono IR — works in dark environments)
- Rear: `/rear/image_raw`
- Scan: `/scan`
- cmd_vel: `/cmd_vel`

> **Important:** Run the dashboard from a terminal physically open on your laptop desktop,
> not from an SSH session. SSH sessions cannot open GUI windows.

## 8.3 Joystick controls (PS-style gamepad)

| Button | Action |
|---|---|
| Left stick Y | Forward / Back |
| Left stick X | Turn left / Right |
| ○ | STOP (emergency) |
| ✕ | Torch ON / OFF toggle |
| □ | START / STOP TRIAL (rosbag recording) |
| △ | Apply / Reconnect topics |
| L1 / R1 | Linear speed −/+ |
| L2 / R2 | Angular speed −/+ |

**Deadzone:** `JOY_DEADZONE = 12000` (37% of stick travel). Left stick at neutral → robot actively
brakes. Increase deadzone in `dashboard_window.hpp` if stick drift causes unwanted movement.

---

# 9) Torch / Aux trigger

Service provided by base controller:
- `/pioneer_base/torch_pulse` — single pulse, turns light ON (High mode)
- `/pioneer_base/torch_off` — 3-pulse sequence, cycles light to OFF

The light cycles: High → Low → Strobe → Off. Before trials, manually cycle to Off.
The dashboard ON button will always bring it to High on first press.

Test from laptop:
```bash
ros2 service list | grep torch
ros2 service call /pioneer_base/torch_pulse std_srvs/srv/Trigger "{}"
ros2 service call /pioneer_base/torch_off std_srvs/srv/Trigger "{}"
```

Tunable parameters (no rebuild needed):
```bash
ros2 param set /pioneer_base torch_pulse_ms 300    # pulse width in ms
ros2 param set /pioneer_base torch_gap_ms 500      # gap between off-sequence pulses
```

**Wiring reference (Pioneer User I/O, 20-pin IDC):**

| Pin | Signal | Use |
|---|---|---|
| 14 | OD6 | Relay IN signal |
| 18 | Vcc (5V) | Relay VCC |
| 20 | GND | Relay GND |

AUX1 power must be enabled on the Pioneer User Control Panel (press AUX1 until red LED lights).

---

# 10) Trial recording (LiDAR rosbag)

## 10.1 How it works
- **⏺ START TRIAL** (dashboard button or joystick □): calls `/bag_recorder/start_recording` —
  starts `ros2 bag record /scan` with a timestamped name under `/home/easel/bags/`
- **⏹ STOP TRIAL** (dashboard button or joystick □): calls `/bag_recorder/stop_recording` —
  flushes the bag cleanly, then `rsync`s to `kush@192.168.1.17:~/bags/` automatically

Bags are named `session_YYYYMMDD_HHMMSS` — every trial uniquely identified.

## 10.2 Prerequisites (one-time SSH key setup, robot → laptop)
```bash
# On robot:
ssh-keygen -t ed25519 -N "" -f ~/.ssh/id_ed25519
ssh-copy-id kush@192.168.1.17
ssh -o BatchMode=yes kush@192.168.1.17 'echo OK'

# On laptop (ensure SSH server is running):
sudo apt install -y openssh-server
sudo systemctl enable ssh && sudo systemctl start ssh
```

## 10.3 Verify bags on laptop
```bash
ls ~/bags/
ros2 bag info ~/bags/session_<timestamp>
```

## 10.4 Tunable parameters

| Parameter | Default | Description |
|---|---|---|
| `laptop_user` | `kush` | Username on laptop for rsync |
| `laptop_ip` | `192.168.1.17` | Laptop IP — update when network changes |
| `laptop_dir` | `~/bags` | Destination on laptop |
| `robot_dir` | `/home/easel/bags` | Where bags are saved on robot |
| `scan_topic` | `/scan` | Topic to record |

> **When laptop IP changes:** update `laptop_ip` default in `src/bag_recorder.cpp`,
> rebuild `pioneer3` on the robot, restart the service.

---

# 11) Laptop-first Git workflow (recommended)

## 11.1 Edit on laptop → push
```bash
cd ~/ros2_ws/src/pioneer3
git pull    # always pull before editing
git add -A
git commit -m "Describe your change"
git push
```

## 11.2 Robot pulls + rebuild + restart service
```bash
ssh -t easel@192.168.1.11 '
  source /opt/ros/jazzy/setup.bash &&
  cd ~/ros2_ws/src/pioneer3 && git pull &&
  cd ~/ros2_ws &&
  colcon build --symlink-install --packages-select pioneer3 &&
  sudo systemctl restart pioneer_robot.service &&
  systemctl status pioneer_robot.service --no-pager
'
```

## 11.3 Rebuild dashboard on laptop only
```bash
cd ~/ros2_ws
colcon build --symlink-install \
  --packages-select pioneer_dashboard_app \
  --base-paths src/pioneer3/pioneer_dashboard_app
source install/setup.bash
```

No robot-side rebuild or restart needed for dashboard-only changes.

---

# 12) Troubleshooting (field-focused)

## 12.1 No topics visible on laptop after network change
CycloneDDS multicast is unreliable across different routers. Fix: set static peer IPs.

```bash
# Check your current laptop IP first:
ip addr show | grep "inet "

# Then set CYCLONEDDS_URI in ~/.bashrc with the robot's current IP:
export CYCLONEDDS_URI="<CycloneDDS><Domain><Discovery><Peers><Peer address=\"<ROBOT_IP>\"/></Peers></Discovery></Domain></CycloneDDS>"

# Flush and restart:
ros2 daemon stop && sleep 2 && ros2 daemon start && sleep 3
ros2 topic list
```

Do the same on the robot's `start_pioneer_robot.sh` pointing at the laptop IP, then restart the service.

## 12.2 Dashboard opens then immediately closes
You're running it from an SSH terminal. GUI applications cannot open windows over SSH without
X forwarding. Open a terminal **physically on your laptop desktop** and run the dashboard from there.

## 12.3 LiDAR not showing in dashboard widget
```bash
# Confirm /scan is publishing:
ros2 topic hz /scan --window 50

# Confirm dashboard subscribed:
ros2 node info /pioneer_dashboard_app | grep scan
```

## 12.4 LiDAR timeout / SL_RESULT_OPERATION_TIMEOUT
ModemManager is grabbing `/dev/ttyUSB0`. On robot:
```bash
sudo systemctl stop ModemManager || true
sudo systemctl disable ModemManager || true
sudo systemctl restart pioneer_robot.service
```

## 12.5 Bag rsync fails after network change
The laptop IP is hardcoded in `src/bag_recorder.cpp` (`laptop_ip` default). Update it, rebuild
`pioneer3` on the robot, restart the service. Also re-run `ssh-copy-id` if the laptop's SSH host
key changed.

## 12.6 Joystick stick drift causing robot to creep at neutral
Increase `JOY_DEADZONE` in `pioneer_dashboard_app/include/pioneer_dashboard_app/dashboard_window.hpp`:
```cpp
static constexpr int JOY_DEADZONE = 12000;  // increase to 16000 if still drifting
```
Rebuild dashboard only (§11.3).

## 12.7 Front camera dark / no image in low light
The OAK-D-Pro RGB camera has an IR cut filter and cannot benefit from IR illumination.
Use the mono left camera + IR flood instead:
- Set dashboard Front topic to `/oak/left/image_raw/compressed`
- Ensure `i_pipeline_type: RGBStereo` and `i_floodlight_brightness: 1200` in `config/oak_rgb_only.yaml`
- Restart robot service after yaml changes

## 12.8 Duplicate node-name warnings (image_republisher)
```bash
pkill -f "image_transport republish" || true
pkill -f oak_image_republisher || true
sudo systemctl restart pioneer_robot.service
```

---

# Appendix A — Known-good topic names and QoS

When the robot stack is healthy, you should see these from the laptop:

## A.1 Required topics
- LiDAR scan: `/scan` (`sensor_msgs/msg/LaserScan`)
- Front mono IR: `/oak/left/image_raw/compressed` (`sensor_msgs/msg/CompressedImage`)
- Front RGB (available but not default): `/oak/rgb/image_raw/compressed`
- Rear RGB: `/rear/image_raw` (`sensor_msgs/msg/Image`)
- Velocity command: `/cmd_vel` (`geometry_msgs/msg/Twist`)
- Torch ON service: `/pioneer_base/torch_pulse` (`std_srvs/srv/Trigger`)
- Torch OFF service: `/pioneer_base/torch_off` (`std_srvs/srv/Trigger`)
- Bag start: `/bag_recorder/start_recording` (`std_srvs/srv/Trigger`)
- Bag stop: `/bag_recorder/stop_recording` (`std_srvs/srv/Trigger`)

```bash
ros2 topic list -t | egrep "(/scan|/oak|/rear|/cmd_vel)"
ros2 service list | egrep "(torch|bag_recorder)"
```

## A.2 QoS expectations
- `/scan` publisher: RELIABLE — subscriber must also be RELIABLE
- Image topics: RELIABLE (dashboard subscribes RELIABLE)

```bash
ros2 topic info /scan -v | head -n 20
```

## A.3 Health check (fast)
```bash
ros2 topic hz /scan --window 50
ros2 node info /pioneer_dashboard_app | sed -n '1,90p'
```

---

# Appendix B — Day-of-experiment quick start

## B.1 Robot (power-on)
1. Power on Pioneer 3-DX
2. Wait ~60–90 seconds for systemd bringup
3. Confirm running (optional):
```bash
ssh -t easel@192.168.1.11 'systemctl status pioneer_robot.service --no-pager'
```

## B.2 Laptop (operator)
Open a terminal **on the desktop** (not SSH):
```bash
# Verify feeds
ros2 topic list | egrep "(/scan|/oak/left/image_raw|/rear/image_raw)"
ros2 topic hz /scan --window 50

# Launch dashboard
ros2 run pioneer_dashboard_app pioneer_dashboard_app
```

## B.3 If something is missing
- No topics at all → check `CYCLONEDDS_URI` peer IPs, run `ros2 daemon stop && ros2 daemon start`
- `/scan` missing or unstable → disable ModemManager on robot (§12.4)
- Camera missing → replug USB cameras and restart service
- Bags not transferring to laptop → check `laptop_ip` in bag_recorder, check SSH key (§10.2)

Restart service (from laptop):
```bash
ssh -t easel@192.168.1.11 'sudo systemctl restart pioneer_robot.service'
```

---

# Appendix C — OAK-D-Pro camera configuration reference

Configuration file: `config/oak_rgb_only.yaml`

Key parameters for low-light operation:

| Parameter | Type | Value | Notes |
|---|---|---|---|
| `i_pipeline_type` | init | `RGBStereo` | Enables mono left/right cameras |
| `i_enable_ir` | init | `true` | Required to use IR flood |
| `i_floodlight_brightness` | init | `1200` | IR flood mA (0–1500); restart required to change |
| `i_laser_dot_brightness` | init | `0` | Depth projector — leave off for RGB-only use |
| `i_fps` | init | `10.0` | Lower FPS = more photons per frame |
| `rgb.r_exposure` | runtime | `33000` | Max shutter (µs); tune via rqt live |
| `rgb.r_iso` | runtime | `1600` | Max gain; tune via rqt live |
| `rgb.r_whitebalance` | runtime | `3500` | Kelvin; increase to reduce red shift |

Runtime (`r_`) parameters can be changed live via rqt without restarting:
```
Plugins → Configuration → Parameter Reconfigure → oak node
```

Init (`i_`) parameters require a service restart to take effect.
