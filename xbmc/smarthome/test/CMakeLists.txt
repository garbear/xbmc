set(SOURCES TestVehicleLabel.cpp)

if(ROS2_FOUND)
  list(APPEND SOURCES TestRos2Observation.cpp
                      TestRos2PropertyManager.cpp
                      TestRos2VehicleSubscriber.cpp)
endif()

core_add_test_library(smarthome_test)

if(ROS2_FOUND AND TARGET smarthome_test)
  target_link_libraries(smarthome_test PRIVATE smarthome_ros2)
endif()
