/*
 *  Copyright (C) 2026 Team Kodi
 *  This file is part of Kodi - https://kodi.tv
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 *  See LICENSES/README.md for more information.
 */

#include "GUIInfoManager.h"
#include "ServiceBroker.h"
#include "guilib/GUIComponent.h"
#include "guilib/GUIListItem.h"
#include "guilib/guiinfo/GUIInfo.h"
#include "guilib/guiinfo/GUIInfoLabel.h"
#include "guilib/guiinfo/GUIInfoLabels.h"
#include "guilib/guiinfo/GUIInfoProvider.h"
#include "guilib/guiinfo/GUIInfoProviders.h"
#include "smarthome/guiinfo/IPowerMeterHUD.h"
#include "smarthome/guiinfo/IPropertyHUD.h"
#include "smarthome/guiinfo/ISystemHealthHUD.h"
#include "smarthome/guiinfo/IVehicleHUD.h"
#include "smarthome/guiinfo/SmartHomeGuiInfo.h"
#include "smarthome/guiinfo/SmartHomeProperty.h"
#include "utils/Variant.h"

#include <array>
#include <optional>

#include <gtest/gtest.h>

using namespace KODI::SMART_HOME;

namespace
{
class TestGUIComponent : public CGUIComponent
{
public:
  TestGUIComponent() : CGUIComponent(false)
  {
    m_guiInfoManager = std::make_unique<CGUIInfoManager>();
    CServiceBroker::RegisterGUI(this);
  }
  ~TestGUIComponent() override { CServiceBroker::UnregisterGUI(); }
};

class TestPropertyProvider : public KODI::GUILIB::GUIINFO::CGUIInfoProvider
{
public:
  bool InitCurrentItem(CFileItem*) override { return false; }

  bool GetLabel(std::string& value,
                const CFileItem*,
                int,
                const KODI::GUILIB::GUIINFO::CGUIInfo& info,
                std::string*) const override
  {
    if (info.GetInfo() == SMARTHOME_PROPERTY)
    {
      EXPECT_EQ("station", info.GetData3());
      EXPECT_EQ("traction_voltage", info.GetData5());
      EXPECT_EQ("float32", info.GetData6());
      EXPECT_TRUE(info.GetData7().empty() || info.GetData7() == "{:.1f} V");
      return FormatSmartHomeProperty(7.843f, info.GetData7(), value);
    }
    if (info.GetInfo() == SMARTHOME_POWER_METER_VOLTAGE ||
        info.GetInfo() == SMARTHOME_POWER_METER_CURRENT ||
        info.GetInfo() == SMARTHOME_POWER_METER_POWER ||
        info.GetInfo() == SMARTHOME_POWER_METER_CURRENT_SHARE)
    {
      EXPECT_EQ("station", info.GetData3());
      EXPECT_EQ("power_meter_0", info.GetData5());
      double number = 4.567;
      if (info.GetInfo() == SMARTHOME_POWER_METER_VOLTAGE)
        number = 7.843;
      else if (info.GetInfo() == SMARTHOME_POWER_METER_CURRENT)
        number = 1.234;
      else if (info.GetInfo() == SMARTHOME_POWER_METER_CURRENT_SHARE)
      {
        EXPECT_EQ("power_meter_1", info.GetData6());
        number = CalculateCurrentShare(1.3, 2.0);
      }
      return FormatSmartHomeNumber(number, info.GetData7(), value);
    }
    if (info.GetInfo() == SYSTEM_BUILD_VERSION)
    {
      value = "22.0";
      return true;
    }
    return false;
  }

  bool GetInt(int&, const CGUIListItem*, int, const KODI::GUILIB::GUIINFO::CGUIInfo&) const override
  {
    return false;
  }

