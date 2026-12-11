/*
 *  Copyright (C) 2021-2026 Team Kodi
 *  This file is part of Kodi - https://kodi.tv
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 *  See LICENSES/README.md for more information.
 */

#pragma once

#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include <image_transport/subscriber.hpp>
#include <rclcpp/time.hpp>
#include <sensor_msgs/msg/image.hpp>

struct SwsContext;
struct AVFrame;

namespace rclcpp
{
class CallbackGroup;
class Node;
class SubscriptionBase;
} // namespace rclcpp

namespace KODI
{
namespace SMART_HOME
{
class CRos2CameraDecoder;
class CRos2CameraSurface;
class CSmartHomeGuiBridge;
class CSmartHomeRenderer;
class CSmartHomeStreamManager;
class ISmartHomeStream;

class CRos2VideoSubscription
{
public:
  CRos2VideoSubscription(std::shared_ptr<rclcpp::Node> node,
                         CSmartHomeGuiBridge& guiBridge,
                         const std::string& topic,
                         const std::string& imageTransport);
  ~CRos2VideoSubscription();

  // Lifecycle functions
  void Initialize(const std::shared_ptr<rclcpp::CallbackGroup>& group);
  void Deinitialize();

  //! @todo Remove GUI dependency
  void FrameMove();

private:
  // ROS callback
  bool ReceiveImage(const std::shared_ptr<const sensor_msgs::msg::Image>& msg);

#if defined(HAS_ROS_FFMPEG_PACKETS)
  int ReceiveDecodedFrame(const AVFrame& frame);
  std::shared_ptr<rclcpp::SubscriptionBase> m_packetSubscriber;
  std::unique_ptr<CRos2CameraDecoder> m_decoder;
#if defined(HAS_ROS_CAMERA_SURFACE)
  int DrawSurface(const AVFrame& frame, unsigned int whitePoint = 0);
  std::unique_ptr<CRos2CameraSurface> m_surface;
  bool m_trySurface{true};
  bool m_logSurface{true};
#endif
  std::optional<rmw_gid_t> m_publisher;
  AVFrame* m_download{nullptr};
#endif

  int WriteFrame(const AVFrame& frame);

  // Construction parameters
  const std::shared_ptr<rclcpp::Node> m_node;
  CSmartHomeGuiBridge& m_guiBridge;
  const std::string m_topic;
  const std::string m_imageTransport;

  // ROS parameters
  image_transport::Subscriber m_imgSubscriber;

  // Smart home parameters
  std::unique_ptr<CSmartHomeStreamManager> m_streamManager;
  std::unique_ptr<ISmartHomeStream> m_stream;
  std::unique_ptr<CSmartHomeRenderer> m_renderer;

  // Video parameters
  std::vector<uint8_t> m_grayPreview;
  SwsContext* m_pixelScaler = nullptr;
  int m_frameWidth{};
  int m_frameHeight{};
  std::optional<rclcpp::Time> m_lastTimestamp;
  bool m_rendererInitialized{false};
};
} // namespace SMART_HOME
} // namespace KODI
