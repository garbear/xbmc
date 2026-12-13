/*
 *  Copyright (C) 2021-2026 Team Kodi
 *  This file is part of Kodi - https://kodi.tv
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 *  See LICENSES/README.md for more information.
 */

#include "Ros2VideoSubscription.h"

#if defined(HAS_ROS_CAMERA_SURFACE)
#include "Ros2CameraSurface.h"
#endif

#if defined(HAS_ROS_FFMPEG_PACKETS)
#include "Ros2CameraDecoder.h"
#include "platform/Environment.h"
#endif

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

#include <algorithm>
#include <array>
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
#include <libavutil/frame.h>
#include <libavutil/imgutils.h>
#include <libavutil/pixdesc.h>
#if defined(HAS_ROS_FFMPEG_PACKETS)
#include <libavutil/hwcontext.h>
#endif
#include <libavutil/pixfmt.h>
#include <libswscale/swscale.h>
}

using namespace KODI;
using namespace SMART_HOME;

namespace
{
unsigned ReadGray16(const uint8_t* pixel, bool bigEndian)
{
  return bigEndian ? (pixel[0] << 8) | pixel[1] : (pixel[1] << 8) | pixel[0];
}

unsigned Gray16WhitePoint(const AVFrame& frame)
{
  const bool bigEndian = frame.format == AV_PIX_FMT_GRAY16BE;
  // Ignore missing depth (zero) and isolated bright IR reflections when setting white.
  std::array<size_t, 256> histogram{};
  size_t samples = 0;
  for (int64_t y = 0; y < frame.height; y += 8)
  {
    const uint8_t* row = frame.data[0] + y * frame.linesize[0];
    for (int x = 0; x < frame.width; x += 8)
    {
      const unsigned value = ReadGray16(row + 2 * x, bigEndian);
      if (value != 0)
      {
        ++histogram[value >> 8];
        ++samples;
      }
    }
  }

  size_t rank = samples - samples / 100;
  unsigned bin = 0;
  while (bin + 1 < histogram.size() && rank > histogram[bin])
    rank -= histogram[bin++];
  return (bin << 8) | 255;
}

void MakeGray16Preview(AVFrame& frame, unsigned white, std::vector<uint8_t>& preview)
{
  const bool bigEndian = frame.format == AV_PIX_FMT_GRAY16BE;
  const unsigned gain = ((255u << 16) + white / 2) / white;

  preview.resize(static_cast<size_t>(frame.width) * frame.height);
  for (int y = 0; y < frame.height; ++y)
  {
    const uint8_t* row = frame.data[0] + static_cast<size_t>(y) * frame.linesize[0];
    uint8_t* out = preview.data() + static_cast<size_t>(y) * frame.width;
    for (int x = 0; x < frame.width; ++x)
      out[x] = (std::min(ReadGray16(row + 2 * x, bigEndian), white) * gain + 32768) >> 16;
  }
  frame.format = AV_PIX_FMT_GRAY8;
  frame.data[0] = preview.data();
  frame.linesize[0] = frame.width;
}
} // namespace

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
    const auto signalFrame = [node = m_node, frames]
    {
      if (frames->get_subscription_count() != 0)
        frames->publish(static_cast<builtin_interfaces::msg::Time>(node->now()));
    };
    const auto subscribeImages = [this, options, signalFrame]
    {
      m_imgSubscriber = image_transport::create_subscription(
          *m_node, m_topic,
          [this, signalFrame](const sensor_msgs::msg::Image::ConstSharedPtr& msg)
          {
            if (ReceiveImage(msg))
              signalFrame();
          },
          m_imageTransport, rclcpp::QoS{1}, options);
    };

