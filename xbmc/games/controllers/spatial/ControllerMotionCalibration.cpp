/*
 *  Copyright (C) 2026 Team Kodi
 *  This file is part of Kodi - https://kodi.tv
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 *  See LICENSES/README.md for more information.
 */

#include "ControllerMotionCalibration.h"

#include "ServiceBroker.h"
#include "dialogs/GUIDialogOK.h"
#include "dialogs/GUIDialogProgress.h"
#include "dialogs/GUIDialogYesNo.h"
#include "guilib/GUIComponent.h"
#include "guilib/GUIWindowManager.h"
#include "guilib/WindowIDs.h"
#include "peripherals/Peripherals.h"
#include "peripherals/devices/PeripheralJoystick.h"
#include "peripherals/dialogs/GUIDialogPeripherals.h"
#include "resources/LocalizeStrings.h"
#include "resources/ResourcesComponent.h"
#include "utils/StringUtils.h"

#include <chrono>
#include <thread>

using namespace KODI;
using namespace PERIPHERALS;
using namespace std::chrono_literals;

namespace
{
constexpr int HEADING = 35115;

std::shared_ptr<CPeripheralJoystick> SelectDevice(CGUIWindowManager& windows,
                                                  const GAME::ControllerPtr& profile,
                                                  const std::string& mapping)
{
  auto& manager = CServiceBroker::GetPeripherals();
  const auto canCalibrate = [](const CPeripheral& device)
  {
    return device.Type() == PERIPHERAL_JOYSTICK &&
           static_cast<const CPeripheralJoystick&>(device).CanCalibrateMotion();
  };

  PeripheralVector devices;
  manager.GetPeripheralsWithFeature(devices, FEATURE_JOYSTICK);
  std::string preferred;
  bool available = false;
  for (const auto& device : devices)
  {
    if (device->IsHidden() || !canCalibrate(*device))
      continue;

    available = true;
    if (device->FileLocation() == mapping)
    {
      preferred = mapping;
      break;
    }
    if (preferred.empty() && profile && device->ControllerProfile() == profile)
      preferred = device->FileLocation();
  }
  if (!available)
  {
    CGUIDialogOK::ShowAndGetInput(HEADING, 35117);
    return {};
  }

  auto* dialog = windows.GetWindow<CGUIDialogPeripherals>(WINDOW_DIALOG_PERIPHERALS);
  if (!dialog)
    return {};

  const auto selected = dialog->Select(manager, 35113, preferred, canCalibrate);
  if (!selected)
    return {};

  const auto device = manager.GetByPath(selected->GetPath());
  if (!device || !canCalibrate(*device))
  {
    CGUIDialogOK::ShowAndGetInput(HEADING, 35117);
    return {};
  }
  return std::static_pointer_cast<CPeripheralJoystick>(device);
}

enum class CaptureResult
{
  READY,
  FAILED,
  CANCELED,
};

CaptureResult Capture(CGUIWindowManager& windows, CPeripheralJoystick& stick)
{
  auto* progress = windows.GetWindow<CGUIDialogProgress>(WINDOW_DIALOG_PROGRESS);
  if (!progress || !stick.BeginMotionCalibration())
    return CaptureResult::FAILED;

  progress->SetHeading(HEADING);
  int message = 35118;
  progress->SetText(message);
  progress->SetPercentage(0);
  progress->Open();
  auto result = CaptureResult::FAILED;
  const auto deadline = std::chrono::steady_clock::now() + 8s;
  while (progress->IsActive() && std::chrono::steady_clock::now() < deadline)
  {
    progress->Progress();
    if (progress->IsCanceled())
    {
      result = CaptureResult::CANCELED;
      break;
    }
    const auto state = stick.MotionCalibrationProgress();
    if (!state || state->fraction >= 1.0)
    {
      if (state && state->ready)
        result = CaptureResult::READY;
      break;
    }
    const int status = !state->stable ? 35120 : state->fraction > 0.0 ? 35119 : 35118;
    if (status != message)
    {
      progress->SetText(status);
      message = status;
    }
    progress->SetPercentage(static_cast<int>(100.0 * state->fraction));
    std::this_thread::sleep_for(16ms);
  }
  progress->Close(true);
  return result;
}

CGUIDialogYesNo::DialogResult ConfirmCalibration(CGUIWindowManager& windows,
                                                 const CPeripheralJoystick& stick)
{
  auto* dialog = windows.GetWindow<CGUIDialogYesNo>(WINDOW_DIALOG_YES_NO);
  if (!dialog)
    return CGUIDialogYesNo::DIALOG_RESULT_CANCEL;

  dialog->SetProperty("MotionCalibration.Device", stick.FileLocation());
  dialog->SetProperty("MotionCalibration.Icon", stick.GetIcon());
  const auto result = CGUIDialogYesNo::ShowAndGetInput(HEADING, 35121, 222, 190, 35123, 0);
  dialog->SetProperty("MotionCalibration.Device", "");
  dialog->SetProperty("MotionCalibration.Icon", "");
  return result;
}
} // namespace

void GAME::CalibrateControllerMotion(const ControllerPtr& profile, const std::string& mapping)
{
  auto& windows = CServiceBroker::GetGUI()->GetWindowManager();
  const auto stick = SelectDevice(windows, profile, mapping);
  if (!stick)
    return;

  const auto& strings = CServiceBroker::GetResourcesComponent().GetLocalizeStrings();
  const auto prompt = StringUtils::Format(strings.Get(35116), stick->DeviceName());
  using Dialog = CGUIDialogYesNo;
  const auto choice = Dialog::ShowAndGetInput(HEADING, prompt, 222, 335, 13007, 0);
  if (choice == Dialog::DIALOG_RESULT_CUSTOM)
  {
    if (Dialog::ShowAndGetInput(HEADING,
                                StringUtils::Format(strings.Get(35124), stick->DeviceName())))
    {
      if (!stick->ResetMotionCalibration())
        CGUIDialogOK::ShowAndGetInput(HEADING, 35125);
    }
    return;
  }
  if (choice != Dialog::DIALOG_RESULT_YES)
    return;

  for (;;)
  {
    const auto result = Capture(windows, *stick);
    if (result == CaptureResult::CANCELED)
      break;
    const bool ready = result == CaptureResult::READY;
    const auto action = ready ? ConfirmCalibration(windows, *stick)
                              : Dialog::ShowAndGetInput(HEADING, 35122, 222, 35123, "", 0);
    if (ready && action == Dialog::DIALOG_RESULT_YES)
    {
      if (stick->AcceptMotionCalibration())
        return;
      CGUIDialogOK::ShowAndGetInput(HEADING, 35125);
      break;
    }
    if (action != (ready ? Dialog::DIALOG_RESULT_CUSTOM : Dialog::DIALOG_RESULT_YES))
      break;
  }
  stick->CancelMotionCalibration();
}
