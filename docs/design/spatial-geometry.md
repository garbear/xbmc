# Spatial geometry and controller motion

**Status** Proposed

**Author** Garrett Brown, AI-assisted draft

## Summary

I want to pick up a controller, turn it, and see which picture moves in Kodi.
Games still receive the same raw sensor values.

Controllers rest at different angles. The person using a pad can teach Kodi
which orientation should look level in the preview.

## Attitude estimate

One `CRigidBody` in `xbmc/spatial` tracks each device. Its
`CImuAttitudeEstimator` lives in `xbmc/spatial/imu`.
The fixed mount rotates sensor readings into body axes.

Each pose names its body, reference frame and sample time. Position and
covariance can be unknown.

### World-rest tilt

At rest, accelerometer specific force points up in body axes. Its direction
gives tilt. Linear acceleration can disturb it.

### Yaw

All 360° of absolute yaw fit the same gravity reading. A gyro measures turns
relative to the session’s starting heading.

### Bias and noise

A packaged button map can supply a measured gyro bias, sensor noise and
neutral tilt alongside appearance. Native button bindings come from the bus.
A saved user calibration takes precedence. Each connection starts from the
selected record and learns independently, even when two pads match the same map.

Over three-second windows, Kodi compares gyro motion perpendicular to gravity
with the change in measured up. A large discrepancy can correct the perpendicular
bias in one window. A measurement taken on this connection counts as one prior
window. On reconnect, a stored seed consistent with the observed bias gets
the same weight. Later windows refine the estimate more gradually.

RMS noise is measured around each sensor’s own mean. It sets bounded
quiet-motion thresholds for the icon. If gravity stays steady while the
inherited gyro bias predicts tilt, the icon uses the observed mean rate as
its rest reference and compensates for the apparent heading drift. A slow,
steady yaw during that measurement can look like rest. The physical pose
still integrates that yaw.

Gravity cannot distinguish a constant gyro offset along up from a slow yaw.
Kodi limits automatic heading-axis refinement to residuals of at most 0.05°/s.
If heading drifts at rest, a confirmed stationary measurement can observe
all three gyro offsets.

In **Controller Configuration → Calibrate motion**, choose the physical pad
and let it rest naturally on a level surface. Three seconds of fresh samples
give the mean gyro rate in sensor axes (rad/s), each sensor’s RMS variation
(m/s² and rad/s), and a neutral body tilt from the mean specific force.

The window checks gravity, variations in both sensors and peak motion.
A single resting pose cannot identify accelerometer bias, scale, the sensor
mount or absolute heading.

Accepting saves the measurement. Retry and cancel preserve the previous
calibration. Reset clears motion calibration independently of button bindings.

## From device to image

1. **Input** retains timestamped Darwin callbacks per connection. A peripheral
   add-on supplies up to one sample per poll and marks which sensors reported
   all axes.

   Only fresh samples from the active focus interval advance the estimate.

2. **Games** animates the device shown in Peripherals. It removes the
   calibrated resting tilt and recenters displayed heading during quiet
   motion. The physical estimate retains the turn.

3. **GUI** uses a front view. Turning a level controller around gravity spins
   its image about the screen’s vertical axis. The control projects the fitted
   image about its center. Tilt-only input or a sample older than 250 ms
   gives the ordinary image.

   Before saving calibration, the selected pad appears on the middle plane
   of a wireframe cube. Its depth makes a quarter turn visible even when
   the image is edge-on. The profile image in Controller Configuration stays still.

## Compatibility and merge plan

Peripheral API 3.2 adds optional callbacks to read or write motion calibration
and resolve button features against native bus defaults. Older add-ons retain
their existing mapping path.

The optional `<motion>` element lives beside `<appearance>` in button-map XML.
It stores the resting body-to-reference quaternion in `w x y z` order,
sensor-axis gyro bias in `x y z` order, and both RMS noise measurements.

Saving updates the selected connection and the seed for future connections
matching the record. Reset restores the packaged seed when one exists.
Live estimates stay with the connection.

The peripheral API defines the storage interface. Spatial measures the
resting pose, Input applies it per connection, and Controller Configuration
lets the user take and save a measurement.

## Hardware checks

- Turn two different controller models through 90° on a level surface. The image should
  turn edge-on about its vertical centerline. Check that each calibrated
  pad settles level in its own resting orientation.

- With two pads sharing a profile, check that only the selected pad drives
  the calibration preview. Repeat after focus loss and reconnect.

- Hold an accelerometer-only remote at two inclinations and compare its
  reported world up.