#if defined(HAS_ROS_FFMPEG_PACKETS)
    if ((m_imageTransport == "h264" || m_imageTransport == "h265") &&
        CEnvironment::getenv("KODI_ROS_VIDEO_DECODER") != "image_transport")
    {
      m_decoder = std::make_unique<CRos2CameraDecoder>(stream);
      using Packet = CRos2CameraDecoder::Packet;
      constexpr size_t queueDepth = 16;
      m_packetSubscriber = m_node->create_subscription<Packet>(
          stream, rclcpp::QoS{queueDepth}.reliability_best_available(),
          [this, signalFrame, subscribeImages](Packet::ConstSharedPtr msg,
                                               const rclcpp::MessageInfo& info)
          {
            // Drain at most one queue per callback so other cameras also get a turn.
            const auto subscription =
                std::static_pointer_cast<rclcpp::Subscription<Packet>>(m_packetSubscriber);
            const Packet* packet = msg.get();
            auto gid = info.get_rmw_message_info().publisher_gid;
            std::array<Packet, 2> queued;
            for (size_t i = 0; i < queueDepth; ++i)
            {
              if (!CRos2CameraDecoder::Supports(packet->encoding))
              {
                CLog::Log(LOGINFO, "ROS2 Video {}: delegating {} to ffmpeg_image_transport",
                          m_topic, packet->encoding);
#if defined(HAS_ROS_CAMERA_SURFACE)
                m_surface.reset();
#endif
                m_lastTimestamp.reset();
                try
                {
                  subscribeImages();
                }
                catch (const std::exception& e)
                {
                  CLog::Log(LOGERROR, "ROS2 Video {}: cannot start ffmpeg_image_transport: {}",
                            m_topic, e.what());
                }
                m_packetSubscriber.reset();
                m_decoder.reset();
                return;
              }
              if (!m_publisher || std::memcmp(m_publisher->data, gid.data, sizeof(gid.data)) != 0)
              {
                m_publisher = gid;
                m_decoder->Reset();
#if defined(HAS_ROS_CAMERA_SURFACE)
                m_trySurface = true;
                m_logSurface = true;
#endif
                m_lastTimestamp.reset();
              }

              auto& next = queued[i % queued.size()];
              rclcpp::MessageInfo nextInfo;
              const bool pending = i + 1 < queueDepth && subscription->take(next, nextInfo);
              // Reconstruct reference frames in order, but only draw the newest picture.
              if (!pending || !(next.flags & AV_PKT_FLAG_KEY))
              {
                m_decoder->Decode(*packet,
                                  [this, &signalFrame, pending](const AVFrame& frame)
                                  {
                                    if (pending)
                                      return 0;
                                    const int result = ReceiveDecodedFrame(frame);
                                    if (result > 0)
                                    {
                                      if (frame.pts != AV_NOPTS_VALUE)
                                        m_lastTimestamp.emplace(frame.pts, RCL_ROS_TIME);
                                      signalFrame();
                                    }
                                    return result;
                                  });
              }
              if (!pending)
                break;
              packet = &next;
              gid = nextInfo.get_rmw_message_info().publisher_gid;
            }
          },
          options);
      return;
    }
#endif
    subscribeImages();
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
#if defined(HAS_ROS_FFMPEG_PACKETS)
  m_packetSubscriber.reset();
#if defined(HAS_ROS_CAMERA_SURFACE)
  m_surface.reset();
#endif
  m_decoder.reset();
  av_frame_free(&m_download);
#endif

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

  AVFrame frame{};
  frame.format = format;
  frame.width = width;
  frame.height = height;
  frame.data[0] = const_cast<uint8_t*>(data);
  frame.linesize[0] = stride;
  frame.colorspace = AVCOL_SPC_RGB;
  const bool gray16 = format == AV_PIX_FMT_GRAY16LE || format == AV_PIX_FMT_GRAY16BE;
  const unsigned white = gray16 ? Gray16WhitePoint(frame) : 0;
#if defined(HAS_ROS_CAMERA_SURFACE)
  if (m_trySurface && m_renderer->GetRenderManager() && CRos2CameraSurface::SupportsRaw(frame))
  {
    const int result = DrawSurface(frame, white);
    if (result >= 0)
      return result > 0;
  }
  m_surface.reset();
#endif
  if (gray16)
    MakeGray16Preview(frame, white, m_grayPreview);
  return WriteFrame(frame) > 0;
}

#if defined(HAS_ROS_CAMERA_SURFACE)
int CRos2VideoSubscription::DrawSurface(const AVFrame& frame, unsigned int whitePoint)
{
  if (m_stream)
    m_streamManager->CloseStream(std::move(m_stream));
  if (!m_surface)
    m_surface = CRos2CameraSurface::Create(*m_renderer->GetRenderManager());

  const int result = m_surface->Draw(frame, whitePoint);
  if (result > 0 && m_logSurface)
  {
    const auto* format = av_get_pix_fmt_name(static_cast<AVPixelFormat>(frame.format));
    CLog::Log(LOGINFO, "ROS2 Video {}: {} -> {} -> RetroPlayer GPU framebuffer", m_topic, format,
              CRos2CameraSurface::SupportsRaw(frame) ? "native texture upload"
                                                     : "DMA-BUF/EGLImage");
    m_logSurface = false;
  }
  else if (result < 0)
  {
    CLog::Log(LOGWARNING, "ROS2 Video {}: GPU framebuffer failed ({}), using software framebuffer",
              m_topic, result);
    m_trySurface = false;
  }
  return result;
}
#endif

