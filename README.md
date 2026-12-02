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
- Joystick (PS4 DualShock) control with deadzone, speed steps, torch, and trial recording buttons
- Per-trial rosbag recording (LiDAR + velocity + operator events) with automatic transfer to laptop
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
- PS4 DualShock 4 (product 054C:09CC) — on laptop
- Laptop on same network for operation

## 0.2 Network
- Robot and laptop on same Wi‑Fi/Ethernet subnet
- Robot IP: `192.168.1.11` | Laptop IP: `192.168.1.17`
- We use:
  - `ROS_DOMAIN_ID=7`
  - `rmw_cyclonedds_cpp`
  - subnet discovery

> **Note:** If IPs change (different network), update `laptop_ip` in
> `launch/pioneer3_bringup.launch.py` AND `src/bag_recorder.cpp` (default fallback),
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

> If your LiDAR ever shows `SL_RESULT_OPERATION_TIMEOUT`, see Troubleshooting §13.4.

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

> **When you change networks**, both IPs change. Update `CYCLONEDDS_URI` on both machines,
> `laptop_ip` in `launch/pioneer3_bringup.launch.py`, and rebuild pioneer3 on the robot.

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

**Dashboard default front topic:**
```
/oak/left/image_raw/compressed
```

This gives a clear greyscale image in complete darkness. The RGB feed remains available at
`/oak/rgb/image_raw/compressed` if color is needed — change the Front topic field and click
Apply / Reconnect.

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

## 8.3 Joystick controls (PS4 DualShock 4)

| Control | Action | `/operator_events` string |
|---|---|---|
| Left stick Y | Forward / Back | `JOY_FWD` / `JOY_BACK` / `JOY_STOP` |
| Left stick X | Turn left / Right | `JOY_LEFT` / `JOY_RIGHT` / `JOY_STOP` |
| D-pad up/down | Forward / Back (same as left stick Y) | `JOY_FWD` / `JOY_BACK` / `JOY_STOP` |
| D-pad left/right | Turn left / Right (same as left stick X) | `JOY_LEFT` / `JOY_RIGHT` / `JOY_STOP` |
| ○ | Emergency stop | `JOY_EMERGENCY_STOP` |
| ✕ | Torch ON / OFF toggle | `TORCH_ON` / `TORCH_OFF` |
| □ | ACQUIRE / END (rosbag recording) | `ACQUIRE` / `END` |
| △ | Apply / Reconnect topics | — |
| L1 / R1 | Linear speed −/+ | `JOY_LIN_SPEED_DOWN` / `JOY_LIN_SPEED_UP` |
| L2 / R2 | Angular speed −/+ (analog, fires on half-press) | `JOY_ANG_SPEED_DOWN` / `JOY_ANG_SPEED_UP` |

GUI buttons also publish events:

| Button | `/operator_events` string |
|---|---|
| ▲ / ▼ / ⟲ / ⟳ press | `BTN_FWD_PRESS` / `BTN_BACK_PRESS` / `BTN_LEFT_PRESS` / `BTN_RIGHT_PRESS` |
| ▲ / ▼ / ⟲ / ⟳ release | `BTN_FWD_RELEASE` / `BTN_BACK_RELEASE` / `BTN_LEFT_RELEASE` / `BTN_RIGHT_RELEASE` |
| STOP | `BTN_STOP` |
| TORCH ON / TORCH OFF | `TORCH_ON` / `TORCH_OFF` |
| ACQUIRE / END | `ACQUIRE` / `END` |

**Deadzone:** `JOY_DEADZONE = 4000` in `dashboard_window.hpp`. Left stick at neutral → robot
stops. Increase to `8000`–`12000` if stick drift causes unwanted creep at rest.

**Deadman:** teleop must be enabled via the GUI checkbox. Joystick axes and buttons only take
effect when "Enable teleop (deadman)" is checked.

---

# 9) Torch / Aux trigger

Service provided by base controller:
- `/pioneer_base/torch_pulse` — single pulse, turns light ON (High mode)
- `/pioneer_base/torch_off` — 3-pulse sequence, cycles light to OFF

The light cycles: High → Low → Strobe → Off. Before trials, manually cycle to Off.
The dashboard TORCH ON button will always bring it to High on first press.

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
- **⏺ ACQUIRE** (dashboard button or joystick □): calls `/bag_recorder/start_recording` —
  starts `ros2 bag record` with a timestamped name under `/home/easel/bags/`
