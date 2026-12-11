/*
 *  Copyright (C) 2026 Team Kodi
 *  This file is part of Kodi - https://kodi.tv
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 *  See LICENSES/README.md for more information.
 */

#pragma once

extern "C"
{
#include <libavcodec/avcodec.h>
}

#include <functional>
#include <string>

#include <ffmpeg_image_transport_msgs/msg/ffmpeg_packet.hpp>

namespace KODI::SMART_HOME
{
class CRos2CameraDecoder
{
public:
  using Packet = ffmpeg_image_transport_msgs::msg::FFMPEGPacket;
  // Return a libav error if the decoded surface cannot be presented.
  using FrameCallback = std::function<int(const AVFrame&)>;

  explicit CRos2CameraDecoder(const std::string& topic);
  ~CRos2CameraDecoder();
  CRos2CameraDecoder(const CRos2CameraDecoder&) = delete;
  CRos2CameraDecoder& operator=(const CRos2CameraDecoder&) = delete;

  static bool Supports(const std::string& encoding);
  void Reset();
  void Decode(const Packet& msg, const FrameCallback& onFrame);

private:
  int Open(AVCodecID id, bool hardware, int width, int height);
  int Send(const Packet& msg, const FrameCallback& onFrame);
  static AVPixelFormat GetFormat(AVCodecContext* context, const AVPixelFormat* formats);

  const std::string m_topic;
  AVCodecContext* m_context{nullptr};
  AVFrame* m_frame{nullptr};
  AVPacket* m_packet{nullptr};
  std::string m_encoding;
  int m_width{};
  int m_height{};
  AVPixelFormat m_requested{AV_PIX_FMT_NONE};
  bool m_hardware{false};
  bool m_tryHardware{true};
  bool m_logOutput{true};
};
} // namespace KODI::SMART_HOME
