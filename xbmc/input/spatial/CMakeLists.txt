set(SOURCES ControllerMotionBuffer.cpp
            ControllerPose.cpp
            MotionCalibration.cpp
)

set(HEADERS ControllerMotionBuffer.h
            ControllerPose.h
            IControllerMotionObserver.h
            MotionCalibration.h
            MotionSample.h
            MotionState.h
)

core_add_library(input_spatial)
