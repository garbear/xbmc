set(SOURCES SmartHomeGuiInfo.cpp
            SmartHomeProperty.cpp
            VehicleLabel.cpp
)

set(HEADERS IPropertyHUD.h
            IVehicleHUD.h
            SmartHomeGuiInfo.h
            SmartHomeProperty.h
            VehicleLabel.h
)

core_add_library(smarthome_guiinfo)
