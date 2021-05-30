set(HEADERS IRos2.h)

if (ROS2_FOUND)
  list(APPEND SOURCES Ros2.cpp
                      Ros2Node.cpp
                      Ros2OrientationSubscription.cpp
                      Ros2VehicleManager.cpp
                      Ros2VehicleSubscriber.cpp
  )
  list(APPEND HEADERS Ros2.h
                      Ros2Node.h
                      Ros2OrientationSubscription.h
                      Ros2VehicleManager.h
                      Ros2VehicleSubscriber.h
  )

  core_add_library(smarthome_ros2)

  target_link_libraries(${CORE_LIBRARY} PUBLIC
    rclcpp::rclcpp
    ${geometry_msgs_TARGETS}
    ${sensor_msgs_TARGETS}
  )
else()
  if (NOT ENABLE_STATIC_LIBS)
    core_add_library(smarthome_ros2)
  endif()
endif()