  bool GetBool(bool&,
               const CGUIListItem*,
               int,
               const KODI::GUILIB::GUIINFO::CGUIInfo&) const override
  {
    return false;
  }
};

class TestPropertyHUD : public IPropertyHUD
{
public:
  std::optional<SmartHomePropertyValue> Property(const std::string&,
                                                 const std::string&,
                                                 SmartHomePropertyType,
                                                 std::chrono::milliseconds) override
  {
    return 7.843f;
  }
};

class TestSystemHealthHUD : public ISystemHealthHUD
{
public:
  bool IsActive(const std::string& systemName,
                std::chrono::milliseconds timeout,
                SystemActivitySource source) override
  {
    return systemName == "station" && timeout == expectedTimeout && source == activeSource;
  }
  SystemActivitySource activeSource{SystemActivitySource::Any};
  std::chrono::milliseconds expectedTimeout{DefaultActiveTimeout()};
  CTemperature CPUTemperature(const std::string&) override { return {}; }
  std::string CPUThermalState(const std::string&, bool advisory) override
  {
    return advisory ? advisoryState : thermalState;
  }
  std::optional<float> CPUUtilization(const std::string&) override { return utilization; }
  std::optional<double> CPUFrequencyHz(const std::string&) override { return frequencyHz; }
  MemoryUsage GetMemoryUsage(const std::string&) override { return memory; }
  std::optional<float> MemoryUtilization(const std::string&) override { return utilization; }
  std::optional<float> SystemPower(const std::string&) override { return systemPower; }
  std::optional<float> InputVoltage(const std::string&) override { return inputVoltage; }
  std::optional<float> BatteryCharge(const std::string&) override { return batteryCharge; }
  UPSDetails GetUPSDetails(const std::string&) override { return ups; }
  std::optional<float> BatteryLoad(const std::string&) override { return batteryLoad; }

  std::string thermalState;
  std::string advisoryState;
  UPSDetails ups;
  MemoryUsage memory;
  std::optional<float> batteryCharge;
  std::optional<float> batteryLoad;
  std::optional<float> utilization;
  std::optional<double> frequencyHz;
  std::optional<float> systemPower;
  std::optional<float> inputVoltage;
};

class TestVehicleHUD : public IVehicleHUD
{
public:
  VehicleSnapshot GetVehicle(const std::string&) override { return {}; }
};

class TestPowerMeterHUD : public IPowerMeterHUD
{
public:
  std::optional<PowerMeterReading> PowerMeter(const std::string&, const std::string&) override
  {
    return std::nullopt;
  }

  std::optional<double> CurrentShare(const std::string& systemName,
                                     const std::string& powerMeterName,
                                     const std::string& otherPowerMeterName) override
  {
    EXPECT_EQ("station", systemName);
    EXPECT_EQ("power_meter_0", powerMeterName);
    EXPECT_EQ("power_meter_1", otherPowerMeterName);
    return share;
  }

  std::optional<double> share;
};

} // namespace

TEST(TestSmartHomeProperty, Translation)
{
  CGUIInfoManager infoManager;
  EXPECT_NE(0, infoManager.TranslateString(
                   "SmartHome.System(station).Property(traction_voltage,float32)"));
  EXPECT_NE(0, infoManager.TranslateString(
                   "SmartHome.System(station).Property(traction_voltage,float32,{:.1f} V)"));
  EXPECT_NE(0,
            infoManager.TranslateString("SmartHome.System(station).Property(ir_volts,float32,,2)"));
  EXPECT_EQ(0,
            infoManager.TranslateString("SmartHome.System(station).Property(ir_volts,float32,,0)"));
  EXPECT_EQ(
      0, infoManager.TranslateString("SmartHome.System(station).Property(ir_volts,float32,,bad)"));
  EXPECT_NE(0, infoManager.TranslateString("SmartHome.System(station).IsActive(2)"));
  EXPECT_EQ(0, infoManager.TranslateString("SmartHome.System(station).IsActive(2,unknown)"));
  EXPECT_NE(0, infoManager.TranslateString("SmartHome.System(megapegasus).ControllerBattery"));
}

