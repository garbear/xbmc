set(SOURCES TestImageSubscriptionKey.cpp
            TestSmartHomeJoystick.cpp
            TestVehicleLabel.cpp
)

if(ROS2_FOUND)
  list(APPEND SOURCES TestRos2ControllerImu.cpp
                      TestRos2Observation.cpp
                      TestRos2PeripheralBattery.cpp
                      TestRos2PeripheralSubscriber.cpp
                      TestRos2PoseSubscription.cpp
                      TestRos2PropertyManager.cpp
                      TestRos2SystemHealthManager.cpp
                      TestRos2VehicleSubscriber.cpp)
endif()

core_add_test_library(smarthome_test)

if(ROS2_FOUND AND TARGET smarthome_test)
  target_link_libraries(smarthome_test PRIVATE smarthome_ros2)
endif()
