/*
 *  Copyright (C) 2021-2026 Team Kodi
 *  This file is part of Kodi - https://kodi.tv
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 *  See LICENSES/README.md for more information.
 */

#pragma once

#include "smarthome/ImageSubscriptionKey.h"
#include "threads/IRunnable.h"

#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <thread>

class CThread;

namespace PERIPHERALS
{
class CPeripheral;
struct PeripheralBattery;
}

namespace rclcpp
{
class CallbackGroup;
class Node;
class SubscriptionBase;
class TimerBase;
namespace executors
{
class MultiThreadedExecutor;
class SingleThreadedExecutor;
} // namespace executors
} // namespace rclcpp

namespace KODI
{
namespace SPATIAL
{
class IPoseSource;
}

namespace SMART_HOME
{
class CRos2InputPublisher;
class CRos2NowPlayingPublisher;
class CRos2PeripheralSubscriber;
class CRos2PowerMeterManager;
class CRos2PropertyManager;
class CRos2SystemHealthManager;
class CRos2VehicleManager;
class CRos2VideoSubscription;
class CSmartHomeGuiBridge;
class CSmartHomeInputManager;
class IPowerMeterHUD;
class IPropertyHUD;
class ISystemHealthHUD;
class IVehicleHUD;

class CRos2Node : public IRunnable
{
public:
  CRos2Node(CSmartHomeInputManager& inputManager);
  virtual ~CRos2Node();

  // Lifecycle functions
  void Initialize();
  void Deinitialize();

  std::shared_ptr<const PERIPHERALS::CPeripheral> GetRemotePeripheral(
      const std::string& hostname, const std::string& address) const;

  PERIPHERALS::PeripheralBattery GetControllerBattery(const std::string& hostname) const;

  // GUI interface
  std::shared_ptr<SPATIAL::IPoseSource> SubscribePose(const std::string& address);
  void RegisterImageTopic(CSmartHomeGuiBridge& guiBridge, const ImageSubscriptionKey& subscription);
  void UnregisterImageTopic(const ImageSubscriptionKey& subscription);
  IPropertyHUD* GetPropertyHUD() const;
  IVehicleHUD* GetVehicleHUD() const;
  ISystemHealthHUD* GetSystemHealthHUD() const;
  IPowerMeterHUD* GetPowerMeterHUD() const;

  //! @todo Remove GUI dependency
  void FrameMove();

private:
  void DiscoverPeripheralPublishers();

  // Implementation of IRunnable
  void Run() override;

  // Construction parameters
  CSmartHomeInputManager& m_inputManager;
  const std::string m_rosNamespace;

  // ROS parameters
  std::shared_ptr<rclcpp::executors::MultiThreadedExecutor> m_cameraExecutor;
  std::shared_ptr<rclcpp::executors::SingleThreadedExecutor> m_telemetryExecutor;
  std::shared_ptr<rclcpp::Node> m_node;

  struct PeripheralSubscription
  {
    std::shared_ptr<CRos2PeripheralSubscriber> devices;
    std::shared_ptr<rclcpp::SubscriptionBase> subscription;
  };

  mutable std::mutex m_peripheralMutex;
  std::map<std::string, PeripheralSubscription> m_peripheralSubs;
  std::string m_localHostname;
  std::string m_localPeripheralTopic;
  std::shared_ptr<rclcpp::TimerBase> m_discoveryTimer;

  std::map<std::string, std::weak_ptr<SPATIAL::IPoseSource>> m_poseSubscriptions;

  struct VideoSubscription
  {
    std::shared_ptr<rclcpp::CallbackGroup> group;
    std::unique_ptr<CRos2VideoSubscription> subscription;
    unsigned int referenceCount{1};
    bool attached{false};
  };

  // Subscription identity -> owned subscriber and number of camera controls
  std::map<ImageSubscriptionKey, VideoSubscription> m_videoSubs;
  std::unique_ptr<CRos2InputPublisher> m_peripheralPublisher;
  std::unique_ptr<CRos2SystemHealthManager> m_systemHealthManager;
  std::unique_ptr<CRos2PowerMeterManager> m_powerMeterManager;
  std::unique_ptr<CRos2PropertyManager> m_propertyManager;
  std::unique_ptr<CRos2VehicleManager> m_vehicleManager;
  std::unique_ptr<CRos2NowPlayingPublisher> m_nowPlayingPublisher;

  // Threading parameters
  std::unique_ptr<CThread> m_thread;
  std::thread m_cameraThread;
};
} // namespace SMART_HOME
} // namespace KODI
