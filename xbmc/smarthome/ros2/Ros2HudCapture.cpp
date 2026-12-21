/*
 *  Copyright (C) 2026 Team Kodi
 *  This file is part of Kodi - https://kodi.tv
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 *  See LICENSES/README.md for more information.
 */

#include "Ros2HudCapture.h"

#if defined(HAS_ROS_CAMERA_SURFACE) && defined(HAS_GL)
#include "ServiceBroker.h"
#include "cores/FFmpeg.h"
#include "guilib/GUIComponent.h"
#include "guilib/GUIWindow.h"
#include "guilib/GUIWindowManager.h"
#include "platform/Environment.h"
#include "utils/URIUtils.h"
#include "utils/log.h"

#include <array>
#include <chrono>
#include <condition_variable>
#include <mutex>
#include <stdexcept>
#include <thread>

#include <ffmpeg_image_transport_msgs/msg/ffmpeg_packet.hpp>
#include <rclcpp/rclcpp.hpp>
#include <unistd.h>
#include <va/va.h>
#include <va/va_drmcommon.h>
#include <va/va_vpp.h>

#include "system_gl.h"

#include <EGL/egl.h>
#include <EGL/eglext.h>

extern "C"
{
#include <libavutil/hwcontext.h>
#include <libavutil/hwcontext_vaapi.h>
}

namespace KODI::SMART_HOME
{
namespace
{
using Packet = ffmpeg_image_transport_msgs::msg::FFMPEGPacket;
using Clock = std::chrono::steady_clock;
constexpr int WIDTH = 1280;
constexpr int HEIGHT = 720;
constexpr int FPS = 20;

void Check(int result)
{
  if (result < 0)
    throw std::runtime_error(FFMPEG_HELP_TOOLS::FFMpegErrorToString(result));
}

void CheckVA(VAStatus status)
{
  if (status != VA_STATUS_SUCCESS)
    throw std::runtime_error(vaErrorStr(status));
}

class CHudCapture final : public IRos2HudCapture
{
public:
  ~CHudCapture() override;
  void Present(int width, int height) override;

private:
  void Open();
  void OpenEncoder();
  void Blit(int width, int height);
  void Encode();
  void Run();

