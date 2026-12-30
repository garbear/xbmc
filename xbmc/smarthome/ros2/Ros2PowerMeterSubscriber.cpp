/*
 *  Copyright (C) 2026 Team Kodi
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "Ros2PowerMeterSubscriber.h"

#include "utils/log.h"

#include <chrono>
#include <condition_variable>
#include <exception>
#include <mutex>

#include <oasis_msgs/msg/power_meter_v3.hpp>
#include <rclcpp/expand_topic_or_service_name.hpp>
#include <rclcpp/rclcpp.hpp>

using namespace KODI::SMART_HOME;

namespace
{
using Meter = oasis_msgs::msg::PowerMeterV3;

// This is a display timeout. Control has its own independent deadlines.
bool Fresh(std::int64_t stampNs)
{
  using namespace std::chrono;
  const auto age =
      duration_cast<nanoseconds>(system_clock::now().time_since_epoch()) - nanoseconds(stampNs);
  return stampNs > 0 && age >= nanoseconds::zero() && age <= seconds(1);
}

std::optional<PowerMeterReading> ReadMeter(const Meter& m, const std::string& topic)
{
  const auto& id = m.header.frame_id;
  const auto& stamp = m.header.stamp;
  if (m.contract != Meter::IRMS_Q16 || !m.epoch_ns || !m.sequence || !m.words_present ||
      !m.filtered || m.status != Meter::STATUS_OK || m.overcurrent || (m.fault_word & 2U) ||
      (m.voltage_current_word & 0x80000000U) || m.filter_length != 3 || !m.filter_count ||
      m.filter_count > m.filter_length || m.range_amperes != 30 ||
      !((id == "power_meter_0" && m.mux_channel == 1) ||
        (id == "power_meter_1" && m.mux_channel == 6)) ||
      !topic.ends_with("/" + id + "/v3") || stamp.sec < 0 || stamp.nanosec >= 1000000000U ||
      !std::isfinite(m.current) || m.current < 0 || !std::isfinite(m.voltage) || m.voltage < 0 ||
      !std::isfinite(m.power))
    return std::nullopt;

  const auto stampNs = stamp.sec * 1000000000LL + stamp.nanosec;
  if (!Fresh(stampNs))
    return std::nullopt;

  // The filtered value already carries amperes. The raw word is one scan only.
  return PowerMeterReading{m.voltage, m.current, m.power, m.epoch_ns, m.sequence, stampNs};
}
} // namespace

struct CRos2PowerMeterSubscriber::State
{
  explicit State(ActivityCallback callback) : activityCallback(std::move(callback)) {}

  ActivityCallback activityCallback;
  std::shared_ptr<rclcpp::Subscription<oasis_msgs::msg::PowerMeterV3>> subscription;
  PowerMeterReadings readings;
  bool active{false};
  unsigned int activeCallbacks{0};
  std::mutex mutex;
  std::condition_variable callbackFinished;
};

CRos2PowerMeterSubscriber::CRos2PowerMeterSubscriber(std::string topic,
                                                     ActivityCallback activityCallback)
  : m_topic(std::move(topic)),
    m_state(std::make_shared<State>(std::move(activityCallback)))
{
}

CRos2PowerMeterSubscriber::~CRos2PowerMeterSubscriber()
{
  Deinitialize();
}

void CRos2PowerMeterSubscriber::Initialize(const std::shared_ptr<rclcpp::Node>& node)
{
  rclcpp::expand_topic_or_service_name(m_topic, node->get_name(), node->get_namespace());

  const std::weak_ptr<State> weakState = m_state;
  auto subscription = node->create_subscription<oasis_msgs::msg::PowerMeterV3>(
      m_topic, rclcpp::SensorDataQoS(),
      [weakState, topic = m_topic](const Meter::SharedPtr message)
      {
        const auto state = weakState.lock();
        if (!state)
          return;

        ActivityCallback activityCallback;
        {
          std::lock_guard lock(state->mutex);
          if (!state->active)
            return;
          state->readings.Update(ReadMeter(*message, topic));
          ++state->activeCallbacks;
          activityCallback = state->activityCallback;
        }

        // The callback can enter another manager, so invoke it without the
        // subscriber mutex
        try
        {
          if (activityCallback)
            activityCallback();
        }
        catch (const std::exception& error)
        {
          CLog::Log(LOGERROR, "ROS2: Power-meter activity callback failed: {}", error.what());
        }
        catch (...)
        {
          CLog::Log(LOGERROR,
                    "ROS2: Power-meter activity callback failed with an unknown exception");
        }

        {
          std::lock_guard lock(state->mutex);
          --state->activeCallbacks;
        }
        state->callbackFinished.notify_all();
      });

  std::lock_guard lock(m_state->mutex);
  m_state->active = true;
  m_state->subscription = std::move(subscription);
}

void CRos2PowerMeterSubscriber::Deinitialize()
{
  std::unique_lock lock(m_state->mutex);
  m_state->active = false;
  m_state->subscription.reset();
  m_state->readings = {};
  m_state->callbackFinished.wait(lock, [this] { return m_state->activeCallbacks == 0; });
}

PowerMeterReadings CRos2PowerMeterSubscriber::Readings() const
{
  std::lock_guard lock(m_state->mutex);
  auto readings = m_state->readings;
  if (!readings.latest || !Fresh(readings.latest->stampNs))
    return {};
  if (readings.previous && !Fresh(readings.previous->stampNs))
    readings.previous.reset();
  return readings;
}
