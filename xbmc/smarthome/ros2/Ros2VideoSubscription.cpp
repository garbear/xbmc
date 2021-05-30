/*
 *  Copyright (C) 2021-2026 Team Kodi
 *  This file is part of Kodi - https://kodi.tv
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 *  See LICENSES/README.md for more information.
 */

#include "Ros2VideoSubscription.h"

#include "smarthome/guibridge/SmartHomeGuiBridge.h"
#include "smarthome/rendering/SmartHomeRenderer.h"
#include "smarthome/ros2/Ros2Translator.h"
#include "smarthome/streams/ISmartHomeStream.h"
#include "smarthome/streams/SmartHomeStreamManager.h"
#include "smarthome/streams/SmartHomeStreamSwFramebuffer.h"
#include "utils/log.h"

#if defined(HAS_CAMERA_OPENCV)
#include <opencv2/imgproc.hpp>
#endif

#include <cstring>
#include <exception>
#include <limits>

#include <builtin_interfaces/msg/time.hpp>
#include <image_transport/image_transport.hpp>
#include <image_transport/transport_hints.hpp>
#include <rclcpp/qos.hpp>
#include <rclcpp/rclcpp.hpp>

extern "C"
{
#include <libavutil/imgutils.h>
#include <libavutil/pixfmt.h>
#include <libswscale/swscale.h>
}

using namespace KODI;
using namespace SMART_HOME;

CRos2VideoSubscription::CRos2VideoSubscription(std::shared_ptr<rclcpp::Node> node,
                                               CSmartHomeGuiBridge& guiBridge,
                                               const std::string& topic,
                                               const std::string& imageTransport)
  : m_node(std::move(node)),
    m_guiBridge(guiBridge),
    m_topic(topic),
    m_imageTransport(imageTransport),
    m_streamManager(std::make_unique<CSmartHomeStreamManager>()),
    m_renderer(std::make_unique<CSmartHomeRenderer>(m_guiBridge, *m_streamManager))
{
}

CRos2VideoSubscription::~CRos2VideoSubscription()
{
  Deinitialize();
}

void CRos2VideoSubscription::Initialize(const std::shared_ptr<rclcpp::CallbackGroup>& group)
{
  // Initialize rendering
  m_renderer->Initialize();
  m_rendererInitialized = true;

  CLog::Log(LOGDEBUG, "ROS2: Subscribing to {} using transport {}", m_topic, m_imageTransport);

  // Create subscriber
  try
  {
    rclcpp::SubscriptionOptions options;
    options.callback_group = group;
    const std::string stream = m_node->get_node_topics_interface()->resolve_topic_name(
        m_imageTransport == "raw" ? m_topic : m_topic + "/" + m_imageTransport);
    auto frames = m_node->create_publisher<builtin_interfaces::msg::Time>(
        "~/camera_frames" + stream, rclcpp::QoS{32}.best_effort());
    m_imgSubscriber = image_transport::create_subscription(
        *m_node, m_topic,
        [this, frames](const sensor_msgs::msg::Image::ConstSharedPtr& msg)
        {
          if (ReceiveImage(msg) && frames->get_subscription_count() != 0)
            frames->publish(static_cast<builtin_interfaces::msg::Time>(m_node->now()));
        },
        m_imageTransport, rclcpp::QoS{1}, options);
  }
  catch (const std::exception& e)
  {
    CLog::Log(LOGERROR, "ROS2: Failed to subscribe to {} using transport {}: {}", m_topic,
              m_imageTransport, e.what());
    throw;
  }
  catch (...)
  {
    CLog::Log(LOGERROR, "ROS2: Failed to subscribe to {} using transport {}: unknown error",
              m_topic, m_imageTransport);
    throw;
  }
}

void CRos2VideoSubscription::Deinitialize()
{
  // Deinitialize ROS
  m_imgSubscriber.shutdown();

  // Deinitialize stream
  if (m_stream)
    m_streamManager->CloseStream(std::move(m_stream));

  // Deinitialize video
  if (m_pixelScaler != nullptr)
  {
    sws_freeContext(m_pixelScaler);
    m_pixelScaler = nullptr;
  }

  // Deinitialize rendering
  if (m_rendererInitialized)
  {
    m_renderer->Deinitialize();
    m_rendererInitialized = false;
  }

  m_lastTimestamp.reset();
}

void CRos2VideoSubscription::FrameMove()
{
  //! @todo Remove GUI dependency
  if (m_renderer)
    m_renderer->FrameMove();
}

