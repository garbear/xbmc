set(SOURCES Attitude.cpp
            Pose.cpp
            SampleStamp.cpp)

set(HEADERS Attitude.h
            Gravity.h
            IPoseSource.h
            Pose.h
            SampleStamp.h)

core_add_library(spatial)
