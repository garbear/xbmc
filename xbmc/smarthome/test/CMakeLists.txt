if(ROS2_FOUND)
  set(SOURCES TestRos2PropertyManager.cpp)

  core_add_test_library(smarthome_test)

  if(TARGET smarthome_test)
    target_link_libraries(smarthome_test PRIVATE smarthome_ros2)
  endif()
endif()