TEST(TestSmartHomeProperty, PropertyLabel)
{
  TestGUIComponent gui;
  TestPropertyHUD properties;
  TestVehicleHUD vehicle;
  TestSystemHealthHUD health;
  TestPowerMeterHUD meter;
  CSmartHomeGuiInfo provider(gui.GetInfoManager(), properties, vehicle, health, meter);
  gui.GetInfoManager().GetInfoProviders().RegisterProvider(&provider, false);

  KODI::GUILIB::GUIINFO::CGUIInfoLabel label(
      "$INFO[SmartHome.System(station).Property(traction_voltage,float32,{:.1f} V)]");
  EXPECT_EQ("7.8 V", label.GetLabel(0));

  gui.GetInfoManager().GetInfoProviders().UnregisterProvider(&provider);
}

TEST(TestSmartHomeProperty, ActivitySources)
{
  TestGUIComponent gui;
  TestPropertyHUD properties;
  TestVehicleHUD vehicle;
  TestSystemHealthHUD health;
  TestPowerMeterHUD meter;
  CSmartHomeGuiInfo provider(gui.GetInfoManager(), properties, vehicle, health, meter);
  auto& manager = gui.GetInfoManager();
  manager.GetInfoProviders().RegisterProvider(&provider, false);

  EXPECT_TRUE(manager.EvaluateBool("SmartHome.System(station).IsActive", 0));
  health.expectedTimeout = std::chrono::seconds(2);
  EXPECT_TRUE(manager.EvaluateBool("SmartHome.System(station).IsActive(2)", 0));
  health.activeSource = SystemActivitySource::UPS;
  EXPECT_TRUE(manager.EvaluateBool("SmartHome.System(station).IsActive(2,ups)", 0));
  EXPECT_FALSE(manager.EvaluateBool("SmartHome.System(station).IsActive(2,telemetry)", 0));
  EXPECT_FALSE(manager.EvaluateBool("SmartHome.System(station).IsActive(2,property)", 0));
  health.activeSource = SystemActivitySource::Telemetry;
  EXPECT_TRUE(manager.EvaluateBool("SmartHome.System(station).IsActive(2,telemetry)", 0));
  health.activeSource = SystemActivitySource::Property;
  EXPECT_TRUE(manager.EvaluateBool("SmartHome.System(station).IsActive(2,property)", 0));

  manager.GetInfoProviders().UnregisterProvider(&provider);
}

TEST(TestSmartHomeProperty, ThermalStateSelector)
{
  TestGUIComponent gui;
  auto& info = gui.GetInfoManager();
  const int raw = info.TranslateString("SmartHome.System(station).CPUThermalState");
  const int advisory = info.TranslateString("SmartHome.System(station).CPUThermalState(advisory)");
  EXPECT_NE(0, raw);
  EXPECT_NE(0, advisory);
  EXPECT_NE(raw, advisory);
  EXPECT_EQ(0, info.TranslateString("SmartHome.System(station).CPUThermalState(other)"));
  EXPECT_EQ(0, info.TranslateString("SmartHome.System(station).CPUThermalState(advisory,extra)"));
}

