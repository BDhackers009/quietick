#pragma once

// Decides whether an ACPI thermal-zone reading is trustworthy enough to show.
//
// Windows exposes firmware thermal zones through PDH, not the CPU's own sensor.
// Some machines report a real zone; others return a constant placeholder such
// as 30 C. Each zone is tracked separately:
//   * obviously impossible values are rejected immediately (Unknown);
//   * a zone that never moves by even 0.25 C across a 60 s window that includes
//     at least 10 s of real CPU load (>= 60%) is marked Suspect and shown as a
//     dash;
//   * a new value at least 1 C away from the suspect baseline, held for two
//     samples, proves the zone is live and recovers it;
//   * once a zone has moved plausibly it stays trusted (proven) and is not
//     re-suspended just because it later holds steady;
//   * a gap over 15 s (sleep, clock jump) restarts the observation window.

#include <algorithm>
#include <cmath>
#include <string>
#include <utility>
#include <vector>

namespace thermal {

enum class Status { Valid, Unknown, Suspect };

enum class Reason {
  None,
  NoReadings,
  InvalidReading,
  NonFinite,
  Sentinel,
  OutOfRange,
  StaticUnderLoad,
};

struct ZoneInput {
  std::wstring name;
  double kelvin = 0.0;
  bool valid = false;
};

struct ZoneReport {
  std::wstring name;
  float celsius = -1.0f;  // only meaningful when status == Valid
  Status status = Status::Unknown;
  Reason reason = Reason::NoReadings;
  int samples = 0;
  double spanSec = 0.0;
  double busySec = 0.0;
  float minC = 0.0f;
  float maxC = 0.0f;
};

struct Decision {
  Status status = Status::Unknown;
  Reason reason = Reason::NoReadings;
  float celsius = -1.0f;  // negative means show a dash
  std::wstring zone;
  std::vector<ZoneReport> zones;
};

inline constexpr double kMinCelsius = 0.5;
inline constexpr double kMaxCelsius = 125.0;
inline constexpr double kSentinelZeroC = 0.05;
inline constexpr double kWindowSec = 60.0;
inline constexpr float kBusyCpuPct = 60.0f;
inline constexpr double kBusyNeededSec = 10.0;
inline constexpr double kFlatEpsilonC = 0.05;
inline constexpr double kPlausibleMoveC = 0.25;
inline constexpr double kRecoverDeltaC = 1.0;
inline constexpr int kRecoverSamples = 2;
inline constexpr double kGapResetSec = 15.0;

inline const wchar_t* ReasonText(Reason r) {
  switch (r) {
    case Reason::None: return L"valid";
    case Reason::NoReadings: return L"no readings";
    case Reason::InvalidReading: return L"invalid reading";
    case Reason::NonFinite: return L"non-finite";
    case Reason::Sentinel: return L"sentinel";
    case Reason::OutOfRange: return L"out-of-range";
    case Reason::StaticUnderLoad: return L"static-under-load";
  }
  return L"unknown";
}

class Classifier {
 public:
  void Reset() { zones_.clear(); }

