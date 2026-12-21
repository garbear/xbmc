set(HEADERS IRos2.h)

if (ROS2_FOUND)
  list(APPEND SOURCES Ros2.cpp
                      Ros2HudCapture.cpp
                      Ros2ControllerImu.cpp
                      Ros2InputPublisher.cpp
                      Ros2Node.cpp
                      Ros2NowPlayingPublisher.cpp
                      Ros2Observation.cpp
                      Ros2PoseSubscription.cpp
                      Ros2PeripheralSubscriber.cpp
                      Ros2PowerMeterManager.cpp
                      Ros2PowerMeterSubscriber.cpp
                      Ros2PropertyManager.cpp
                      Ros2PropertySubscriber.cpp
                      Ros2SystemHealthManager.cpp
                      Ros2SystemHealthSubscriber.cpp
                      Ros2Translator.cpp
                      Ros2VehicleManager.cpp
                      Ros2VehicleSubscriber.cpp
                      Ros2VideoSubscription.cpp
  )
  list(APPEND HEADERS Ros2.h
                      Ros2HudCapture.h
                      Ros2ControllerImu.h
                      Ros2InputPublisher.h
                      Ros2Node.h
                      Ros2NowPlayingPublisher.h
                      Ros2Observation.h
                      Ros2PoseSubscription.h
                      Ros2PeripheralSubscriber.h
                      Ros2PowerMeterManager.h
                      Ros2PowerMeterSubscriber.h
                      Ros2PropertyManager.h
                      Ros2PropertySubscriber.h
                      Ros2SystemHealthManager.h
                      Ros2SystemHealthSubscriber.h
                      Ros2Translator.h
                      Ros2VehicleManager.h
                      Ros2VehicleSubscriber.h
                      Ros2VideoSubscription.h
  )

  if(CMAKE_SYSTEM_NAME STREQUAL "Linux" OR CMAKE_SYSTEM_NAME STREQUAL "Darwin")
    find_package(ffmpeg_image_transport_msgs QUIET CONFIG)
    if(ffmpeg_image_transport_msgs_FOUND)
      list(APPEND SOURCES Ros2CameraDecoder.cpp)
      list(APPEND HEADERS Ros2CameraDecoder.h)
      if(TARGET ${APP_NAME_LC}::EGL AND
         ("wayland" IN_LIST CORE_PLATFORM_NAME_LC OR "gbm" IN_LIST CORE_PLATFORM_NAME_LC))
        if(TARGET ${APP_NAME_LC}::OpenGl AND TARGET ${APP_NAME_LC}::VAAPI)
          set(camera_surface Ros2CameraSurfaceOpenGL.cpp)
        elseif(TARGET ${APP_NAME_LC}::OpenGLES)
          get_target_property(gles_defs ${APP_NAME_LC}::OpenGLES INTERFACE_COMPILE_DEFINITIONS)
          if(gles_defs MATCHES "HAS_GLES=3")
            set(camera_surface Ros2CameraSurfaceOpenGLES.cpp)
          endif()
        endif()
        if(camera_surface)
          list(APPEND SOURCES Ros2CameraSurface.cpp ${camera_surface})
          list(APPEND HEADERS Ros2CameraSurface.h)
        endif()
      endif()
    endif()
  endif()

  core_add_library(smarthome_ros2)

  if(ffmpeg_image_transport_msgs_FOUND)
    target_compile_definitions(${CORE_LIBRARY} PRIVATE HAS_ROS_FFMPEG_PACKETS)
    if(camera_surface)
      target_compile_definitions(${CORE_LIBRARY} PRIVATE HAS_ROS_CAMERA_SURFACE)
    endif()
    target_link_libraries(${CORE_LIBRARY} PRIVATE ${ffmpeg_image_transport_msgs_TARGETS})
  endif()

  find_package(OpenCV QUIET CONFIG COMPONENTS core imgproc)
  if(OpenCV_FOUND)
    target_link_libraries(${CORE_LIBRARY} PRIVATE opencv_core opencv_imgproc)
    target_compile_definitions(${CORE_LIBRARY} PRIVATE HAS_CAMERA_OPENCV)
  endif()

  target_link_libraries(${CORE_LIBRARY} PUBLIC
    image_transport::image_transport
    ${oasis_msgs_TARGETS}
  )
else()
  if (NOT ENABLE_STATIC_LIBS)
    core_add_library(smarthome_ros2)
  endif()
endif()
