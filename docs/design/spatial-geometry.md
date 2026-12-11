# Spatial observations and controller motion

**Status** Proposed for author and maintainer review. AI-assisted draft.

## Summary for author review

Moving a controller should identify its picture in Peripherals. Players can
choose the resting angle that looks level for each pad. Games keep receiving
driver motion in sensor axes. The change extends the peripheral add-on API and
introduces an optional pose source for the existing gamecontroller skin control.
The physical estimate also works when the window loses focus. Author review
should confirm the default game-input focus policy and the skin and add-on APIs.

## Frames and observations

A pose describes body B in reference A. A unit Hamilton quaternion, stored as
x, y, z, w, maps B directions into A. Positions and translations are metres,
angular rates are radians per second, and specific force is metres per second
squared. A named frame has an owner and a generation. A body can be a sensor,
controller, or system chassis. A gravity session establishes up and has arbitrary
initial yaw. Registering it to a surveyed world frame requires an independently
known relationship. GUI pixels have no implied calibration to a metric screen.

`PoseEstimate` holds position and orientation independently. Each covariance
block is optional. Angular error acts on the left in reference axes.
`PoseSample::WithMount` applies an exact child mount, including the lever arm
and its effect on known covariance. `InReference` changes reference axes.
Both keep the original acquisition, receipt, source and session. Missing
position, angular uncertainty or cross-covariance can leave a transformed
component unknown. `IPoseSource` returns a copy for a reader.

`SampleStamp` identifies the connection, ordered sample and stream segment.
Device acquisition time has its own clock and epoch when available. A local
steady-clock receipt timestamps every observation. Integration uses elapsed
acquisition time when present and receipt intervals otherwise. An observation
read twice still describes the same instant.

## From IMU to controller

In `xbmc/spatial/imu`, `CImuAttitudeTracker` accepts ordered `ImuSample` values
from a named sensor. Its fixed mount rotates sensor readings into body axes. Near
gravity, specific force measures up. Gyro integration adds relative heading.
The internal session uses +Y up. An output-basis rotation can express the
result in a different convention. Tilt can be available from acceleration
alone. A full attitude needs a valid angular rate. Lost continuity or an
integration interval over 250 ms starts a new session.

The estimator keeps the existing three-second quiet-window behavior. Changes
in gravity constrain gyro bias perpendicular to up. A slow steady turn about
up is indistinguishable from a bias on that axis. The quiet window refines
only small heading-axis residuals. Its rate and noise estimates belong to the
connection. Accelerometer and gyro RMS noise measure variation about the mean.

A confirmed stationary measurement yields body up, sensor-axis mean gyro rate,
and both RMS noises. It cannot measure the sensor mount, accelerometer scale
or absolute heading. Controller calibration interprets that resting up as image
neutral and combines it with the sensor statistics for persistence. The
optional button-map motion record still stores neutral in w, x, y, z order,
gyro bias in x, y, z order and the two noise magnitudes. A saved record takes
precedence over the packaged seed. Reset rereads the effective packaged record.
Retry and cancel discard the measurement window independently of tracking.

## Acquisition and display

Darwin buffers timestamped callbacks by connection. A reused player index gets
a new source. Peripheral add-ons report which sensor axes arrived in a poll.
Input feeds each accepted packet to one tracker, then delivers the raw physical
observation and associated sensor pose to attached physical observers.
Supported macOS versions enable GameController background monitoring.
The game-input path applies focus and controller-enable settings independently
and tracks delivery for each handler. Reactivation can deliver current game
state without adding a physical measurement.

Each controller view owns its heading-return history and applies image neutral
only for controller presentation. A skin can use an explicit
`<posesource>peripherals://…</posesource>` for undecorated attitude from the
specified connection. A configured texture takes priority over profile artwork,
including dynamic labels. Bindings follow item changes. An unbound control, an
unavailable orientation or a pose older than 250 ms draws the ordinary image.
Projection uses the fitted image centre, pixel aspect, current camera, parent
clip and projected bounds. The optional motion frame in the calibration preview
keeps a quarter-turn visible.

## Compatibility, limits and merge plan