- **⏹ END** (dashboard button or joystick □): calls `/bag_recorder/stop_recording` —
  flushes the bag cleanly, then `rsync`s to `kush@192.168.1.17:~/bags/` automatically

Each bag records three topics:

| Topic | Type | Contents |
|---|---|---|
| `/scan` | `sensor_msgs/msg/LaserScan` | LiDAR data |
| `/cmd_vel` | `geometry_msgs/msg/Twist` | Velocity commands sent to robot |
| `/operator_events` | `std_msgs/msg/String` | Timestamped log of every button/joystick action |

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
| `laptop_ip` | `192.168.1.17` | Laptop IP — update in `launch/pioneer3_bringup.launch.py` when network changes |
| `laptop_dir` | `~/bags` | Destination on laptop |
| `robot_dir` | `/home/easel/bags` | Where bags are saved on robot |
| `scan_topic` | `/scan` | Topic to record |

---

# 11) Working with bags manually (inspect, replay, extract)

Bags are transferred automatically to `~/bags/` on the laptop after each trial (§10).
This section covers what to do with them afterward.

## 11.1 Install MCAP support (laptop, one-time)
```bash
sudo apt install ros-jazzy-rosbag2-storage-mcap
```

Verify:
```bash
ros2 bag info --help   # mcap should appear in the storage list
```

## 11.2 Inspect a bag
```bash
ros2 bag info ~/bags/session_<timestamp>
```
Expected output: topic names, types, message counts, duration, start/end timestamps.

Example from a 20-second trial:
```
Files:             session_20260527_154217_0.mcap
Duration:          20.072973504s
Messages:          565
Topic information: Topic: /cmd_vel | Count: 398
                   Topic: /operator_events | Count: 25
                   Topic: /scan | Count: 142
```

## 11.3 Replay a bag (e.g. to re-examine LiDAR in dashboard)

Terminal 1 — play the bag:
```bash
ros2 bag play ~/bags/session_<timestamp> --loop
```

Terminal 2 — open dashboard:
```bash
ros2 run pioneer_dashboard_app pioneer_dashboard_app
```

The LiDAR mini-view will animate the recorded scan data as if the robot were live.
Set Scan topic to `/scan` and click **Apply / Reconnect**.

Useful playback flags:
```bash
--rate 0.5            # half speed
--start-offset 10.0   # skip first 10 s
--topics /scan        # replay only one topic
--start-paused        # pause at start; step with →
```

## 11.4 Echo operator events from a bag
```bash
ros2 bag play ~/bags/session_<timestamp> &
ros2 topic echo /operator_events
```
This shows every ACQUIRE, END, TORCH_ON, JOY_FWD, etc. event with its timestamp —
useful for aligning bag data against Qualisys motion capture timelines.

## 11.5 Extract to CSV (for R / MATLAB)

Install the `rosbags` Python library (no ROS sourcing needed):
```bash
pip install rosbags --break-system-packages
```

Save as `extract_bag.py` and run with `python3 extract_bag.py`:
```python
from rosbags.rosbag2 import Reader
from rosbags.typesys import Stores, get_typestore
import csv, pathlib

bag_path = pathlib.Path('/home/kush/bags/session_<timestamp>')
typestore = get_typestore(Stores.ROS2_JAZZY)

with Reader(bag_path) as reader:
    # cmd_vel → linear_x, angular_z per timestamp
    with open('cmd_vel.csv', 'w', newline='') as f:
        w = csv.writer(f)
        w.writerow(['timestamp_ns', 'linear_x', 'angular_z'])
        for conn, ts, raw in reader.messages(connections=[
                c for c in reader.connections if c.topic == '/cmd_vel']):
            msg = typestore.deserialize_cdr(raw, conn.msgtype)
            w.writerow([ts, msg.linear.x, msg.angular.z])

    # operator_events → event string per timestamp
    with open('operator_events.csv', 'w', newline='') as f:
        w = csv.writer(f)
        w.writerow(['timestamp_ns', 'event'])
        for conn, ts, raw in reader.messages(connections=[
                c for c in reader.connections if c.topic == '/operator_events']):
            msg = typestore.deserialize_cdr(raw, conn.msgtype)
            w.writerow([ts, msg.data])
```

Output: `cmd_vel.csv` and `operator_events.csv` ready to load in R or MATLAB.
Timestamps are nanoseconds since Unix epoch — divide by `1e9` to get seconds.

## 11.6 Filter / subset a bag
```bash
ros2 bag convert \
  --input ~/bags/session_<timestamp> \
  --output ~/bags/session_<timestamp>_filtered \
  --output-options filter.yaml
```