TEST(TestSmartHomeProperty, SystemTelemetryLabels)
{
  TestGUIComponent gui;
  TestPropertyHUD properties;
  TestVehicleHUD vehicle;
  TestSystemHealthHUD health;
  TestPowerMeterHUD meter;
  CSmartHomeGuiInfo provider(gui.GetInfoManager(), properties, vehicle, health, meter);
  gui.GetInfoManager().GetInfoProviders().RegisterProvider(&provider, false);
  KODI::GUILIB::GUIINFO::CGUIInfoLabel power("$INFO[SmartHome.System(oceanplatform).SystemPower]");
  KODI::GUILIB::GUIINFO::CGUIInfoLabel voltage("$INFO[SmartHome.System(falcon).InputVoltage]");
  KODI::GUILIB::GUIINFO::CGUIInfoLabel compactVoltage(
      "$INFO[SmartHome.System(falcon).InputVoltage({:.2f}V)]");

  KODI::GUILIB::GUIINFO::CGUIInfoLabel cpu("$INFO[SmartHome.System(oceanplatform).CPUUtilization]");
  KODI::GUILIB::GUIINFO::CGUIInfoLabel frequency(
      "$INFO[SmartHome.System(oceanplatform).CPUFrequency]");
  KODI::GUILIB::GUIINFO::CGUIInfoLabel ram("$INFO[SmartHome.System(oceanplatform).RAMUtilization]");
  KODI::GUILIB::GUIINFO::CGUIInfoLabel thermal(
      "$INFO[SmartHome.System(oceanplatform).CPUThermalState]");
  EXPECT_EQ("", thermal.GetLabel(0));
  health.thermalState = "HOT";
  EXPECT_EQ("HOT", thermal.GetLabel(0));
  KODI::GUILIB::GUIINFO::CGUIInfoLabel advisory(
      "$INFO[SmartHome.System(oceanplatform).CPUThermalState(advisory)]");
  health.thermalState = "NORMAL";
  health.advisoryState = "WARM";
  EXPECT_EQ("NORMAL", thermal.GetLabel(0));
  EXPECT_EQ("WARM", advisory.GetLabel(0));
  EXPECT_EQ("", cpu.GetLabel(0));
  EXPECT_EQ("", ram.GetLabel(0));
  KODI::GUILIB::GUIINFO::CGUIInfoLabel used("$INFO[SmartHome.System(oceanplatform).RAMUsed]");
  KODI::GUILIB::GUIINFO::CGUIInfoLabel free("$INFO[SmartHome.System(oceanplatform).RAMFree]");
  KODI::GUILIB::GUIINFO::CGUIInfoLabel total("$INFO[SmartHome.System(oceanplatform).RAMTotal]");
  EXPECT_EQ("", used.GetLabel(0));
  EXPECT_EQ("", free.GetLabel(0));
  EXPECT_EQ("", total.GetLabel(0));
  health.memory = {0, 8ULL << 30, 8ULL << 30};
  EXPECT_EQ("0 B", used.GetLabel(0));
  EXPECT_EQ("8.00 GB", free.GetLabel(0));
  EXPECT_EQ("8.00 GB", total.GetLabel(0));
  health.memory = {768ULL << 20, 96ULL << 20, 1ULL << 30};
  EXPECT_EQ("768 MB", used.GetLabel(0));
  EXPECT_EQ("96.0 MB", free.GetLabel(0));
  EXPECT_EQ("1.00 GB", total.GetLabel(0));
  health.memory = {1536ULL << 20, 512ULL << 20, 2ULL << 30};
  EXPECT_EQ("1.50 GB", used.GetLabel(0));
  EXPECT_EQ("", frequency.GetLabel(0));
  health.frequencyHz = 0.0;
  EXPECT_EQ("0 Hz", frequency.GetLabel(0));
  health.utilization = 0.0f;
  EXPECT_EQ("0 %", cpu.GetLabel(0));
  EXPECT_EQ("0 %", ram.GetLabel(0));

  KODI::GUILIB::GUIINFO::CGUIInfoLabel battery("$INFO[SmartHome.System(macbook_vm).BatteryCharge]");
  EXPECT_EQ("", battery.GetLabel(0));
  health.batteryCharge = 0.0f;
  EXPECT_EQ("0 %", battery.GetLabel(0));
  health.batteryCharge = 58.99f;
  EXPECT_EQ("59 %", battery.GetLabel(0));

  KODI::GUILIB::GUIINFO::CGUIInfoLabel load("$INFO[SmartHome.System(oceanplatform).BatteryLoad]");
  EXPECT_EQ("", load.GetLabel(0));
  KODI::GUILIB::GUIINFO::CGUIInfoLabel status("$INFO[SmartHome.System(door).UPSStatus]");
  KODI::GUILIB::GUIINFO::CGUIInfoLabel runtime("$INFO[SmartHome.System(door).UPSRuntime]");
  EXPECT_EQ("", status.GetLabel(0));
  EXPECT_EQ("", runtime.GetLabel(0));
  health.ups = {"OB DISCHRG", std::chrono::seconds{3240}};
  EXPECT_EQ("OB DISCHRG", status.GetLabel(0));
  EXPECT_EQ("54 min", runtime.GetLabel(0));
  health.ups.runtime = std::chrono::seconds{59};
  EXPECT_EQ("<1 min", runtime.GetLabel(0));

  health.batteryLoad = 0.0f;
  EXPECT_EQ("0 W", load.GetLabel(0));
  health.batteryLoad = 280.5f;
  EXPECT_EQ("281 W", load.GetLabel(0));

  health.systemPower = 66.23f;
  EXPECT_EQ("66.2 W", power.GetLabel(0));
  EXPECT_EQ("", voltage.GetLabel(0));
  EXPECT_EQ("", compactVoltage.GetLabel(0));

  health.systemPower.reset();
  health.inputVoltage = 4.582f;
  EXPECT_EQ("", power.GetLabel(0));
  EXPECT_EQ("4.58 V", voltage.GetLabel(0));
  EXPECT_EQ("4.58V", compactVoltage.GetLabel(0));

  health.systemPower = health.inputVoltage = 0.0f;
  EXPECT_EQ("0.0 W", power.GetLabel(0));
  EXPECT_EQ("0.00 V", voltage.GetLabel(0));
  EXPECT_EQ("0.00V", compactVoltage.GetLabel(0));
  gui.GetInfoManager().GetInfoProviders().UnregisterProvider(&provider);
}

