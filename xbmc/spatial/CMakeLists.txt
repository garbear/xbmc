set(SOURCES ImuAttitudeEstimator.cpp
            Pose.cpp)

set(HEADERS ImuAttitudeEstimator.h
            ImuSample.h
            Pose.h
            SampleStamp.h)

core_add_library(spatial)