`filter.yaml`:
```yaml
output_bags:
  - uri: ~/bags/session_<timestamp>_filtered
    storage_id: mcap
    topics:
      - /scan
      - /cmd_vel
      - /operator_events
```

---

# 12) Laptop-first Git workflow (recommended)

## 12.1 Edit on laptop → push
```bash
cd ~/ros2_ws/src/pioneer3
git pull    # always pull before editing
git add -A
git commit -m "Describe your change"
git push
```

## 12.2 Robot pulls + rebuild + restart service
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

## 12.3 Rebuild dashboard on laptop only
```bash
cd ~/ros2_ws
colcon build --symlink-install \
  --packages-select pioneer_dashboard_app \
  --base-paths src/pioneer3/pioneer_dashboard_app
source install/setup.bash
```

No robot-side rebuild or restart needed for dashboard-only changes.

---

# 13) Troubleshooting (field-focused)

## 13.1 No topics visible on laptop after network change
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

## 13.2 Dashboard opens then immediately closes
You're running it from an SSH terminal. GUI applications cannot open windows over SSH without
X forwarding. Open a terminal **physically on your laptop desktop** and run the dashboard from there.

## 13.3 LiDAR not showing in dashboard widget
```bash
ros2 topic hz /scan --window 50
ros2 node info /pioneer_dashboard_app | grep scan
```

## 13.4 LiDAR timeout / SL_RESULT_OPERATION_TIMEOUT
ModemManager is grabbing `/dev/ttyUSB0`. On robot:
```bash
sudo systemctl stop ModemManager || true
sudo systemctl disable ModemManager || true
sudo systemctl restart pioneer_robot.service
```

## 13.5 Bag rsync fails after network change
Update `laptop_ip` in `launch/pioneer3_bringup.launch.py`, rebuild pioneer3 on the robot,
restart the service. Also re-run `ssh-copy-id` if the laptop's SSH host key changed.

## 13.6 Joystick stick drift causing robot to creep at neutral
Increase `JOY_DEADZONE` in `pioneer_dashboard_app/include/pioneer_dashboard_app/dashboard_window.hpp`:
```cpp
static constexpr int JOY_DEADZONE = 4000;  // increase to 8000–12000 if drifting
```
Rebuild dashboard only (§12.3).

## 13.7 Front camera dark / no image in low light
The OAK-D-Pro RGB camera has an IR cut filter and cannot benefit from IR illumination.
Use the mono left camera + IR flood instead:
- Set dashboard Front topic to `/oak/left/image_raw/compressed`
- Ensure `i_pipeline_type: RGBStereo` and `i_floodlight_brightness: 1200` in `config/oak_rgb_only.yaml`
- Restart robot service after yaml changes

## 13.8 Duplicate node-name warnings (image_republisher)
```bash
pkill -f "image_transport republish" || true
pkill -f oak_image_republisher || true
sudo systemctl restart pioneer_robot.service
```

## 13.9 Joystick not detected
```bash
ls /dev/input/js0
cat /proc/bus/input/devices | grep -A 4 "js\|Joystick\|Controller"
```

---

# Appendix A — Pioneer 3-DX speed specifications

| Parameter | Value |
|---|---|
| Max continuous speed | 1.2 m/s |
| Peak speed | 1.6 m/s |
| ARIA `setTransVelMax` in `base_controller.cpp` | 1200 mm/s (1.2 m/s) |
| ARIA `setRotVelMax` in `base_controller.cpp` | 300 deg/s |
| Dashboard linear slider range | 0 – 1.20 m/s (default 0.80 m/s) |
| Dashboard angular slider range | 0 – 3.00 rad/s (default 1.20 rad/s) |

---

# Appendix B — Known-good topic names and QoS

When the robot stack is healthy, you should see these from the laptop:

## B.1 Required topics
- LiDAR scan: `/scan` (`sensor_msgs/msg/LaserScan`)
- Front mono IR: `/oak/left/image_raw/compressed` (`sensor_msgs/msg/CompressedImage`) ← **default**
- Front RGB (available, not default): `/oak/rgb/image_raw/compressed`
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

## B.2 QoS expectations
- `/scan` publisher: RELIABLE — subscriber must also be RELIABLE
- Image topics: RELIABLE (dashboard subscribes RELIABLE)

## B.3 Health check (fast)
```bash
ros2 topic hz /scan --window 50
ros2 node info /pioneer_dashboard_app | sed -n '1,90p'
ros2 service list | grep -E "(torch|bag_recorder)"
```

---

