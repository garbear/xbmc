set(SOURCES ControllerMotionBuffer.cpp
            MotionCalibration.cpp
)

set(HEADERS ControllerMotionBuffer.h
            MotionCalibration.h
            MotionSample.h
            MotionState.h
)

core_add_library(input_spatial)
