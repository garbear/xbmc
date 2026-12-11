/*
 *  Copyright (C) 2022-2026 Team Kodi
 *  This file is part of Kodi - https://kodi.tv
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 *  See LICENSES/README.md for more information.
 */

#include "Ros2InputPublisher.h"

#include "Ros2ControllerImu.h"
#include "games/controllers/Controller.h"
#include "peripherals/devices/PeripheralJoystick.h"
#include "smarthome/input/SmartHomeInputManager.h"
#include "smarthome/ros2/Ros2Translator.h"
#include "smarthome/utils/RosNameUtils.h"
#include "utils/log.h"

#include <algorithm>
#include <functional>

#include <oasis_msgs/msg/accelerometer.hpp>
#include <oasis_msgs/msg/analog_button.hpp>
#include <oasis_msgs/msg/analog_stick.hpp>
#include <oasis_msgs/msg/digital_button.hpp>
#include <oasis_msgs/msg/peripheral_info.hpp>
#include <oasis_msgs/msg/peripheral_input.hpp>
#include <oasis_msgs/msg/throttle.hpp>
#include <oasis_msgs/msg/wheel.hpp>
#include <rclcpp/rclcpp.hpp>

using namespace KODI;
using namespace SMART_HOME;
using namespace std::chrono_literals;
using namespace std::placeholders;

namespace KODI
{
namespace SMART_HOME
{
constexpr const char* PUBLISH_INPUT_TOPIC = "input";

constexpr const char* SERVICE_CAPTURE_INPUT = "capture_input";
} // namespace SMART_HOME
} // namespace KODI

CRos2InputPublisher::CRos2InputPublisher(std::shared_ptr<rclcpp::Node> node,
                                         CSmartHomeInputManager& inputManager,
                                         std::string hostname,
                                         std::string rosNamespace)
  : m_node(std::move(node)),
    m_inputManager(inputManager),
    m_hostname(std::move(hostname)),
    m_rosNamespace(std::move(rosNamespace))
{
}

CRos2InputPublisher::~CRos2InputPublisher() = default;

void CRos2InputPublisher::Initialize()
{
  const std::string publishPeripheralsTopic =
      BuildRosName(m_rosNamespace, {m_hostname, PERIPHERALS_TOPIC});
  const std::string publishInputTopic =
      BuildRosName(m_rosNamespace, {m_hostname, PUBLISH_INPUT_TOPIC});
  const std::string serviceCaptureInput =
      BuildRosName(m_rosNamespace, {m_hostname, SERVICE_CAPTURE_INPUT});

  // Initialize ROS
  CLog::Log(LOGDEBUG, "ROS2: Publishing peripherals to {}", publishPeripheralsTopic);
  CLog::Log(LOGDEBUG, "ROS2: Publishing input to {}", publishInputTopic);
  CLog::Log(LOGDEBUG, "ROS2: Providing capture input service on {}", serviceCaptureInput);

  // Publishers
  m_peripheralPublisher =
      m_node->create_publisher<oasis_msgs::msg::PeripheralScan>(publishPeripheralsTopic, 1);
  m_inputPublisher =
      m_node->create_publisher<oasis_msgs::msg::PeripheralInput>(publishInputTopic, 1);

  // Services
  m_captureInputService = m_node->create_service<oasis_msgs::srv::CaptureInput>(
      serviceCaptureInput, std::bind(&CRos2InputPublisher::HandleCaptureInput, this, _1, _2, _3));

  // Timers
  m_publishPeripheralsTimer =
      m_node->create_wall_timer(1s, std::bind(&CRos2InputPublisher::PublishPeripherals, this));

  // Initialize input
  m_inputManager.RegisterPeripheralObserver(this);

  // Publish first message immediately
  PublishPeripherals();
}

void CRos2InputPublisher::Deinitialize()
{
  // Deinitialize input
  m_inputManager.UnregisterPeripheralObserver(this);

  std::lock_guard lock(m_publishMutex);
  m_motionObservers.clear();
  m_inputManager.CloseJoysticks();

  // Deinitialize ROS
  m_publishPeripheralsTimer.reset();
  m_captureInputService.reset();
  m_inputPublisher.reset();
  m_peripheralPublisher.reset();
}

