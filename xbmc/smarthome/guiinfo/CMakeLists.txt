set(SOURCES SmartHomeGuiInfo.cpp
            SmartHomeProperty.cpp
            VehicleLabel.cpp
)

set(HEADERS IPowerMeterHUD.h
            IPropertyHUD.h
            ISystemHealthHUD.h
            IVehicleHUD.h
            SmartHomeGuiInfo.h
            SmartHomeProperty.h
            VehicleLabel.h
)

core_add_library(smarthome_guiinfo)