# Appendix C — Day-of-experiment quick start

## C.1 Robot (power-on)
1. Power on Pioneer 3-DX
2. Press **AUX1** on User Control Panel until red LED lights (enables 5V for relay)
3. Wait ~60–90 seconds for systemd bringup
4. Confirm running (optional):
```bash
ssh -t easel@192.168.1.11 'systemctl status pioneer_robot.service --no-pager'
```

## C.2 Laptop (operator)
Open a terminal **on the desktop** (not SSH):
```bash
# Verify feeds
ros2 topic list | egrep "(/scan|/oak/left/image_raw|/rear/image_raw)"
ros2 topic hz /scan --window 50

# Launch dashboard
ros2 run pioneer_dashboard_app pioneer_dashboard_app
```

## C.3 If something is missing
- No topics at all → check `CYCLONEDDS_URI` peer IPs, run `ros2 daemon stop && ros2 daemon start`
- `/scan` missing or unstable → disable ModemManager on robot (§13.4)
- Camera missing → replug USB cameras and restart service
- Bags not transferring to laptop → check `laptop_ip` in `launch/pioneer3_bringup.launch.py`, check SSH key (§10.2)

Restart service (from laptop):
```bash
ssh -t easel@192.168.1.11 'sudo systemctl restart pioneer_robot.service'
```

---

# Appendix D — OAK-D-Pro camera configuration reference

Configuration file: `config/oak_rgb_only.yaml`

Key parameters for low-light operation:

| Parameter | Type | Value | Notes |
|---|---|---|---|
| `i_pipeline_type` | init | `RGBStereo` | Enables mono left/right cameras |
| `i_enable_ir` | init | `true` | Required to use IR flood |
| `i_floodlight_brightness` | init | `1200` | IR flood mA (0–1500); restart required to change |
| `i_laser_dot_brightness` | init | `0` | Depth projector — leave off |
| `i_fps` | init | `10.0` | Lower FPS = more photons per frame |
| `rgb.r_exposure` | runtime | `33000` | Max shutter (µs); tune via rqt live |
| `rgb.r_iso` | runtime | `1600` | Max gain; tune via rqt live |
| `rgb.r_whitebalance` | runtime | `3500` | Kelvin; increase to reduce red shift |

Runtime (`r_`) parameters can be changed live via rqt without restarting:
```
Plugins → Configuration → Parameter Reconfigure → oak node
```

Init (`i_`) parameters require a service restart to take effect.

---

# Appendix E — v2 public-demo dashboard (LiDAR-primary layout)

A second operator layout for outreach and public demonstrations (e.g. STEMfest-style events),
where onlookers watch the LiDAR scan rather than the camera. It is built from the same sources
as the experiment dashboard, so joystick, torch, ACQUIRE/END and `/operator_events` behave
identically. Use the standard dashboard (§8.2) for trials.

| | Experiment dashboard (§8.2) | v2 public-demo dashboard |
|---|---|---|
| Executable | `pioneer_dashboard_app` | `pioneer_dashboard_app_v2` |
| Main view | Front camera, rear as PiP, mini LiDAR in left column | LiDAR scan, front and rear stacked as labeled PiP tiles top-right |
| Front default | `/oak/left/image_raw/compressed` (mono IR) | `/oak/rgb/image_raw/compressed` (RGB) |
| Window title | Pioneer Dashboard | Pioneer Dashboard v2 |

## E.1 Build (laptop)
The §12.3 build command builds both executables:
```bash
cd ~/ros2_ws
colcon build --symlink-install \
  --packages-select pioneer_dashboard_app \
  --base-paths src/pioneer3/pioneer_dashboard_app
source install/setup.bash
ros2 pkg executables pioneer_dashboard_app   # should list both
```

## E.2 Run (laptop)
Plug in the PS4 controller first (the joystick is only opened at startup), then:
```bash
ros2 run pioneer_dashboard_app pioneer_dashboard_app_v2
```

Notes:
- **One dashboard at a time.** Both use the node name `pioneer_dashboard_app` and both publish `/cmd_vel`.
- **Lighting.** The RGB sensor has an IR-cut filter, so the front tile is dark in low light.
  For a dim room, type `/oak/left/image_raw/compressed` in the Front field and press Apply / Reconnect.
- **LiDAR scale.** The main view uses the same full-range scaling as the mini view, so indoor
  returns sit in the inner rings.
- **PiP tiles** never cover scan points: the plot is fitted to the area left of the tile column.
  A missing feed shows a placeholder instead of swapping tile positions.