int CRos2VideoSubscription::WriteFrame(const AVFrame& frame)
{
  const int width = frame.width;
  const int height = frame.height;
  const auto format = static_cast<AVPixelFormat>(frame.format);
  if (!m_stream || width != m_frameWidth || height != m_frameHeight)
  {
    if (m_stream)
      m_streamManager->CloseStream(std::move(m_stream));
    m_stream = m_streamManager->OpenStream(format, width, height);
    m_frameWidth = width;
    m_frameHeight = height;
    if (!m_stream)
    {
      CLog::Log(LOGERROR, "ROS2 Video {}: could not open framebuffer ({}x{})", m_topic, width,
                height);
      return 0;
    }
  }

  AVPixelFormat targetFormat = AV_PIX_FMT_NONE;
  uint8_t* targetData = nullptr;
  size_t targetSize = 0;
  if (!m_stream->GetBuffer(width, height, targetFormat, targetData, targetSize) ||
      targetData == nullptr)
  {
    // Getting a buffer could fail if the stream has no visible targets
    return 0;
  }

  // Pixel conversion
  const size_t targetStride = targetSize / height;
  const int packedTarget = av_image_get_linesize(targetFormat, width, 0);
  if (packedTarget <= 0 || targetSize % height || targetStride > std::numeric_limits<int>::max() ||
      targetStride < static_cast<size_t>(packedTarget))
  {
    m_stream->ReleaseBuffer(targetData);
    return AVERROR_INVALIDDATA;
  }

#if defined(HAS_CAMERA_OPENCV)
  if (frame.linesize[0] > 0 && targetFormat == AV_PIX_FMT_BGR0 &&
      (format == AV_PIX_FMT_BGR24 || format == AV_PIX_FMT_RGB24))
  {
    try
    {
      const cv::Mat source(height, width, CV_8UC3, frame.data[0], frame.linesize[0]);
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
        return 1;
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
    return AVERROR_INVALIDDATA;
  }

  if (frame.colorspace != AVCOL_SPC_RGB)
  {
    int matrix = frame.colorspace;
    if (matrix == AVCOL_SPC_UNSPECIFIED)
      matrix = width > 1024 || height >= 600 ? SWS_CS_ITU709 : SWS_CS_ITU601;
    else if (matrix == AVCOL_SPC_BT2020_CL)
      matrix = SWS_CS_BT2020;
    const int* coefficients = sws_getCoefficients(matrix);
    sws_setColorspaceDetails(scalerContext, coefficients, frame.color_range == AVCOL_RANGE_JPEG,
                             coefficients, 1, 0, 1 << 16, 1 << 16);
  }
  uint8_t* dst[] = {targetData, nullptr, nullptr, nullptr};
  int dstStride[] = {static_cast<int>(targetStride), 0, 0, 0};
  const int rows = sws_scale(scalerContext, frame.data, frame.linesize, 0, height, dst, dstStride);
  if (rows == height)
    m_stream->AddData(width, height, targetData, targetSize);
  m_stream->ReleaseBuffer(targetData);
  return rows == height ? 1 : AVERROR_INVALIDDATA;
}

#if defined(HAS_ROS_FFMPEG_PACKETS)
int CRos2VideoSubscription::ReceiveDecodedFrame(const AVFrame& decoded)
{
  if (decoded.pts != AV_NOPTS_VALUE)
  {
    const rclcpp::Time stamp{decoded.pts, RCL_ROS_TIME};
    if (m_lastTimestamp && stamp <= *m_lastTimestamp)
      return 0;
  }
  const int width = decoded.width;
  const int height = decoded.height;
  if (width <= 0 || height <= 0)
    return AVERROR_INVALIDDATA;

#if defined(HAS_ROS_CAMERA_SURFACE)
  if (CRos2CameraSurface::Supports(decoded) && m_renderer->GetRenderManager() && m_trySurface)
  {
    const int result = DrawSurface(decoded);
    if (result >= 0)
      return result;
  }
  m_surface.reset();
#endif
  const AVFrame* frame = &decoded;
  const auto* descriptor = av_pix_fmt_desc_get(static_cast<AVPixelFormat>(decoded.format));
  if (!descriptor)
    return AVERROR_INVALIDDATA;
  if (descriptor->flags & AV_PIX_FMT_FLAG_HWACCEL)
  {
    if (!decoded.hw_frames_ctx)
      return AVERROR(ENOSYS);
    if (!m_download)
      m_download = av_frame_alloc();
    if (!m_download)
      return AVERROR(ENOMEM);
    const auto* frames = reinterpret_cast<const AVHWFramesContext*>(decoded.hw_frames_ctx->data);
    if (m_download->width != width || m_download->height != height ||
        m_download->format != frames->sw_format)
      av_frame_unref(m_download);
    const int ret = av_hwframe_transfer_data(m_download, &decoded, 0);
    if (ret < 0)
      return ret;
    m_download->colorspace = decoded.colorspace;
    m_download->color_range = decoded.color_range;
    frame = m_download;
  }
  if (!m_stream || width != m_frameWidth || height != m_frameHeight)
    CLog::Log(LOGINFO, "ROS2 Video {}: {}{} -> packed RetroPlayer framebuffer", m_topic,
              frame == &decoded ? "" : "hardware download -> ",
              av_get_pix_fmt_name(static_cast<AVPixelFormat>(frame->format)));
  return WriteFrame(*frame);
}
#endif