bool CRos2VideoSubscription::ReceiveImage(const std::shared_ptr<const sensor_msgs::msg::Image>& msg)
{
  const rclcpp::Time msgTimestamp{msg->header.stamp};
  if (m_lastTimestamp && msgTimestamp <= *m_lastTimestamp)
  {
    const rclcpp::Duration latency = *m_lastTimestamp - msgTimestamp;
    const double latencyMs = static_cast<double>(latency.nanoseconds()) / 1'000'000.0;
    CLog::Log(LOGDEBUG,
              "ROS2 Video: Dropping out-of-order frame {}.{:09} (last {}.{:09}, late by {:.3f} ms)",
              msg->header.stamp.sec, msg->header.stamp.nanosec, m_lastTimestamp->seconds(),
              m_lastTimestamp->nanoseconds(), latencyMs);
    return false;
  }
  m_lastTimestamp = msgTimestamp;

  const uint32_t width = msg->width;
  const uint32_t height = msg->height;
  const bool isBigEndian = static_cast<bool>(msg->is_bigendian);
  const AVPixelFormat format = CRos2Translator::TranslateEncoding(msg->encoding, isBigEndian);
  const uint32_t stride = msg->step;
  const size_t size = msg->data.size();
  const uint8_t* const data = msg->data.data();

  //! @todo Remove verbose logging
  //CLog::Log(LOGDEBUG, "SMARTHOME: Got frame");

  if (format == AV_PIX_FMT_NONE)
  {
    CLog::Log(LOGERROR, "ROS2: Unknown encoding: {}", msg->encoding);
    return false;
  }

  constexpr auto maxInt = static_cast<unsigned int>(std::numeric_limits<int>::max());
  const int packedStride = width <= maxInt ? av_image_get_linesize(format, width, 0) : -1;
  if (packedStride <= 0 || !height || height > maxInt || stride > maxInt ||
      stride < static_cast<unsigned int>(packedStride) || size % height || size / height != stride)
  {
    CLog::Log(LOGERROR, "ROS2 Video: Invalid stride (width={}, height={}, stride={}, size={})",
              width, height, stride, size);
    return false;
  }

  // Create stream if it doesn't exist
  if (!m_stream)
  {
    m_stream = m_streamManager->OpenStream(format, width, height);
    if (!m_stream)
    {
      CLog::Log(LOGERROR, "ROS2: Failed to create stream of type {} ({}x{})", msg->encoding, width,
                height);
      return false;
    }
  }

  AVPixelFormat targetFormat = AV_PIX_FMT_NONE;
  uint8_t* targetData = nullptr;
  size_t targetSize = 0;
  if (!m_stream->GetBuffer(width, height, targetFormat, targetData, targetSize) ||
      targetData == nullptr)
  {
    // Getting a buffer could fail if the stream has no visible targets
    return false;
  }

  // Pixel conversion
  const size_t targetStride = targetSize / height;
  const int packedTarget = av_image_get_linesize(targetFormat, width, 0);
  if (packedTarget <= 0 || targetSize % height || targetStride > maxInt ||
      targetStride < static_cast<size_t>(packedTarget))
  {
    m_stream->ReleaseBuffer(targetData);
    return false;
  }

#if defined(HAS_CAMERA_OPENCV)
  if (targetFormat == AV_PIX_FMT_BGR0 &&
      (format == AV_PIX_FMT_BGR24 || format == AV_PIX_FMT_RGB24))
  {
    try
    {
      const cv::Mat source(height, width, CV_8UC3, const_cast<uint8_t*>(data), stride);
      cv::Mat destination(height, width, CV_8UC4, targetData, targetStride);
      {
        // IPP's channel swap is slow on a write-combining mapping. This switch is thread-local.
        struct RestoreIPP
        {
          bool disabled;
          ~RestoreIPP()
          {
            if (disabled)
              cv::ipp::setUseIPP(true);
          }
        } restore{cv::ipp::useIPP()};
        if (restore.disabled)
          cv::ipp::setUseIPP(false);
        cv::cvtColor(source, destination,
                     format == AV_PIX_FMT_BGR24 ? cv::COLOR_BGR2BGRA : cv::COLOR_RGB2BGRA);
      }
      if (destination.data == targetData && destination.step == targetStride)
      {
        m_stream->AddData(width, height, targetData, targetSize);
        m_stream->ReleaseBuffer(targetData);
        return true;
      }
    }
    catch (const cv::Exception& e)
    {
      CLog::Log(LOGDEBUG, "ROS2 Video: OpenCV conversion failed: {}", e.what());
    }
  }
#endif

  SwsContext*& scalerContext = m_pixelScaler;
  scalerContext = sws_getCachedContext(scalerContext, width, height, format, width, height,
                                       targetFormat, SWS_FAST_BILINEAR, nullptr, nullptr, nullptr);

  if (scalerContext == nullptr)
  {
    CLog::Log(LOGERROR, "ROS2: Failed to create pixel scaler");
    m_stream->ReleaseBuffer(targetData);
    return false;
  }

  uint8_t* src[] = {const_cast<uint8_t*>(data), nullptr, nullptr, nullptr};
  int srcStride[] = {static_cast<int>(stride), 0, 0, 0};
  uint8_t* dst[] = {targetData, nullptr, nullptr, nullptr};
  int dstStride[] = {static_cast<int>(targetStride), 0, 0, 0};

  sws_scale(scalerContext, src, srcStride, 0, height, dst, dstStride);

  m_stream->AddData(width, height, targetData, targetSize);

  m_stream->ReleaseBuffer(targetData);
  return true;
}