  Decision Update(double nowSec, float cpuPct, const std::vector<ZoneInput>& inputs) {
    Decision out;
    if (!std::isfinite(nowSec)) nowSec = 0.0;
    if (!std::isfinite(cpuPct)) cpuPct = 0.0f;
    cpuPct = std::clamp(cpuPct, 0.0f, 100.0f);

    bool anySuspect = false;
    bool hasValid = false;
    float bestValid = -1.0f;
    std::wstring bestName;
    Reason anyUnknown = Reason::NoReadings;
    auto noteUnknown = [&](Reason r) {
      if (anyUnknown == Reason::NoReadings) anyUnknown = r;
    };

    for (const ZoneInput& in : inputs) {
      ZoneReport rep;
      rep.name = in.name;

      Status status = Status::Unknown;
      Reason reason = Reason::None;
      double celsius = 0.0;
      if (!in.valid) {
        reason = Reason::InvalidReading;
      } else if (!std::isfinite(in.kelvin)) {
        reason = Reason::NonFinite;
      } else {
        celsius = in.kelvin - 273.15;
        if (in.kelvin <= 0.0 || std::fabs(celsius) <= kSentinelZeroC)
          reason = Reason::Sentinel;
        else if (celsius < kMinCelsius || celsius > kMaxCelsius)
          reason = Reason::OutOfRange;
      }

      if (reason != Reason::None) {
        rep.status = Status::Unknown;
        rep.reason = reason;
        noteUnknown(reason);
        out.zones.push_back(std::move(rep));
        continue;
      }

      ZoneState& z = FindOrCreate(in.name, nowSec, celsius, cpuPct);
      double dt = nowSec - z.lastSeen;
      if (!(dt > 0.0) || dt > kGapResetSec) {
        // A new state, a suspend/resume gap or a clock jump starts a fresh
        // observation window. Trust already earned or suspicion already set is
        // kept; only the evidence window restarts.
        z.windowStart = nowSec;
        z.minC = celsius;
        z.maxC = celsius;
        z.samples = 0;
        z.busySec = 0.0;
        z.recoverCount = 0;
        dt = 0.0;
      } else if (z.lastCpu >= kBusyCpuPct) {
        z.busySec += dt;
      }
      z.lastSeen = nowSec;
      z.lastCpu = cpuPct;
      z.lastC = celsius;
      ++z.samples;
      z.minC = std::min(z.minC, celsius);
      z.maxC = std::max(z.maxC, celsius);

      if (z.suspect) {
        if (std::fabs(celsius - z.suspectBaselineC) >= kRecoverDeltaC) {
          ++z.recoverCount;
          if (z.recoverCount >= kRecoverSamples) {
            z.suspect = false;
            z.proven = true;
            z.windowStart = nowSec;
            z.minC = celsius;
            z.maxC = celsius;
            z.busySec = 0.0;
            z.samples = 1;
            z.recoverCount = 0;
            status = Status::Valid;
          } else {
            status = Status::Suspect;
            reason = Reason::StaticUnderLoad;
          }
        } else {
          z.recoverCount = 0;
          status = Status::Suspect;
          reason = Reason::StaticUnderLoad;
        }
      } else if (!z.proven) {
        if (z.maxC - z.minC >= kPlausibleMoveC) {
          z.proven = true;
          status = Status::Valid;
        } else if (nowSec - z.windowStart >= kWindowSec && z.busySec >= kBusyNeededSec) {
          z.suspect = true;
          z.suspectBaselineC = celsius;
          z.recoverCount = 0;
          status = Status::Suspect;
          reason = Reason::StaticUnderLoad;
        } else {
          status = Status::Valid;
        }
      } else {
        status = Status::Valid;
      }

      rep.status = status;
      rep.reason = reason;
      rep.celsius = status == Status::Valid ? (float)celsius : -1.0f;
      rep.samples = z.samples;
      rep.spanSec = std::max(0.0, nowSec - z.windowStart);
      rep.busySec = z.busySec;
      rep.minC = (float)z.minC;
      rep.maxC = (float)z.maxC;

      if (status == Status::Valid) {
        if (!hasValid || celsius > bestValid) {
          hasValid = true;
          bestValid = (float)celsius;
          bestName = in.name;
        }
      } else if (status == Status::Suspect) {
        anySuspect = true;
      }
      out.zones.push_back(std::move(rep));
    }

    if (hasValid) {
      out.status = Status::Valid;
      out.reason = Reason::None;
      out.celsius = bestValid;
      out.zone = bestName;
    } else if (anySuspect) {
      out.status = Status::Suspect;
      out.reason = Reason::StaticUnderLoad;
    } else if (inputs.empty()) {
      out.status = Status::Unknown;
      out.reason = Reason::NoReadings;
    } else {
      out.status = Status::Unknown;
      out.reason = anyUnknown == Reason::NoReadings ? Reason::InvalidReading : anyUnknown;
    }
    return out;
  }

 private:
  struct ZoneState {
    std::wstring name;
    double lastSeen = 0.0;
    double windowStart = 0.0;
    double lastC = 0.0;
    double minC = 0.0;
    double maxC = 0.0;
    double busySec = 0.0;
    float lastCpu = 0.0f;
    int samples = 0;
    bool proven = false;
    bool suspect = false;
    double suspectBaselineC = 0.0;
    int recoverCount = 0;
  };

  ZoneState& FindOrCreate(const std::wstring& name, double nowSec, double celsius, float cpuPct) {
    for (ZoneState& z : zones_)
      if (z.name == name) return z;
    ZoneState z;
    z.name = name;
    z.lastSeen = nowSec;
    z.windowStart = nowSec;
    z.lastC = celsius;
    z.minC = celsius;
    z.maxC = celsius;
    z.lastCpu = cpuPct;
    zones_.push_back(std::move(z));
    return zones_.back();
  }

  std::vector<ZoneState> zones_;
};

}  // namespace thermal