void CRos2InputPublisher::OnInputFrame(const PERIPHERALS::CPeripheral& peripheral,
                                       const GAME::CControllerState& controllerState,
                                       int64_t timestampUs)
{
  using Header = std_msgs::msg::Header;

  // Build message
  auto inputMessage = PeripheralInput();

  // Add header and timestamp
  auto header = Header();
  header.stamp = timestampUs > 0 ? rclcpp::Time(timestampUs * 1000) : m_node->get_clock()->now();
  header.frame_id = m_hostname; //! @todo
  inputMessage.header = std::move(header);

  inputMessage.name = peripheral.DeviceName();
  inputMessage.address = peripheral.Location();
  inputMessage.controller_profile = controllerState.ID();

  AddDigitalButtons(controllerState, inputMessage.digital_buttons);
  AddAnalogButtons(controllerState, inputMessage.analog_buttons);
  AddAnalogSticks(controllerState, inputMessage.analog_sticks);
  AddAccelerometers(controllerState, inputMessage.accelerometers);
  AddThrottles(controllerState, inputMessage.throttles);
  AddWheels(controllerState, inputMessage.wheels);

  // Publish message
  m_inputPublisher->publish(inputMessage);
}

void CRos2InputPublisher::Notify(const Observable& obs, const ObservableMessage msg)
{
  switch (msg)
  {
    case ObservableMessagePeripheralsChanged:
    {
      // Publish peripherals
      PublishPeripherals();

      break;
    }
    default:
      break;
  }
}

void CRos2InputPublisher::HandleCaptureInput(
    const std::shared_ptr<rmw_request_id_t> request_header,
    const std::shared_ptr<oasis_msgs::srv::CaptureInput::Request> request,
    std::shared_ptr<oasis_msgs::srv::CaptureInput::Response> response)
{
  // Translate parameters
  const bool capture = (request->capture != 0);
  const std::string peripheralLocation = request->peripheral_address;
  const std::string controllerProfile = request->controller_profile;

  std::lock_guard lock(m_publishMutex);
  if (capture)
  {
    CLog::Log(LOGDEBUG, "Received request to capture input for {} as type {}", peripheralLocation,
              controllerProfile);
    if (!m_inputManager.OpenJoystick(peripheralLocation, controllerProfile, *this))
      CLog::Log(LOGERROR, "Failed to open joystick");
  }
  else
  {
    CLog::Log(LOGDEBUG, "Received request to uncapture input for {}", peripheralLocation);
    m_inputManager.CloseJoystick(peripheralLocation);
  }
}

void CRos2InputPublisher::PublishPeripherals()
{
  using Header = std_msgs::msg::Header;

  std::lock_guard<std::mutex> lock(m_publishMutex);

  // Do scan
  PERIPHERALS::PeripheralVector peripherals = m_inputManager.GetPeripherals();
  m_inputManager.PrunePeripherals(peripherals);
  UpdateMotionObservers(peripherals);

  // Build message
  auto scanMessage = PeripheralScan();

  auto header = Header();
  header.stamp = m_node->get_clock()->now();
  header.frame_id = m_hostname; //! @todo
  scanMessage.header = std::move(header);

  AddPeripherals(peripherals, scanMessage.peripherals);

  // Publish message
  m_peripheralPublisher->publish(scanMessage);
}

void CRos2InputPublisher::UpdateMotionObservers(const PERIPHERALS::PeripheralVector& peripherals)
{
  std::erase_if(m_motionObservers, [&peripherals](const auto& observer)
                { return std::ranges::find(peripherals, observer.first) == peripherals.end(); });
  for (const auto& peripheral : peripherals)
  {
    if (m_motionObservers.contains(peripheral))
      continue;
    if (auto joystick = std::dynamic_pointer_cast<PERIPHERALS::CPeripheralJoystick>(peripheral))
    {
      const auto topic = BuildRosName(m_rosNamespace, {m_hostname, PUBLISH_INPUT_TOPIC, "imu"});
      // The DDS publisher identity follows this connection, including reconnects at the same address.
      auto publisher =
          m_node->create_publisher<sensor_msgs::msg::Imu>(topic, rclcpp::SensorDataQoS());
      m_motionObservers.emplace(peripheral,
                                std::make_unique<CRos2ControllerImu>(
                                    std::move(joystick), m_node->get_clock(), std::move(publisher),
                                    m_hostname + "/" + peripheral->Location()));
    }
  }
}

