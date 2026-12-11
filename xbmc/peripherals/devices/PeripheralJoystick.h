/*
 *  Copyright (C) 2014-2024 Team Kodi
 *  This file is part of Kodi - https://kodi.tv
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 *  See LICENSES/README.md for more information.
 */

#pragma once

#include "Peripheral.h"
#include "XBDateTime.h"
#include "games/controllers/ControllerTypes.h"
#include "input/joysticks/JoystickTypes.h"
#include "input/joysticks/interfaces/IDriverReceiver.h"
#include "input/spatial/ControllerPose.h"
#include "spatial/IPoseSource.h"
#include "threads/CriticalSection.h"
#include "utils/math/Quaternion.h"

#include <cstdint>
#include <future>
#include <memory>
#include <span>
#include <string>
#include <vector>

namespace KODI
{
namespace JOYSTICK
{
class CDeadzoneFilter;
class CRumbleGenerator;
class IButtonMap;
class IDriverHandler;
struct JoystickInputReport;
class IControllerMotionObserver;
class IInputHandler;
} // namespace JOYSTICK

namespace KEYMAP
{
class CKeymapHandling;
} // namespace KEYMAP
} // namespace KODI

namespace PERIPHERALS
{
class CPeripherals;

/*!
 * \ingroup peripherals
 */
class CPeripheralJoystick : public CPeripheral, //! @todo extend CPeripheralHID
                            public KODI::JOYSTICK::IDriverReceiver,
                            public KODI::SPATIAL::IPoseSource
{
public:
  CPeripheralJoystick(CPeripherals& manager,
                      const PeripheralScanResult& scanResult,
                      CPeripheralBus* bus);

  ~CPeripheralJoystick(void) override;

  // implementation of CPeripheral
  bool InitialiseFeature(const PeripheralFeature feature) override;
  void OnUserNotification() override;
  bool TestFeature(PeripheralFeature feature) override;
  void ResetDefaultSettings() override;
  void RegisterJoystickDriverHandler(KODI::JOYSTICK::IDriverHandler* handler,
                                     bool bPromiscuous) override;
  void UnregisterJoystickDriverHandler(KODI::JOYSTICK::IDriverHandler* handler) override;
  KODI::JOYSTICK::IDriverReceiver* GetDriverReceiver() override { return this; }
  KODI::KEYMAP::IKeymap* GetKeymap(const std::string& controllerId) override;
  CDateTime LastActive() const override { return m_lastActive; }
  void SetLastActive(const CDateTime& lastActive) override;
  KODI::GAME::ControllerPtr ControllerProfile() const override;
  void SetControllerProfile(const KODI::GAME::ControllerPtr& controller) override;
  PeripheralBattery GetBattery() const override;

  bool OnButtonMotion(unsigned int buttonIndex, bool bPressed);
  bool OnHatMotion(unsigned int hatIndex, KODI::JOYSTICK::HAT_STATE state);
  bool OnAxisMotion(unsigned int axisIndex, float position, bool focusedAtCapture = true);
  void OnInputFrame(std::span<const KODI::JOYSTICK::MotionSample> samples = {});
  std::optional<KODI::SPATIAL::WorldRestTilt> GetWorldRestTilt() const;
  std::optional<KODI::SPATIAL::AttitudeObservation> GetPose() const;
  uint64_t MotionSourceId() const { return m_motionSourceId; }
  float FilterAxis(unsigned int axisIndex, float position, int& center, unsigned int& range) const;
  bool WantsInputReports();
  void OnInputReport(const KODI::JOYSTICK::JoystickInputReport& report);
  void ReleaseControllerInput() override;
  std::optional<KODI::SPATIAL::PoseSample> GetPoseSample() const override;
  KODI::UTILS::Quaternion GetNeutralOrientation() const;

  void RegisterMotionObserver(KODI::JOYSTICK::IControllerMotionObserver* observer);
  void UnregisterMotionObserver(KODI::JOYSTICK::IControllerMotionObserver* observer);

  using CalibrationProgress = KODI::JOYSTICK::CControllerPose::CalibrationProgress;

  bool CanCalibrateMotion() const;
  bool BeginMotionCalibration();
  std::optional<CalibrationProgress> MotionCalibrationProgress() const;
  void CancelMotionCalibration();
  bool AcceptMotionCalibration();
  bool ResetMotionCalibration();

  // implementation of IDriverReceiver
  bool SetMotorState(unsigned int motorIndex, float magnitude) override;

  /*!
   * \brief Get the name of the driver or API providing this joystick
   */
  const std::string& Provider(void) const { return m_strProvider; }

  /*!
   * \brief Get the specific port number requested by this joystick
   *
   * This could indicate that the joystick is connected to a hardware port
   * with a number label; some controllers, such as the Xbox 360 controller,
   * also have LEDs that indicate the controller is on a specific port.
   *
   * \return The 0-indexed port number, or JOYSTICK_PORT_UNKNOWN if no port is requested
   */
  int RequestedPort(void) const { return m_requestedPort; }

  /*!
   * \brief Get the number of elements reported by the driver
   */
  unsigned int ButtonCount(void) const { return m_buttonCount; }
  unsigned int HatCount(void) const { return m_hatCount; }
  unsigned int AxisCount(void) const { return m_axisCount; }
  unsigned int MotorCount(void) const { return m_motorCount; }
  bool SupportsPowerOff(void) const { return m_supportsPowerOff; }

  /*!
   * \brief Set joystick properties
   */
  void SetProvider(const std::string& provider) { m_strProvider = provider; }
  void SetRequestedPort(int port) { m_requestedPort = port; }
  void SetButtonCount(unsigned int buttonCount) { m_buttonCount = buttonCount; }
  void SetHatCount(unsigned int hatCount) { m_hatCount = hatCount; }
  void SetAxisCount(unsigned int axisCount) { m_axisCount = axisCount; }
  void SetMotorCount(unsigned int motorCount); // specialized to update m_features
  void SetSupportsPowerOff(bool bSupportsPowerOff); // specialized to update m_features
  void SetBattery(const PeripheralBattery& battery);

protected:
  void InitializeDeadzoneFiltering(KODI::JOYSTICK::IButtonMap& buttonMap);
  void InitializeControllerProfile(KODI::JOYSTICK::IButtonMap& buttonMap);

  void InitializeMotionCalibration();
  void ApplyMotionCalibration(const std::optional<KODI::JOYSTICK::MotionCalibration>& calibration,
                              bool measuredOnConnection = false);
  bool StoreMotionCalibration(const std::optional<KODI::JOYSTICK::MotionCalibration>& calibration);

  void PowerOff();

  struct DriverHandler
  {
    KODI::JOYSTICK::IDriverHandler* handler;
    bool bPromiscuous;
    bool motionLive{false};
  };

  // State parameters
  std::string m_strProvider;
  int m_requestedPort{JOYSTICK_NO_PORT_REQUESTED};
  unsigned int m_buttonCount = 0;
  unsigned int m_hatCount = 0;
  unsigned int m_axisCount = 0;
  unsigned int m_motorCount = 0;
  bool m_supportsPowerOff = false;
  bool m_calibrationStorage{false};
  bool m_hasImu{false};
  KODI::UTILS::Quaternion m_iconNeutral;
  const uint64_t m_motionSourceId;
  KODI::JOYSTICK::CControllerPose m_pose{m_motionSourceId};
  std::optional<KODI::JOYSTICK::MotionState> m_motion;
  bool m_connected{true};
  CDateTime m_lastActive;
  PeripheralBattery m_battery;

  // Input clients
  std::unique_ptr<KODI::KEYMAP::CKeymapHandling> m_appInput;
  std::unique_ptr<KODI::JOYSTICK::CRumbleGenerator> m_rumbleGenerator;
  std::unique_ptr<KODI::JOYSTICK::IInputHandler> m_joystickMonitor;
  std::unique_ptr<KODI::JOYSTICK::IButtonMap> m_buttonMap;
  std::unique_ptr<KODI::JOYSTICK::CDeadzoneFilter> m_deadzoneFilter;
  std::vector<DriverHandler> m_driverHandlers;
  std::vector<KODI::JOYSTICK::IControllerMotionObserver*> m_motionObservers;

  // Synchronization parameters
  CCriticalSection m_handlerMutex;
  mutable CCriticalSection m_poseMutex;
  mutable CCriticalSection m_batteryMutex;
};
} // namespace PERIPHERALS