TEST(TestSmartHomeProperty, ListItemPropertyFloat)
{
  CGUIInfoManager infoManager;
  CGUIListItem item;
  item.SetProperty("smarthome.current_balance", CVariant{47.625f});

  const int info = infoManager.TranslateString("ListItem.Property(smarthome.current_balance)");
  ASSERT_NE(0, info);

  float value = 0.0f;
  EXPECT_TRUE(infoManager.GetFloat(value, info, 0, &item));
  EXPECT_FLOAT_EQ(47.625f, value);
}

TEST(TestSmartHomeProperty, InvalidTranslation)
{
  CGUIInfoManager infoManager;
  EXPECT_EQ(0, infoManager.TranslateString("SmartHome.System().Property(value,float32)"));
  EXPECT_EQ(0, infoManager.TranslateString("SmartHome.System(station).Property(,float32)"));
  EXPECT_EQ(0, infoManager.TranslateString("SmartHome.System(station).Property(value)"));
  EXPECT_EQ(0, infoManager.TranslateString("SmartHome.System(station).Property(value,Float32)"));
  EXPECT_EQ(0,
            infoManager.TranslateString("SmartHome.System(station).Property(value,float32,{},x)"));
  EXPECT_EQ(0,
            infoManager.TranslateString("SmartHome.System(station).Property(value,float32,{:.1f)"));
}

TEST(TestSmartHomeProperty, PowerMeterTranslation)
{
  CGUIInfoManager infoManager;
  EXPECT_NE(0, infoManager.TranslateString(
                   "SmartHome.System(station).PowerMeter(power_meter_0).Voltage"));
  EXPECT_NE(0, infoManager.TranslateString(
                   "SmartHome.System(station).PowerMeter(power_meter_0).Current"));
  EXPECT_NE(
      0, infoManager.TranslateString("SmartHome.System(station).PowerMeter(power_meter_0).Power"));
  EXPECT_NE(0, infoManager.TranslateString(
                   "SmartHome.System(station).PowerMeter(power_meter_0).Voltage({:.1f} V)"));
  EXPECT_NE(0, infoManager.TranslateString(
                   "SmartHome.System(station).PowerMeter(power_meter_0).Current({:.2f} A)"));
  EXPECT_NE(0, infoManager.TranslateString(
                   "SmartHome.System(station).PowerMeter(power_meter_0).Power({:.1f} W)"));
  EXPECT_NE(0,
            infoManager.TranslateString(
                "SmartHome.System(station).PowerMeter(power_meter_0).CurrentShare(power_meter_1)"));
  EXPECT_NE(0, infoManager.TranslateString("SmartHome.System(station).PowerMeter(power_meter_0)."
                                           "CurrentShare(power_meter_1,{:.0f} %)"));
}

