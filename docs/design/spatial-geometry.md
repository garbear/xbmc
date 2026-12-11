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

Peripheral API 3.2 appends version-gated callbacks. Existing skins keep the
gamecontroller entry point and existing mapped button input. Core owns samples
because backend acquisition and multiple readers share one device connection.
Skin or add-on polling cannot reconstruct intermediate callbacks.

The manual validation procedure uses two pads with the same profile and covers
calibration retry/cancel/reset, a quarter turn, focus loss and reconnect.
Replays can verify integration and presentation numerically.
