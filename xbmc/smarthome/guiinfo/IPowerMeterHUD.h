/*
 *  Copyright (C) 2026 Team Kodi
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */

#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <optional>
#include <string>

namespace KODI::SMART_HOME
{
constexpr double CURRENT_SHARE_ZERO_AMPS = 0.125;
constexpr double CURRENT_SHARE_FULL_AMPS = 0.375;

inline double CalculateCurrentShare(double currentThis, double currentOther)
{
  currentThis = std::abs(currentThis);
  currentOther = std::abs(currentOther);
  const double total = currentThis + currentOther;
  if (total <= CURRENT_SHARE_ZERO_AMPS)
    return 50.0;

  const double rawShare = std::clamp(100.0 * currentThis / total, 0.0, 100.0);
  if (total >= CURRENT_SHARE_FULL_AMPS)
    return rawShare;

  const double blend =
      (total - CURRENT_SHARE_ZERO_AMPS) / (CURRENT_SHARE_FULL_AMPS - CURRENT_SHARE_ZERO_AMPS);
  return std::clamp(50.0 + blend * (rawShare - 50.0), 0.0, 100.0);
}

struct PowerMeterReading
{
  double voltage{0.0};
  double current{0.0};
  double power{0.0};
  // Source startup and scan identities, followed by the source time in ns
  std::uint64_t epoch{0};
  std::uint64_t scan{0};
  std::int64_t stampNs{0};

  bool SameScan(const PowerMeterReading& other) const
  {
    return epoch != 0 && scan != 0 && stampNs > 0 && epoch == other.epoch && scan == other.scan &&
           stampNs == other.stampNs;
  }
};

struct PowerMeterReadings
{
  std::optional<PowerMeterReading> latest;
  std::optional<PowerMeterReading> previous;

  void Update(std::optional<PowerMeterReading> reading)
  {
    // The two topics arrive separately. Bridge only the next scan in this epoch.
    previous.reset();
    if (reading && latest && reading->epoch == latest->epoch && reading->scan == latest->scan + 1 &&
        reading->stampNs > latest->stampNs)
      previous = latest;
    latest = reading;
  }

  std::optional<double> CurrentShare(const PowerMeterReadings& other) const
  {
    if (!latest || !other.latest)
      return std::nullopt;
    if (latest->SameScan(*other.latest))
      return CalculateCurrentShare(latest->current, other.latest->current);
    if (previous && previous->SameScan(*other.latest))
      return CalculateCurrentShare(previous->current, other.latest->current);
    if (other.previous && latest->SameScan(*other.previous))
      return CalculateCurrentShare(latest->current, other.previous->current);
    return std::nullopt;
  }
};

class IPowerMeterHUD
{
public:
  virtual ~IPowerMeterHUD() = default;
  virtual std::optional<PowerMeterReading> PowerMeter(const std::string& systemName,
                                                      const std::string& powerMeterName) = 0;
  virtual std::optional<double> CurrentShare(const std::string& systemName,
                                             const std::string& powerMeterName,
                                             const std::string& otherPowerMeterName) = 0;
};
} // namespace KODI::SMART_HOME
