/*
 *  Copyright (C) 2020 Team Kodi
 *  This file is part of Kodi - https://kodi.tv
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 *  See LICENSES/README.md for more information.
 */

#include "input/spatial/MotionSample.h"
#include "peripherals/PeripheralTypes.h"
#include "threads/CriticalSection.h"

#include <map>
#include <vector>

#import <Foundation/Foundation.h>

enum class GCCONTROLLER_TYPE;
@class CBPeripheralBusGCControllerManager;
@class GCController;

namespace PERIPHERALS
{
class CPeripheralBus;
}

using GCControllerMotionSamples = std::map<uint64_t, std::vector<KODI::JOYSTICK::MotionSample>>;

@interface Input_GCController : NSObject

- (instancetype)initWithName:(CBPeripheralBusGCControllerManager*)callbackManager;
- (PERIPHERALS::PeripheralScanResults)GetGCDevices;
- (void)observeMotion:(GCController*)controller source:(uint64_t)source;
- (GCControllerMotionSamples)TakeMotionSamples;
- (void)stop;
- (PERIPHERALS::PeripheralBattery)GetBattery:(int)deviceID;
- (bool)UpdateBatteries:(const PERIPHERALS::CPeripheralBus&)bus;
- (GCController*)controllerForDevice:(int)deviceID;
- (GCCONTROLLER_TYPE)GetGCControllerType:(int)deviceID;
- (int)checkOptionalButtons:(int)deviceID;

@end