void CRos2InputPublisher::AddPeripherals(const PERIPHERALS::PeripheralVector& peripherals,
                                         std::vector<PeripheralInfo>& peripheralScan)
{
  for (const PERIPHERALS::PeripheralPtr& peripheral : peripherals)
  {
    auto infoMessage = PeripheralInfo();

    infoMessage.type = CRos2Translator::TranslatePeripheralType(peripheral->Type());
    infoMessage.name = peripheral->DeviceName();
    infoMessage.address = peripheral->Location();
    infoMessage.vendor_id = peripheral->VendorId();
    infoMessage.product_id = peripheral->ProductId();
    if (peripheral->ControllerProfile())
      infoMessage.controller_profile = peripheral->ControllerProfile()->ID();
    infoMessage.capturing_input = m_inputManager.IsCapturingInput(peripheral->Location());
    CRos2Translator::SetPeripheralBattery(infoMessage, peripheral->GetBattery(),
                                          peripheral->GetBusType());

    peripheralScan.emplace_back(std::move(infoMessage));
  }
}

void CRos2InputPublisher::AddDigitalButtons(
    const GAME::CControllerState& controllerState,
    std::vector<oasis_msgs::msg::DigitalButton>& digitalButtons)
{
  for (auto it : controllerState.DigitalButtons())
  {
    const std::string& featureName = it.first;
    const bool pressed = it.second;

    auto digitalButton = DigitalButton();
    digitalButton.name = featureName;
    digitalButton.pressed = pressed;

    digitalButtons.emplace_back(std::move(digitalButton));
  }
}

void CRos2InputPublisher::AddAnalogButtons(
    const GAME::CControllerState& controllerState,
    std::vector<oasis_msgs::msg::AnalogButton>& analogButtons)
{
  for (auto it : controllerState.AnalogButtons())
  {
    const std::string& featureName = it.first;
    const float magnitude = it.second;

    auto analogButton = AnalogButton();
    analogButton.name = featureName;
    analogButton.magnitude = magnitude;

    analogButtons.emplace_back(std::move(analogButton));
  }
}

void CRos2InputPublisher::AddAnalogSticks(const GAME::CControllerState& controllerState,
                                          std::vector<oasis_msgs::msg::AnalogStick>& analogSticks)
{
  for (auto it : controllerState.AnalogSticks())
  {
    const std::string& featureName = it.first;
    const float x = it.second.x;
    const float y = it.second.y;

    auto analogStick = AnalogStick();
    analogStick.name = featureName;
    analogStick.x = x;
    analogStick.y = y;

    analogSticks.emplace_back(std::move(analogStick));
  }
}

void CRos2InputPublisher::AddAccelerometers(
    const GAME::CControllerState& controllerState,
    std::vector<oasis_msgs::msg::Accelerometer>& accelerometers)
{
  for (auto it : controllerState.Accelerometers())
  {
    const std::string& featureName = it.first;
    const float x = it.second.x;
    const float y = it.second.y;
    const float z = it.second.z;

    auto acceleromter = Accelerometer();
    acceleromter.name = featureName;
    acceleromter.x = x;
    acceleromter.y = y;
    acceleromter.z = z;

    accelerometers.emplace_back(std::move(acceleromter));
  }
}

void CRos2InputPublisher::AddThrottles(const GAME::CControllerState& controllerState,
                                       std::vector<oasis_msgs::msg::Throttle>& throttles)
{
  for (auto it : controllerState.Throttles())
  {
    const std::string& featureName = it.first;
    const float position = it.second;

    auto throttle = Throttle();
    throttle.name = featureName;
    throttle.position = position;

    throttles.emplace_back(std::move(throttle));
  }
}

void CRos2InputPublisher::AddWheels(const GAME::CControllerState& controllerState,
                                    std::vector<oasis_msgs::msg::Wheel>& wheels)
{
  for (auto it : controllerState.Wheels())
  {
    const std::string& featureName = it.first;
    const float position = it.second;

    auto wheel = Wheel();
    wheel.name = featureName;
    wheel.position = position;

    wheels.emplace_back(std::move(wheel));
  }
}