TEST(TestSmartHomeProperty, InvalidPowerMeterTranslation)
{
  CGUIInfoManager infoManager;
  EXPECT_EQ(0, infoManager.TranslateString("SmartHome.System().PowerMeter(meter).Voltage"));
  EXPECT_EQ(0, infoManager.TranslateString("SmartHome.System(station).PowerMeter().Voltage"));
  EXPECT_EQ(0, infoManager.TranslateString("SmartHome.System(station).PowerMeter(meter).Status"));
  EXPECT_EQ(0, infoManager.TranslateString(
                   "SmartHome.System(station).PowerMeter(meter).Voltage({},extra)"));
  EXPECT_EQ(
      0, infoManager.TranslateString("SmartHome.System(station).PowerMeter(meter).Voltage({:.1f)"));
  EXPECT_EQ(0, infoManager.TranslateString("SmartHome.System(station).PowerMeter.Voltage"));
  EXPECT_EQ(
      0, infoManager.TranslateString("SmartHome.System(station).PowerMeter(meter).CurrentShare()"));
  EXPECT_EQ(0, infoManager.TranslateString(
                   "SmartHome.System(station).PowerMeter(meter).CurrentShare(peer,{},extra)"));
}

TEST(TestSmartHomeProperty, PowerMeterRendering)
{
  TestGUIComponent gui;
  TestPropertyProvider provider;
  gui.GetInfoManager().GetInfoProviders().RegisterProvider(&provider, false);

  KODI::GUILIB::GUIINFO::CGUIInfoLabel voltage(
      "$INFO[SmartHome.System(station).PowerMeter(power_meter_0).Voltage({:.1f} V)]");
  KODI::GUILIB::GUIINFO::CGUIInfoLabel current(
      "$INFO[SmartHome.System(station).PowerMeter(power_meter_0).Current({:.2f} A)]");
  KODI::GUILIB::GUIINFO::CGUIInfoLabel power(
      "$INFO[SmartHome.System(station).PowerMeter(power_meter_0).Power({:.1f} W)]");
  KODI::GUILIB::GUIINFO::CGUIInfoLabel share("$INFO[SmartHome.System(station).PowerMeter(power_"
                                             "meter_0).CurrentShare(power_meter_1,{:.0f} %)]");
  KODI::GUILIB::GUIINFO::CGUIInfoLabel preciseShare(
      "$INFO[SmartHome.System(station).PowerMeter(power_meter_0).CurrentShare(power_meter_1,{:.1f} "
      "%)]");
  EXPECT_EQ("7.8 V", voltage.GetLabel(0));
  EXPECT_EQ("1.23 A", current.GetLabel(0));
  EXPECT_EQ("4.6 W", power.GetLabel(0));
  EXPECT_EQ("39 %", share.GetLabel(0));
  EXPECT_EQ("39.4 %", preciseShare.GetLabel(0));

  KODI::GUILIB::GUIINFO::CGUIInfoLabel unformatted(
      "$INFO[SmartHome.System(station).PowerMeter(power_meter_0).Voltage]");
  EXPECT_EQ("7.843", unformatted.GetLabel(0));
  gui.GetInfoManager().GetInfoProviders().UnregisterProvider(&provider);
}

TEST(TestSmartHomeProperty, PowerMeterPair)
{
  const PowerMeterReading first{1.0, 0.1, -0.1, 10, 20, 30};
  auto second = first;
  EXPECT_TRUE(first.SameScan(second));
  ++second.epoch;
  EXPECT_FALSE(first.SameScan(second));
  second = first;
  ++second.scan;
  EXPECT_FALSE(first.SameScan(second));
  second = first;
  ++second.stampNs;
  EXPECT_FALSE(first.SameScan(second));
  EXPECT_FALSE(PowerMeterReading{}.SameScan(PowerMeterReading{}));
}

