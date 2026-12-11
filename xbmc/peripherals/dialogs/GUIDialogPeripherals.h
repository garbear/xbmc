/*
 *  Copyright (C) 2017-2024 Team Kodi
 *  This file is part of Kodi - https://kodi.tv
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 *  See LICENSES/README.md for more information.
 */

#pragma once

#include "FileItem.h"
#include "FileItemList.h"
#include "dialogs/GUIDialogSelect.h"
#include "utils/Observer.h"

#include <functional>
#include <string>

namespace PERIPHERALS
{
class CPeripheral;
class CPeripherals;

/*!
 * \ingroup peripherals
 */
class CGUIDialogPeripherals : public CGUIDialogSelect, protected Observer
{
public:
  CGUIDialogPeripherals();
  ~CGUIDialogPeripherals() override;

  /*! \brief Choose a connected peripheral from the live device list. */
  CFileItemPtr Select(CPeripherals& manager,
                      int heading,
                      const std::string& preferredPath = {},
                      std::function<bool(const CPeripheral&)> filter = {});

  static void Show(CPeripherals& manager);

  // implementation of CGUIControl via CGUIDialogSelect
  bool OnMessage(CGUIMessage& message) override;
  void FreeResources(bool immediately = false) override;

  // implementation of Observer
  void Notify(const Observable& obs, const ObservableMessage msg) override;

private:
  // implementation of CGUIWindow via CGUIDialogSelect
  void OnInitWindow() override;

  void UpdatePeripheralsAsync();
  void UpdatePeripheralsSync();

  CPeripherals* m_manager = nullptr;
  CFileItemList m_peripherals;
  std::string m_preferredPath;
  std::function<bool(const CPeripheral&)> m_filter;
};
} // namespace PERIPHERALS
