set(SOURCES ImuAttitudeEstimator.cpp
            StationaryImuCalibration.cpp)

set(HEADERS ImuAttitudeEstimator.h
            ImuSample.h
            StationaryImuCalibration.h)

core_add_library(spatial_imu)