TEST(TestSmartHomeProperty, PowerMeterInterleavedScans)
{
  PowerMeterReadings station, far;
  station.Update(PowerMeterReading{1.0, 1.0, 1.0, 10, 20, 30});
  EXPECT_FALSE(station.CurrentShare(far));
  far.Update(PowerMeterReading{1.0, 3.0, 3.0, 10, 20, 30});
  EXPECT_EQ(25.0, station.CurrentShare(far));

  station.Update(PowerMeterReading{1.0, 3.0, 3.0, 10, 21, 31});
  EXPECT_EQ(25.0, station.CurrentShare(far));
  EXPECT_EQ(75.0, far.CurrentShare(station));
  far.Update(PowerMeterReading{1.0, 1.0, 1.0, 10, 21, 31});
  EXPECT_EQ(75.0, station.CurrentShare(far));

  far.Update(PowerMeterReading{1.0, 2.0, 2.0, 10, 22, 32});
  EXPECT_EQ(75.0, station.CurrentShare(far));
  far.Update(PowerMeterReading{1.0, 2.0, 2.0, 10, 23, 33});
  EXPECT_FALSE(station.CurrentShare(far));
}

TEST(TestSmartHomeProperty, PowerMeterInterruptedPair)
{
  const PowerMeterReading first{1.0, 1.0, 1.0, 10, 20, 30};
  PowerMeterReadings station, far;
  far.Update(first);
  for (const auto& next :
       {PowerMeterReading{1.0, 1.0, 1.0, 11, 21, 31}, PowerMeterReading{1.0, 1.0, 1.0, 10, 22, 32},
        PowerMeterReading{1.0, 1.0, 1.0, 10, 21, 29}, PowerMeterReading{1.0, 1.0, 1.0, 10, 20, 31}})
  {
    station.Update(first);
    station.Update(next);
    EXPECT_FALSE(station.CurrentShare(far));
  }
  station.Update(first);
  station.Update(std::nullopt);
  EXPECT_FALSE(station.CurrentShare(far));
  station.Update(PowerMeterReading{1.0, 1.0, 1.0, 10, 21, 31});
  EXPECT_FALSE(station.CurrentShare(far));
}

TEST(TestSmartHomeProperty, PowerMeterCurrentShare)
{
  EXPECT_NEAR(39.3939, CalculateCurrentShare(1.3, 2.0), 0.0001);
  EXPECT_NEAR(60.6061, CalculateCurrentShare(2.0, 1.3), 0.0001);
  EXPECT_DOUBLE_EQ(50.0, CalculateCurrentShare(0.050, 0.060));
  EXPECT_DOUBLE_EQ(50.0, CalculateCurrentShare(0.060, 0.050));
  EXPECT_DOUBLE_EQ(50.0, CalculateCurrentShare(0.050, 0.075));
  EXPECT_DOUBLE_EQ(45.0, CalculateCurrentShare(0.100, 0.150));
  EXPECT_DOUBLE_EQ(55.0, CalculateCurrentShare(0.150, 0.100));
  EXPECT_DOUBLE_EQ(40.0, CalculateCurrentShare(0.150, 0.225));
  EXPECT_DOUBLE_EQ(60.0, CalculateCurrentShare(0.225, 0.150));
  EXPECT_DOUBLE_EQ(50.0, CalculateCurrentShare(1.3, 1.3));

  const double negativeShare = CalculateCurrentShare(-1.3, 2.0);
  EXPECT_NEAR(39.3939, negativeShare, 0.0001);
  EXPECT_NEAR(60.6061, CalculateCurrentShare(2.0, -1.3), 0.0001);

  for (const double share : {CalculateCurrentShare(0.0, 1.0), CalculateCurrentShare(0.100, 0.150),
                             CalculateCurrentShare(1.0, 0.0), negativeShare})
  {
    EXPECT_GE(share, 0.0);
    EXPECT_LE(share, 100.0);
  }
}

