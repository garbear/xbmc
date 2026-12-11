/*
 *  Copyright (C) 2017-2024 Team Kodi
 *  This file is part of Kodi - https://kodi.tv
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 *  See LICENSES/README.md for more information.
 */

#include "GUIDialogPeripherals.h"

#include "FileItem.h"
#include "ServiceBroker.h"
#include "dialogs/GUIDialogSelect.h"
#include "guilib/GUIComponent.h"
#include "guilib/GUIWindowManager.h"
#include "guilib/WindowIDs.h"
#include "messaging/ApplicationMessenger.h"
#include "messaging/helpers/DialogOKHelper.h"
#include "peripherals/Peripherals.h"
#include "peripherals/dialogs/GUIDialogPeripheralSettings.h"
#include "resources/LocalizeStrings.h"
#include "resources/ResourcesComponent.h"
#include "utils/StringUtils.h"
#include "utils/Variant.h"

#include <utility>

using namespace KODI;
using namespace PERIPHERALS;

CGUIDialogPeripherals::CGUIDialogPeripherals()
{
  // Initialize CGUIControl via CGUIDialogSelect
  SetID(WINDOW_DIALOG_PERIPHERALS);
}

CGUIDialogPeripherals::~CGUIDialogPeripherals() = default;

void CGUIDialogPeripherals::OnInitWindow()
{
  UpdatePeripheralsSync();
  CGUIDialogSelect::OnInitWindow();
  m_viewControl.SetSelectedItem(m_preferredPath);
}

CFileItemPtr CGUIDialogPeripherals::Select(CPeripherals& manager,
                                           int heading,
                                           const std::string& preferredPath,
                                           std::function<bool(const CPeripheral&)> filter)
{
  Reset();
  SetHeading(heading);
  SetUseDetails(true);
  m_manager = &manager;
  m_preferredPath = preferredPath;
  m_filter = std::move(filter);
  manager.RegisterObserver(this);
  Open();
  manager.UnregisterObserver(this);
  m_manager = nullptr;
  m_filter = {};
  m_preferredPath.clear();

  return IsConfirmed() ? GetSelectedFileItem() : nullptr;
}

void CGUIDialogPeripherals::Show(CPeripherals& manager)
{
  CGUIDialogPeripherals* pDialog =
      CServiceBroker::GetGUI()->GetWindowManager().GetWindow<CGUIDialogPeripherals>(
          WINDOW_DIALOG_PERIPHERALS);
  if (pDialog == nullptr)
    return;

  std::string preferredPath;
  CFileItemPtr pItem;
  do
  {
    pItem = pDialog->Select(manager, 35000, preferredPath);
    if (pItem)
    {
      preferredPath = pItem->GetPath();

      // Show an error if the peripheral doesn't have any settings
      PeripheralPtr peripheral = manager.GetByPath(pItem->GetPath());
      if (!peripheral || !peripheral->HasConfigurableSettings())
      {
        MESSAGING::HELPERS::ShowOKDialogText(CVariant{35000}, CVariant{35004});
        continue;
      }

      CGUIDialogPeripheralSettings* pSettingsDialog =
          CServiceBroker::GetGUI()->GetWindowManager().GetWindow<CGUIDialogPeripheralSettings>(
              WINDOW_DIALOG_PERIPHERAL_SETTINGS);
      if (pSettingsDialog)
      {
        // Pass peripheral item properties to settings dialog so skin authors
        // Can use it to show more detailed information about the device
        pSettingsDialog->SetProperty("vendor", pItem->GetProperty("vendor"));
        pSettingsDialog->SetProperty("product", pItem->GetProperty("product"));
        pSettingsDialog->SetProperty("bus", pItem->GetProperty("bus"));
        pSettingsDialog->SetProperty("location", pItem->GetProperty("location"));
        pSettingsDialog->SetProperty("class", pItem->GetProperty("class"));
        pSettingsDialog->SetProperty("version", pItem->GetProperty("version"));
        pSettingsDialog->SetProperty("battery", pItem->GetProperty("battery"));
        pSettingsDialog->SetProperty("batterystate", pItem->GetProperty("batterystate"));

        // Open settings dialog
        pSettingsDialog->SetFileItem(pItem.get());
        pSettingsDialog->RegisterPeripheralManager(manager);
        pSettingsDialog->Open();
        pSettingsDialog->UnregisterPeripheralManager();
      }
    }
  } while (pItem);
}

bool CGUIDialogPeripherals::OnMessage(CGUIMessage& message)
{
  switch (message.GetMessage())
  {
    case GUI_MSG_REFRESH_LIST:
    {
      if (m_manager && !m_closing && message.GetControlId() == -1)
      {
        const std::string focused = m_viewControl.GetSelectedItemPath();
        UpdatePeripheralsSync();
        m_viewControl.SetSelectedItem(focused);
        return true;
      }
    }
    default:
      break;
  }

  return CGUIDialogSelect::OnMessage(message);
}

void CGUIDialogPeripherals::FreeResources(bool immediately /* = false */)
{
  // Free GUI resources
  for (auto it = m_peripherals.begin(); it != m_peripherals.end(); ++it)
    (*it)->FreeMemory();

  // Free ancestor resources
  CGUIDialogSelect::FreeResources(immediately);
}

void CGUIDialogPeripherals::Notify(const Observable& obs, const ObservableMessage msg)
{
  switch (msg)
  {
    case ObservableMessagePeripheralsChanged:
      UpdatePeripheralsAsync();
      break;
    default:
      break;
  }
}

void CGUIDialogPeripherals::UpdatePeripheralsAsync()
{
  CGUIMessage msg(GUI_MSG_REFRESH_LIST, GetID(), -1);
  CServiceBroker::GetAppMessenger()->SendGUIMessage(msg);
}

void CGUIDialogPeripherals::UpdatePeripheralsSync()
{
  CFileItemList devices;
  m_manager->GetDirectory("peripherals://all/", devices);
  m_peripherals.Clear();
  for (const auto& item : devices)
  {
    const PeripheralPtr peripheral = m_manager->GetByPath(item->GetPath());
    if (m_filter && (!peripheral || !m_filter(*peripheral)))
      continue;

    m_peripherals.Add(item);
    if (!peripheral)
      continue;

    const PeripheralBattery battery = peripheral->GetBattery();
    item->SetProperty("batterystate", PeripheralTypeTranslator::BatteryStateToString(battery.state));
    if (battery.state == PeripheralBatteryState::WIRED)
    {
      // "Wired"
      item->SetLabel2(CServiceBroker::GetResourcesComponent().GetLocalizeStrings().Get(35013));
    }
    else if (battery.level >= 0)
    {
      // "Battery level"
      item->SetLabel2(StringUtils::Format(
          "{}: {}%", CServiceBroker::GetResourcesComponent().GetLocalizeStrings().Get(12395),
          battery.level));
      item->SetProperty("battery", battery.level);
    }
  }

  SetItems(m_peripherals);
}
