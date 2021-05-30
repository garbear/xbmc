set(SOURCES GUICameraConfig.cpp
            GUICameraControl.cpp
            GUIOrientedImage.cpp
            ImuImageAnimation.cpp
)

set(HEADERS GUICameraConfig.h
            GUICameraControl.h
            GUIOrientedImage.h
            IImuOrientation.h
            ImuImageAnimation.h
            ImuImageTransform.h
)

core_add_library(smarthome_guicontrols)
