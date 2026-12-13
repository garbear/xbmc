/*
 *  Copyright (C) 2026 Team Kodi
 *  This file is part of Kodi - https://kodi.tv
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 *  See LICENSES/README.md for more information.
 */

#include "Ros2CameraDecoder.h"

#include "cores/FFmpeg.h"
#include "platform/Environment.h"
#include "utils/log.h"

extern "C"
{
#include <libavutil/hwcontext.h>
#include <libavutil/pixdesc.h>
}

#include <algorithm>
#include <cstring>
#include <fstream>
#include <iterator>
#include <limits>
#include <string_view>

using namespace KODI::SMART_HOME;

namespace
{
enum class Platform
{
  OTHER,
  MACOS,
  PI4,
  PI5,
};

Platform GetPlatform()
{
#if defined(TARGET_DARWIN_OSX)
  return Platform::MACOS;
#else
  std::ifstream input("/proc/device-tree/compatible", std::ios::binary);
  const std::string compatibles{std::istreambuf_iterator<char>{input}, {}};
  if (compatibles.find("brcm,bcm2711") != std::string::npos)
    return Platform::PI4;
  if (compatibles.find("brcm,bcm2712") != std::string::npos)
    return Platform::PI5;
  return Platform::OTHER;
#endif
}

AVCodecID GetCodecId(std::string_view encoding)
{
  const auto token = encoding.substr(0, encoding.find(';'));
  if (token == "h264")
    return AV_CODEC_ID_H264;
  if (token == "hevc")
    return AV_CODEC_ID_HEVC;
  return AV_CODEC_ID_NONE;
}
} // namespace

CRos2CameraDecoder::CRos2CameraDecoder(const std::string& topic)
  : m_topic(topic),
    m_frame(av_frame_alloc()),
    m_packet(av_packet_alloc())
{
}

CRos2CameraDecoder::~CRos2CameraDecoder()
{
  avcodec_free_context(&m_context);
  av_frame_free(&m_frame);
  av_packet_free(&m_packet);
}

bool CRos2CameraDecoder::Supports(const std::string& encoding)
{
  if (GetCodecId(encoding) == AV_CODEC_ID_NONE)
    return false;
  // Mono and Bayer may be packed into the luma plane by ffmpeg_image_transport.
  const size_t separator = encoding.rfind(';');
  if (separator == std::string::npos)
    return true;
  const std::string_view source = std::string_view(encoding).substr(separator + 1);
  return source == "bgr8" || source == "rgb8" || source == "bgra8" || source == "rgba8";
}

void CRos2CameraDecoder::Reset()
{
  avcodec_free_context(&m_context);
  m_requested = AV_PIX_FMT_NONE;
  m_tryHardware = CEnvironment::getenv("KODI_ROS_VIDEO_DECODER") != "software";
  m_logOutput = true;
  m_encoding.clear();
}

AVPixelFormat CRos2CameraDecoder::GetFormat(AVCodecContext* context, const AVPixelFormat* formats)
{
  const auto& self = *static_cast<const CRos2CameraDecoder*>(context->opaque);
  for (const auto* fmt = formats; *fmt != AV_PIX_FMT_NONE; ++fmt)
  {
    const auto* desc = av_pix_fmt_desc_get(*fmt);
    if (self.m_requested != AV_PIX_FMT_NONE ? *fmt == self.m_requested
                                            : desc && !(desc->flags & AV_PIX_FMT_FLAG_HWACCEL))
      return *fmt;
  }
  return AV_PIX_FMT_NONE;
}

