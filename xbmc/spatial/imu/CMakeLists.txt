set(SOURCES ImuAttitudeEstimator.cpp
            ImuAttitudeTracker.cpp
            StationaryImuCalibration.cpp)

set(HEADERS ImuAttitudeEstimator.h
            ImuAttitudeTracker.h
            ImuCalibration.h
            ImuSample.h
            StationaryImuCalibration.h)

core_add_library(spatial_imu)