  std::shared_ptr<rclcpp::Node> m_node;
  rclcpp::Publisher<Packet>::SharedPtr m_publisher;
  AVBufferRef* m_device{};
  AVCodecContext* m_encoder{};
  AVFrame* m_frame{};
  AVPacket* m_packet{};
  VADisplay m_display{};
  VAConfigID m_config{VA_INVALID_ID};
  VAContextID m_context{VA_INVALID_ID};
  VASurfaceID m_rgb{VA_INVALID_ID};
  EGLImageKHR m_image{EGL_NO_IMAGE_KHR};
  EGLDisplay m_egl{EGL_NO_DISPLAY};
  Clock::time_point m_next{};
  int64_t m_pts{};
  // Keep presentation stamps across the VAAPI encoder's asynchronous delay.
  std::array<builtin_interfaces::msg::Time, FPS> m_stamps;
  std::mutex m_mutex;
  std::condition_variable m_ready;
  bool m_pending{};
  bool m_stop{};
  std::thread m_worker;
};

CHudCapture::~CHudCapture()
{
  {
    std::lock_guard lock(m_mutex);
    m_stop = true;
    m_ready.notify_one();
  }
  if (m_worker.joinable())
    m_worker.join();
  if (m_image)
    reinterpret_cast<PFNEGLDESTROYIMAGEKHRPROC>(eglGetProcAddress("eglDestroyImageKHR"))(m_egl,
                                                                                         m_image);
  if (m_context != VA_INVALID_ID)
    vaDestroyContext(m_display, m_context);
  if (m_config != VA_INVALID_ID)
    vaDestroyConfig(m_display, m_config);
  if (m_rgb != VA_INVALID_ID)
    vaDestroySurfaces(m_display, &m_rgb, 1);
  av_packet_free(&m_packet);
  av_frame_free(&m_frame);
  avcodec_free_context(&m_encoder);
  av_buffer_unref(&m_device);
}

void CHudCapture::OpenEncoder()
{
  const auto* codec = avcodec_find_encoder_by_name("hevc_vaapi");
  if (!codec)
    throw std::runtime_error("Missing hevc_vaapi");
  m_encoder = avcodec_alloc_context3(codec);
  if (!m_encoder)
    throw std::bad_alloc();
  m_encoder->hw_frames_ctx = av_hwframe_ctx_alloc(m_device);
  if (!m_encoder->hw_frames_ctx)
    throw std::bad_alloc();
  auto* pool = reinterpret_cast<AVHWFramesContext*>(m_encoder->hw_frames_ctx->data);
  pool->format = m_encoder->pix_fmt = AV_PIX_FMT_VAAPI;
  pool->sw_format = AV_PIX_FMT_NV12;
  pool->width = m_encoder->width = WIDTH;
  pool->height = m_encoder->height = HEIGHT;
  Check(av_hwframe_ctx_init(m_encoder->hw_frames_ctx));
  m_encoder->time_base = {1, FPS};
  m_encoder->framerate = {FPS, 1};
  m_encoder->gop_size = FPS / 2;
  m_encoder->max_b_frames = 0;
  m_encoder->bit_rate = 4000000;
  AVDictionary* options{};
  av_dict_set(&options, "async_depth", "1", 0);
  const int opened = avcodec_open2(m_encoder, codec, &options);
  av_dict_free(&options);
  Check(opened);
  CLog::Log(LOGINFO, "Train HUD: GL DMA-BUF to VAAPI NV12 and HEVC, {}x{}", WIDTH, HEIGHT);
}

void CHudCapture::Open()
{
  Check(av_hwdevice_ctx_create(&m_device, AV_HWDEVICE_TYPE_VAAPI, nullptr, nullptr, 0));
  auto* device = reinterpret_cast<AVHWDeviceContext*>(m_device->data);
  m_display = static_cast<AVVAAPIDeviceContext*>(device->hwctx)->display;
  m_frame = av_frame_alloc();
  m_packet = av_packet_alloc();
  if (!m_frame || !m_packet)
    throw std::bad_alloc();

  CheckVA(vaCreateConfig(m_display, VAProfileNone, VAEntrypointVideoProc, nullptr, 0, &m_config));
  CheckVA(
      vaCreateContext(m_display, m_config, WIDTH, HEIGHT, VA_PROGRESSIVE, nullptr, 0, &m_context));

  // Request an uncompressed DMA-BUF shared by GL and VA video processing.
  uint64_t linear{};
  VADRMFormatModifierList modifiers{1, &linear};
  VASurfaceAttrib attributes[2]{};
  attributes[0].type = VASurfaceAttribPixelFormat;
  attributes[0].flags = VA_SURFACE_ATTRIB_SETTABLE;
  attributes[0].value.type = VAGenericValueTypeInteger;
  attributes[0].value.value.i = VA_FOURCC_BGRA;
  attributes[1].type = VASurfaceAttribDRMFormatModifiers;
  attributes[1].flags = VA_SURFACE_ATTRIB_SETTABLE;
  attributes[1].value.type = VAGenericValueTypePointer;
  attributes[1].value.value.p = &modifiers;
  CheckVA(vaCreateSurfaces(m_display, VA_RT_FORMAT_RGB32, WIDTH, HEIGHT, &m_rgb, 1, attributes, 2));
  VADRMPRIMESurfaceDescriptor desc{};
  CheckVA(vaExportSurfaceHandle(m_display, m_rgb, VA_SURFACE_ATTRIB_MEM_TYPE_DRM_PRIME_2,
                                VA_EXPORT_SURFACE_WRITE_ONLY | VA_EXPORT_SURFACE_SEPARATE_LAYERS,
                                &desc));
  m_egl = eglGetCurrentDisplay();
  auto create = reinterpret_cast<PFNEGLCREATEIMAGEKHRPROC>(eglGetProcAddress("eglCreateImageKHR"));
  if (create && desc.num_objects == 1 && desc.num_layers == 1 && desc.layers[0].num_planes == 1)
  {
    const auto& layer = desc.layers[0];
    const uint64_t modifier = desc.objects[0].drm_format_modifier;
    const EGLint attrs[] = {EGL_WIDTH,
                            WIDTH,
                            EGL_HEIGHT,
                            HEIGHT,
                            EGL_LINUX_DRM_FOURCC_EXT,
                            EGLint(layer.drm_format),
                            EGL_DMA_BUF_PLANE0_FD_EXT,
                            desc.objects[0].fd,
                            EGL_DMA_BUF_PLANE0_OFFSET_EXT,
                            EGLint(layer.offset[0]),
                            EGL_DMA_BUF_PLANE0_PITCH_EXT,
                            EGLint(layer.pitch[0]),
                            EGL_DMA_BUF_PLANE0_MODIFIER_LO_EXT,
                            EGLint(modifier),
                            EGL_DMA_BUF_PLANE0_MODIFIER_HI_EXT,
                            EGLint(modifier >> 32),
                            EGL_NONE};
    m_image = create(m_egl, EGL_NO_CONTEXT, EGL_LINUX_DMA_BUF_EXT, nullptr, attrs);
  }
  for (unsigned i = 0; i < desc.num_objects; ++i)
    close(desc.objects[i].fd);
  if (!m_image)
    throw std::runtime_error("VA surface import into EGL failed");
  m_worker = std::thread(&CHudCapture::Run, this);
}

void CHudCapture::Blit(int width, int height)
{
  using BindImage = void (*)(GLenum, void*);
  static auto bind =
      reinterpret_cast<BindImage>(eglGetProcAddress("glEGLImageTargetRenderbufferStorageOES"));
  if (!bind)
    throw std::runtime_error("Missing EGL renderbuffer import");
  GLint draw, previous;
  glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &draw);
  glGetIntegerv(GL_RENDERBUFFER_BINDING, &previous);
  const auto scissor = glIsEnabled(GL_SCISSOR_TEST);
  GLuint fbo, buffer;
  glGenFramebuffers(1, &fbo);
  glGenRenderbuffers(1, &buffer);
  glBindFramebuffer(GL_DRAW_FRAMEBUFFER, fbo);
  glBindRenderbuffer(GL_RENDERBUFFER, buffer);
  bind(GL_RENDERBUFFER, m_image);
  glFramebufferRenderbuffer(GL_DRAW_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, buffer);
  const bool complete = glCheckFramebufferStatus(GL_DRAW_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
  if (complete)
  {
    glDisable(GL_SCISSOR_TEST);
    glBlitFramebuffer(0, height, width, 0, 0, 0, WIDTH, HEIGHT, GL_COLOR_BUFFER_BIT, GL_LINEAR);
    if (scissor)
      glEnable(GL_SCISSOR_TEST);
    glFlush();
  }
  glBindFramebuffer(GL_DRAW_FRAMEBUFFER, draw);
  glBindRenderbuffer(GL_RENDERBUFFER, previous);
  glDeleteRenderbuffers(1, &buffer);
  glDeleteFramebuffers(1, &fbo);
  if (!complete)
    throw std::runtime_error("Incomplete capture framebuffer");
}

void CHudCapture::Encode()
{
  av_frame_unref(m_frame);
  Check(av_hwframe_get_buffer(m_encoder->hw_frames_ctx, m_frame, 0));
  const auto output = static_cast<VASurfaceID>(reinterpret_cast<uintptr_t>(m_frame->data[3]));
  VAProcPipelineParameterBuffer pipeline{};
  pipeline.surface = m_rgb;
  pipeline.surface_color_standard = VAProcColorStandardSRGB;
  pipeline.output_color_standard = VAProcColorStandardBT601;
  VABufferID params;
  CheckVA(vaCreateBuffer(m_display, m_context, VAProcPipelineParameterBufferType, sizeof(pipeline),
                         1, &pipeline, &params));
  auto result = vaBeginPicture(m_display, m_context, output);
  if (result == VA_STATUS_SUCCESS)
    result = vaRenderPicture(m_display, m_context, &params, 1);
  vaDestroyBuffer(m_display, params);
  CheckVA(result);
  CheckVA(vaEndPicture(m_display, m_context));
  // Release the shared RGB surface only once the GPU has consumed the blit.
  CheckVA(vaSyncSurface(m_display, output));
  m_frame->pts = m_pts++;
  Check(avcodec_send_frame(m_encoder, m_frame));
  while (true)
  {
    const int rc = avcodec_receive_packet(m_encoder, m_packet);
    if (rc == AVERROR(EAGAIN))
      return;
    Check(rc);
    Packet packet;
    packet.header.stamp = m_stamps.at(m_packet->pts % FPS);
    packet.header.frame_id = "train_hud";
    packet.width = WIDTH;
    packet.height = HEIGHT;
    packet.pts = m_packet->pts;
    packet.flags = m_packet->flags;
    packet.encoding = "hevc;nv12;bgr8;bgr8";
    packet.data.assign(m_packet->data, m_packet->data + m_packet->size);
    av_packet_unref(m_packet);
    m_publisher->publish(packet);
  }
}

void CHudCapture::Run()
{
  std::unique_lock lock(m_mutex);
  while (true)
  {
    m_ready.wait(lock, [this] { return m_pending || m_stop; });
    if (m_stop)
      return;
    try
    {
      if (!m_encoder)
        OpenEncoder();
      Encode();
    }
    catch (const std::exception& e)
    {
      CLog::Log(LOGERROR, "Train HUD encoder failed: {}. Retrying on a new frame", e.what());
      av_packet_unref(m_packet);
      av_frame_unref(m_frame);
      avcodec_free_context(&m_encoder);
      // Leave time for a fresh keyframe before Hallway expires the picture.
      m_next = Clock::now() + std::chrono::milliseconds(250);
    }
    m_pending = false;
  }
}

void CHudCapture::Present(int width, int height)
{
  std::unique_lock lock(m_mutex, std::try_to_lock);
  if (!lock || m_pending || m_stop || Clock::now() < m_next || !rclcpp::ok())
    return;
  auto* gui = CServiceBroker::GetGUI();
  if (!gui)
    return;
  auto& manager = gui->GetWindowManager();
  auto* window = manager.GetWindow(manager.GetActiveWindowOrDialog());
  if (!window || URIUtils::GetFileName(window->GetProperty("xmlfile").asString()) != "TrainHUD.xml")
    return;
  try
  {
    if (!m_node)
    {
      m_node = std::make_shared<rclcpp::Node>("train_hud_capture");
      m_publisher = m_node->create_publisher<Packet>("/oasis/train_hud/screen/h265", 2);
    }
    if (!m_publisher->get_subscription_count())
      return;
    if (!m_worker.joinable())
      Open();
    m_stamps[m_pts % FPS] = m_node->now();
    Blit(width, height);
    m_next = Clock::now() + std::chrono::milliseconds(1000 / FPS);
    m_pending = true;
    m_ready.notify_one();
  }
  catch (const std::exception& e)
  {
    CLog::Log(LOGERROR, "Train HUD capture disabled: {}", e.what());
    m_stop = true;
    m_ready.notify_one();
  }
}
} // namespace
} // namespace KODI::SMART_HOME
#endif

std::unique_ptr<KODI::SMART_HOME::IRos2HudCapture> KODI::SMART_HOME::IRos2HudCapture::Create()
{
#if defined(HAS_ROS_CAMERA_SURFACE) && defined(HAS_GL)
  if (CEnvironment::getenv("OASIS_TRAIN_HUD_CAPTURE") == "1")
    return std::make_unique<CHudCapture>();
#endif
  return {};
}