int CRos2CameraDecoder::Open(AVCodecID id, bool hardware, int width, int height)
{
  avcodec_free_context(&m_context);
  m_requested = AV_PIX_FMT_NONE;
  m_hardware = hardware;
  m_logOutput = true;

  static const Platform platform = GetPlatform();
  const bool pi = platform == Platform::PI4 || platform == Platform::PI5;
  const bool m2m = hardware && platform == Platform::PI4 && id == AV_CODEC_ID_H264;
  const char* name = m2m ? "h264_v4l2m2m" : avcodec_get_name(id);
  const AVCodec* codec = avcodec_find_decoder_by_name(name);
  if (!codec)
    return AVERROR_DECODER_NOT_FOUND;
  m_context = avcodec_alloc_context3(codec);
  if (!m_context)
    return AVERROR(ENOMEM);

  const char* backend = "software";
  const std::string renderNode = CEnvironment::getenv("KODI_RENDER_NODE");
  if (hardware && !m2m)
  {
    if (pi && id != AV_CODEC_ID_HEVC)
      return AVERROR(ENOSYS);
    if (platform == Platform::MACOS)
      backend = "videotoolbox";
    else
      backend = pi ? "v4l2request" : "vaapi";
    const AVHWDeviceType type = av_hwdevice_find_type_by_name(backend);
    const AVCodecHWConfig* config;
    for (int i = 0; (config = avcodec_get_hw_config(codec, i)); ++i)
      if (type != AV_HWDEVICE_TYPE_NONE && config->device_type == type &&
          (config->methods & AV_CODEC_HW_CONFIG_METHOD_HW_DEVICE_CTX))
        break;
    if (!config)
    {
      CLog::Log(LOGINFO, "ROS2 Video {}: {} has no {} hardware configuration", m_topic, name,
                backend);
      return AVERROR(ENOSYS);
    }
    m_requested = config->pix_fmt;
    const char* device =
        type == AV_HWDEVICE_TYPE_VAAPI && !renderNode.empty() ? renderNode.c_str() : nullptr;
    const int ret = av_hwdevice_ctx_create(&m_context->hw_device_ctx, type, device, nullptr, 0);
    if (ret < 0)
    {
      CLog::Log(LOGWARNING, "ROS2 Video {}: cannot create {} device {}: {}", m_topic, backend,
                device ? device : "(auto)", FFMPEG_HELP_TOOLS::FFMpegErrorToString(ret));
      return ret;
    }
  }
  else if (m2m)
  {
    backend = "v4l2m2m";
    for (int i = 0; const auto* config = avcodec_get_hw_config(codec, i); ++i)
      if (config->pix_fmt == AV_PIX_FMT_DRM_PRIME &&
          (config->methods & AV_CODEC_HW_CONFIG_METHOD_INTERNAL))
        m_requested = AV_PIX_FMT_DRM_PRIME;
  }

  m_context->opaque = this;
  m_context->get_format = GetFormat;
  m_context->coded_width = width;
  m_context->coded_height = height;
  m_context->pkt_timebase = {1, 1'000'000'000};
  // Per-camera frame threads would queue frames before a HUD can display them.
  m_context->thread_count = 1;

  CLog::Log(LOGINFO, "ROS2 Video {}: opening {} ({}) with FFmpeg {}", m_topic, name, backend,
            av_version_info());
  AVDictionary* options = nullptr;
  if (m2m && m_requested == AV_PIX_FMT_DRM_PRIME)
    av_dict_set(&options, "pixel_format", "nv12", 0);
  const int result = avcodec_open2(m_context, codec, &options);
  av_dict_free(&options);
  return result;
}

int CRos2CameraDecoder::Send(const Packet& msg, const FrameCallback& onFrame)
{
  int ret = av_new_packet(m_packet, static_cast<int>(msg.data.size()));
  if (ret < 0)
    return ret;
  std::memcpy(m_packet->data, msg.data.data(), msg.data.size());
  m_packet->flags = msg.flags;
  // libav returns the presentation timestamp with the decoded frame, also for reordered pictures.
  m_packet->pts =
      static_cast<int64_t>(msg.header.stamp.sec) * 1'000'000'000 + msg.header.stamp.nanosec;
  ret = avcodec_send_packet(m_context, m_packet);
  av_packet_unref(m_packet);
  if (ret < 0)
    return ret;

  while ((ret = avcodec_receive_frame(m_context, m_frame)) == 0)
  {
    const auto format = static_cast<AVPixelFormat>(m_frame->format);
    if (m_requested != AV_PIX_FMT_NONE && format != m_requested)
      ret = AVERROR(ENOSYS);
    else
      ret = onFrame(*m_frame);
    if (ret >= 0 && m_logOutput)
    {
      CLog::Log(LOGINFO, "ROS2 Video {}: decoded {}x{} with {} ({}), pixel format {}", m_topic,
                m_frame->width, m_frame->height, m_context->codec->name,
                m_hardware ? "hardware" : "software", av_get_pix_fmt_name(format));
      m_logOutput = false;
    }
    av_frame_unref(m_frame);
    if (ret < 0)
      return ret;
  }
  return ret == AVERROR(EAGAIN) ? 0 : ret;
}

void CRos2CameraDecoder::Decode(const Packet& msg, const FrameCallback& onFrame)
{
  const bool keyframe = (msg.flags & AV_PKT_FLAG_KEY) != 0;
  if (!m_frame || !m_packet || msg.data.empty() ||
      msg.data.size() > std::numeric_limits<int>::max() - AV_INPUT_BUFFER_PADDING_SIZE ||
      msg.width <= 0 || msg.height <= 0)
    return;
  if (msg.encoding != m_encoding || msg.width != m_width || msg.height != m_height)
  {
    Reset();
    m_encoding = msg.encoding;
    m_width = msg.width;
    m_height = msg.height;
  }
  for (;;)
  {
    if (!m_context && !keyframe)
      return;
    const int open =
        m_context ? 0 : Open(GetCodecId(msg.encoding), m_tryHardware, m_width, m_height);
    const int ret = open < 0 ? open : Send(msg, onFrame);
    if (ret >= 0)
      return;
    avcodec_free_context(&m_context);
    CLog::Log(LOGWARNING, "ROS2 Video {}: {} {} failed ({}), {}", m_topic,
              m_hardware ? "hardware" : "software", open < 0 ? "decoder setup" : "decode/output",
              FFMPEG_HELP_TOOLS::FFMpegErrorToString(ret),
              m_hardware ? "falling back to software" : "waiting for the next key frame");
    if (!m_tryHardware)
      return;
    m_tryHardware = false;
  }
}