The first implementation commit supplies frame, time, pose, gravity and
transform contracts with geometry tests. The second adds the mounted IMU
tracker, estimation, stationary measurement and algorithm tests. Input,
peripheral storage, rendering and the calibration workflow come afterwards.
The controller series builds on Kodi master independently of SmartHome. Native
Darwin product identification and layout are needed for first-party button
maps keyed by model, button count and axis count.

On upstream master, peripheral API 3.2 appends version-gated calibration
callbacks. The release base already uses 3.2 for complete input reports, so
its SDK appends calibration in 3.3. Binary add-ons that provide these callbacks
need the SDK for their target branch. Existing skins keep the gamecontroller
entry point and existing mapped button input. Core owns samples
because backend acquisition and multiple readers share one device connection.
Skin or add-on polling cannot reconstruct intermediate callbacks.

The manual validation procedure uses two pads with the same profile and covers
calibration retry/cancel/reset, a quarter turn, focus loss and reconnect.
Replays can verify integration and presentation numerically.

## SmartHome extension

The release-branch integration reuses the two foundations and the controller
series. ROS code lives in `smarthome/ros2`. A controller publisher subscribes
to the connection's accepted raw samples and the sensor attitude associated
with that very sample. It preserves the host IMU topic and identifies the
connection in the message frame and DDS publisher identity. Both body and
reference axes change from controller right/up/back to ROS forward/left/up.
The publisher pairs the steady and ROS system clocks once for the connection.
It maps each receipt through that fixed offset, preserving the interval between
closely spaced samples. A backward system clock step or return from simulated
time establishes a new offset. During simulation, header time is unspecified.

The existing gamecontroller control supports two explicit ROS source schemes.
For example, a door HUD can bind its texture to a supplied fused attitude:

```xml
<control type="gamecontroller">
  <texture>door.png</texture>
  <posesource>ros-imu:///oasis/macbook/input/imu#macbook/darwin/inputdevice/0</posesource>
  <posefit>true</posefit>
</control>
```

`ros-imu-raw://` selects estimation from angular rate and specific force on
the named topic. Views with the same binding share a subscription and tracker.
The fused binding reads a valid orientation directly. The header frame names
the sensor. The binding assumes a +Z-up, session-relative ROS reference and
converts both bases into the controller view convention. There is no implied
world registration or translation. An optional frame suffix selects the
sensor on a multiplexed topic. Omitting the suffix pins the first sensor that
produces a pose for that binding. The DDS reader queues up to 128 messages
before selecting the frame, so one sensor can still be read when another
publishes immediately after it. Each binding retains its latest accepted pose.
Changing the source releases the old subscription.

Receipt uses a monotonic clock. A nonzero valid ROS header stamp also supplies
acquisition time. The adapter distinguishes publisher replacement, clock epoch,
invalid ordering, and stream continuity. A zero header uses receipt timing.
Dropped raw publications break integration when DDS supplies sequence metadata.
For sensor_msgs/Imu, a first covariance entry of −1 marks an absent channel and
an all-zero matrix leaves uncertainty unknown. A publisher that silently
re-zeros its external yaw without changing any observable stream identity
cannot announce that session through this message format.

### Vehicle displays

Each named vehicle owns independently stamped attitude and velocity. The AHRS
producer has already applied the sensor mount and publishes base_link with
+X forward and +Z up. Its odometry yaw starts a local session. The measured
forward_twist topic supplies signed speed of the body origin relative to
ground in body axes. Other velocity components are unavailable. Moving that
velocity to a different point would require angular velocity and a lever arm.
The scalar contract has no operation that changes its origin.

Roll, pitch and yaw use fixed-axis X, Y, Z with
`R = Rz(yaw) Ry(pitch) Rx(roll)`. Geometric tilt is the angle between transformed
body up and reference up. The vehicle producer's RPY-coordinate covariance is
converted into a left angular error in reference axes. Displayed uncertainties
use the appropriate local Jacobian. Singular or unsupported uncertainties stay
unknown, including tilt uncertainty at an exactly aligned or inverted pole.

The HUD converts SI to degrees and regional speed units at display time. A
fresh signed zero appears as zero. A missing, invalid or more-than-one-second-old
channel yields an empty label. The train HUD uses each value's availability and
shows the uncertainty prefix only with a valid uncertainty. Yaw wraps for
display and remains relative to the AHRS reference. Incoming measurements are
never transported through formatted labels.