TEST(TestSmartHomeProperty, PowerMeterCurrentShareInteger)
{
  CGUIInfoManager infoManager;
  TestPropertyHUD propertyHud;
  TestVehicleHUD vehicleHud;
  TestSystemHealthHUD systemHealthHud;
  TestPowerMeterHUD powerMeterHud;
  CSmartHomeGuiInfo provider(infoManager, propertyHud, vehicleHud, systemHealthHud, powerMeterHud);
  const KODI::GUILIB::GUIINFO::CGUIInfo info(SMARTHOME_POWER_METER_CURRENT_SHARE, "station",
                                             "power_meter_0", "power_meter_1", "");

  int value = -1;
  for (const auto& [share, expected] : std::array<std::pair<double, int>, 5>{
           {{39.3939, 39}, {60.6061, 61}, {50.0, 50}, {-1.0, 0}, {101.0, 100}}})
  {
    powerMeterHud.share = share;
    EXPECT_TRUE(provider.GetInt(value, nullptr, 0, info));
    EXPECT_EQ(expected, value);
  }

  powerMeterHud.share = std::nullopt;
  EXPECT_FALSE(provider.GetInt(value, nullptr, 0, info));

  const KODI::GUILIB::GUIINFO::CGUIInfo otherInfo(SMARTHOME_POWER_METER_CURRENT, "station",
                                                  "power_meter_0", "", "");
  powerMeterHud.share = 50.0;
  EXPECT_FALSE(provider.GetInt(value, nullptr, 0, otherInfo));
}

TEST(TestSmartHomeProperty, InfoLabelNestedCommasAndOuterAffixes)
{
  TestGUIComponent gui;
  TestPropertyProvider provider;
  gui.GetInfoManager().GetInfoProviders().RegisterProvider(&provider, false);

  KODI::GUILIB::GUIINFO::CGUIInfoLabel label("$INFO[SmartHome.System(station).Property(traction_"
                                             "voltage,float32,{:.1f} V),prefix:, postfix]");
  EXPECT_EQ("prefix:7.8 V postfix", label.GetLabel(0));

  KODI::GUILIB::GUIINFO::CGUIInfoLabel defaultFormat(
      "$INFO[SmartHome.System(station).Property(traction_voltage,float32)]");
  EXPECT_EQ("7.843", defaultFormat.GetLabel(0));

  KODI::GUILIB::GUIINFO::CGUIInfoLabel existing("$INFO[System.BuildVersion,prefix:, postfix]");
  EXPECT_EQ("prefix:22.0 postfix", existing.GetLabel(0));

  KODI::GUILIB::GUIINFO::CGUIInfoLabel malformed(
      "$INFO[SmartHome.System(station).Property(traction_voltage,float32,prefix:,postfix]");
  EXPECT_TRUE(malformed.IsConstant());

  gui.GetInfoManager().GetInfoProviders().UnregisterProvider(&provider);
}

TEST(TestSmartHomeProperty, ScalarTypes)
{
  constexpr std::array<std::string_view, 12> types{"bool",   "int8",    "int16",   "int32",
                                                   "int64",  "uint8",   "uint16",  "uint32",
                                                   "uint64", "float32", "float64", "string"};
  for (const auto type : types)
    EXPECT_TRUE(SmartHomePropertyTypeFromString(type).has_value()) << type;

  EXPECT_FALSE(SmartHomePropertyTypeFromString("Byte").has_value());
  EXPECT_FALSE(SmartHomePropertyTypeFromString("array").has_value());
}

TEST(TestSmartHomeProperty, Formatting)
{
  std::string result;
  EXPECT_TRUE(FormatSmartHomeProperty(7.843f, "{:.1f} V", result));
  EXPECT_EQ("7.8 V", result);
  EXPECT_TRUE(FormatSmartHomeProperty(uint32_t{42}, {}, result));
  EXPECT_EQ("42", result);
  EXPECT_FALSE(FormatSmartHomeProperty(7.843f, "{:.1f", result));
  EXPECT_TRUE(result.empty());
}
