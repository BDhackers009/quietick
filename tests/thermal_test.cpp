// Synthetic traces for the ACPI thermal-zone trust classifier.
#include "../src/thermal_classifier.h"
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

namespace {

int g_checks = 0;
int g_failures = 0;

void Check(bool ok, const char* what) {
  ++g_checks;
  if (!ok) {
    ++g_failures;
    std::printf("FAIL: %s\n", what);
  }
}

bool Near(float a, float b, float tol = 0.05f) { return std::fabs(a - b) <= tol; }

thermal::ZoneInput Zone(const wchar_t* name, double celsius, bool valid = true) {
  thermal::ZoneInput z;
  z.name = name;
  z.kelvin = celsius + 273.15;
  z.valid = valid;
  return z;
}

thermal::Decision One(thermal::Classifier& c, double t, float cpu, double celsius) {
  return c.Update(t, cpu, {Zone(L"\\_TZ.TZ00", celsius)});
}

}  // namespace

int main() {
  using thermal::Decision;
  using thermal::Reason;
  using thermal::Status;

  {
    thermal::Classifier c;
    Decision d;
    for (int i = 0; i <= 120; ++i) d = One(c, i, 10.0f, 30.0);
    Check(d.status == Status::Valid && Near(d.celsius, 30.0f),
          "static zone at idle stays valid, idle alone is not proof");
  }

  {
    // The reported lab placeholder: 303.15 K (30 C) never moves even though
    // the CPU is loaded past 60% for the whole window.
    thermal::Classifier c;
    Decision d;
    bool suspected = false;
    for (int i = 0; i <= 70; ++i) {
      d = One(c, i, 80.0f, 30.0);
      if (d.status == Status::Suspect && d.reason == Reason::StaticUnderLoad) {
        suspected = true;
        Check(i >= 60, "static zone is not suspended before the 60 s window");
        Check(d.celsius < 0.0f, "suspect zone reports no temperature");
        break;
      }
    }
    Check(suspected, "static zone under sustained CPU load becomes suspect");
    Check(!d.zones.empty() && d.zones[0].status == Status::Suspect,
          "suspect decision carries the zone report");
    Check(d.zones[0].busySec >= thermal::kBusyNeededSec, "suspect zone logged busy time");
  }

  {
    // A short busy pulse below the threshold must not label a zone suspect.
    thermal::Classifier c;
    Decision d;
    for (int i = 0; i <= 70; ++i) d = One(c, i, i < 8 ? 80.0f : 10.0f, 30.0);
    Check(d.status == Status::Valid, "sub-threshold busy time is not enough to suspect");
  }

  {
    thermal::Classifier c;
    Check(c.Update(0, 10, {}).reason == Reason::NoReadings, "empty input is no readings");
    Check(c.Update(0, 10, {Zone(L"bad", 0, false)}).reason == Reason::InvalidReading,
          "invalid PDH instance is rejected");
    const double nan = std::nan("");
    thermal::ZoneInput n;
    n.name = L"nan";
    n.kelvin = nan;
    n.valid = true;
    Check(c.Update(1, 10, {n}).reason == Reason::NonFinite, "NaN reading is rejected");
    thermal::ZoneInput inf;
    inf.name = L"inf";
    inf.kelvin = INFINITY;
    inf.valid = true;
    Check(c.Update(2, 10, {inf}).reason == Reason::NonFinite, "infinite reading is rejected");
    Check(c.Update(3, 10, {Zone(L"zero", 0.0)}).reason == Reason::Sentinel,
          "0 C sentinel is rejected");
    Check(c.Update(4, 10, {Zone(L"cold", 0.4)}).reason == Reason::OutOfRange,
          "below the plausible range is rejected");
    Check(c.Update(5, 10, {Zone(L"hot", 130.0)}).reason == Reason::OutOfRange,
          "above the plausible range is rejected");
    Check(c.Update(6, 10, {Zone(L"edge", 0.5)}).status == Status::Valid,
          "0.5 C lower boundary is accepted");
  }

  {
    // Normal sensor warming from 36.85 C to 50 C over two minutes.
    thermal::Classifier c;
    Decision d;
    bool everBad = false;
    for (int i = 0; i <= 140; ++i) {
      const double temp = 36.85 + std::min(i, 132) * 0.1;
      d = One(c, i, i > 10 && i < 100 ? 85.0f : 10.0f, temp);
      if (d.status != Status::Valid) everBad = true;
    }
    Check(!everBad, "slow real rise stays valid throughout");
    Check(Near(d.celsius, 50.05f, 0.11f), "slow real rise reports warmest current value");
  }

  {
    // Quantised real sensor steps (1 C resolution) prove movement, and once
    // proven a long steady hold under load is not treated as a placeholder.
    thermal::Classifier c;
    const double trace[] = {45, 45, 46, 46, 47, 48, 47, 46, 45, 45};
    Decision d;
    bool everBad = false;
    for (int i = 0; i < 10; ++i) {
      d = One(c, i, 80.0f, trace[i]);
      if (d.status != Status::Valid) everBad = true;
    }
    for (int i = 10; i < 100; ++i) {
      d = One(c, i, 80.0f, 45.0);
      if (d.status != Status::Valid) everBad = true;
    }
    Check(!everBad && d.status == Status::Valid,
          "quantised sensor that moved stays trusted through a steady hold");
  }

  {
    // A lone 0.1 C jitter is noise, not proof of a live sensor.
    thermal::Classifier c;
    Decision d;
    for (int i = 0; i <= 70; ++i) d = One(c, i, 80.0f, (i % 2) ? 30.1 : 30.0);
    Check(d.status == Status::Suspect, "0.1 C jitter does not prove a zone live");
  }

  {
    // Suspect recovery needs a plausible move held for two samples.
    thermal::Classifier c;
    Decision d;
    for (int i = 0; i <= 60; ++i) d = One(c, i, 80.0f, 30.0);
    Check(d.status == Status::Suspect, "setup: zone becomes suspect");
    d = One(c, 61, 80.0f, 31.5);
    Check(d.status == Status::Suspect, "one high sample does not recover a suspect zone");
    d = One(c, 62, 80.0f, 30.0);
    Check(d.status == Status::Suspect && d.zones[0].reason == Reason::StaticUnderLoad,
          "return to baseline resets recovery hysteresis");
    d = One(c, 63, 80.0f, 31.2);
    Check(d.status == Status::Suspect, "first moved sample still suspect");
    d = One(c, 64, 80.0f, 31.4);
    Check(d.status == Status::Valid && Near(d.celsius, 31.4f),
          "two consecutive moved samples recover the zone");
    for (int i = 65; i <= 150; ++i) d = One(c, i, 80.0f, 31.4);
    Check(d.status == Status::Valid, "recovered zone is proven and not re-suspended");
  }

  {
    // Multiple zones: the warmest trusted zone wins; a suspect warm zone is
    // skipped when another zone is proven.
    thermal::Classifier c;
    Decision d;
    for (int i = 0; i <= 10; ++i) {
      d = c.Update(i, 80.0f, {Zone(L"static", 50.0), Zone(L"moving", 40.0 + i * 0.5)});
    }
    for (int i = 11; i <= 70; ++i) {
      d = c.Update(i, 80.0f, {Zone(L"static", 50.0), Zone(L"moving", 45.0)});
    }
    Check(d.status == Status::Valid && Near(d.celsius, 45.0f) && d.zone == L"moving",
          "suspect hot zone is skipped in favor of a trusted cooler zone");
    Check(d.zones.size() == 2 && d.zones[0].status == Status::Suspect,
          "per-zone report marks the static hot zone suspect");

    thermal::Classifier allStatic;
    Decision sd;
    for (int i = 0; i <= 65; ++i) {
      sd = allStatic.Update(i, 80.0f, {Zone(L"a", 30.0), Zone(L"b", 31.0)});
    }
    Check(sd.status == Status::Suspect && sd.celsius < 0.0f,
          "all-static zones produce a suspect dash");
  }

  {
    // A disappearing zone stops contributing; returning after a long gap
    // keeps suspicion and restarts the observation window.
    thermal::Classifier c;
    Decision d;
    for (int i = 0; i <= 60; ++i) d = One(c, i, 80.0f, 30.0);
    Check(d.status == Status::Suspect, "setup: suspect before disappearing");
    d = c.Update(61, 10.0f, {});
    Check(d.status == Status::Unknown && d.reason == Reason::NoReadings,
          "disappearing zone reports unknown");
    d = One(c, 90, 10.0f, 30.0);  // 30 s gap, above kGapResetSec
    Check(d.status == Status::Suspect && d.zones[0].spanSec < 0.001 && d.zones[0].busySec == 0.0,
          "returning suspect zone keeps suspicion and restarts window");
    d = One(c, 91, 80.0f, 31.5);
    Check(d.status == Status::Suspect, "recovery needs two fresh samples after gap");
    d = One(c, 92, 80.0f, 31.5);
    Check(d.status == Status::Valid, "recovered after gap with two moved samples");
  }

  {
    // A long gap resets accumulated busy time so pre-sleep load cannot combine
    // with post-resume load to label a zone.
    thermal::Classifier c;
    Decision d;
    for (int i = 0; i < 10; ++i) d = One(c, i, 80.0f, 30.0);  // ~9 s busy
    for (int i = 30; i <= 90; ++i) {
      const float cpu = i < 86 ? 10.0f : 80.0f;  // ~5 s busy after gap
      d = One(c, i, cpu, 30.0);
    }
    Check(d.status == Status::Valid, "busy accumulation resets across a long gap");
  }

  {
    // Clock moving backwards restarts the window instead of accumulating.
    thermal::Classifier c;
    Decision d = One(c, 100.0, 80.0f, 30.0);
    for (int i = 0; i <= 30; ++i) d = One(c, i, 80.0f, 30.0);
    Check(d.status == Status::Valid && d.zones[0].spanSec <= 30.1,
          "backward clock jump restarts observation");
  }

  {
    // Non-finite timestamps/CPU do not crash or poison the decision.
    thermal::Classifier c;
    const double nan = std::nan("");
    Decision d = c.Update(nan, -50.0f, {Zone(L"z", 35.0)});
    Check(d.status == Status::Valid, "non-finite timestamp and negative CPU normalize");
  }

  std::printf("thermal tests: %d checks, %d failures\n", g_checks, g_failures);
  return g_failures == 0 ? 0 : 1;
}
