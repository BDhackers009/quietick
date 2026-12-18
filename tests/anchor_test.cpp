// Pins the taskbar placement arithmetic without Windows or Direct2D.

#include "../src/taskbar_anchor.h"
#include <cstdio>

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

anchor::Input Make(anchor::Box bar, anchor::Box tray, bool horizontal, int widgetW,
                   int contentH, int gapPx, bool borderless = false, int insetPx = 0) {
  anchor::Input in;
  in.bar = bar;
  in.tray = tray;
  in.hasTray = true;
  in.horizontal = horizontal;
  in.widgetW = widgetW;
  in.contentH = contentH;
  in.gapPx = gapPx;
  in.borderless = borderless;
  in.insetPx = insetPx;
  return in;
}

void Expect(const char* name, const anchor::Input& in, int x, int y, int h, int offsetY,
            bool right = false) {
  const anchor::Outcome out = anchor::Compute(in);
  if (!out.result) {
    Check(false, name);
    return;
  }
  const anchor::Result& r = *out.result;
  Check(r.x == x && r.y == y && r.h == h && r.offsetY == offsetY &&
            r.widgetRightOfTray == right,
        name);
}

void ExpectNoAnchor(const char* name, const anchor::Input& in) {
  const anchor::Outcome out = anchor::Compute(in);
  Check(!out.result && out.reason == anchor::Reason::NoAnchor, name);
}

void ExpectFeedFallback(const char* name, const anchor::Input& in, bool expected) {
  const anchor::Outcome out = anchor::Compute(in);
  Check(out.result && out.result->feedFallback == expected, name);
}

}  // namespace

int main() {
  using anchor::Box;

  Expect("LTR horizontal", Make(Box{0, 0, 1920, 48}, Box{1800, 0, 1920, 48}, true, 228, 32, 6),
         1566, 8, 32, 0);
  Expect("RTL horizontal", Make(Box{0, 0, 1920, 48}, Box{0, 0, 120, 48}, true, 228, 32, 6), 126,
         8, 32, 0, true);
  Expect("mirror invariant LTR",
         Make(Box{0, 0, 1000, 48}, Box{800, 0, 1000, 48}, true, 100, 32, 6), 694, 8, 32, 0);
  Expect("mirror invariant RTL",
         Make(Box{0, 0, 1000, 48}, Box{0, 0, 200, 48}, true, 100, 32, 6), 206, 8, 32, 0, true);
  Expect("tray exactly at bar centre",
         Make(Box{0, 0, 1000, 48}, Box{400, 0, 600, 48}, true, 100, 32, 6), 294, 8, 32, 0);
  Expect("tray before centre", Make(Box{0, 0, 1000, 48}, Box{300, 0, 499, 48}, true, 100, 32, 6),
         505, 8, 32, 0, true);
  Expect("tray after centre", Make(Box{0, 0, 1000, 48}, Box{501, 0, 700, 48}, true, 100, 32, 6),
         395, 8, 32, 0);
  Expect("top-docked bar",
         Make(Box{0, -48, 1920, 0}, Box{1800, -48, 1920, 0}, true, 228, 32, 6), 1566, -40, 32, 0);
  Expect("negative-origin bar",
         Make(Box{-1920, 0, 0, 48}, Box{-120, 0, 0, 48}, true, 228, 32, 6), -354, 8, 32, 0);

  // A compact 30 px bar must contain the widget, not push it above the bar.
  Expect("compact 30 px bar fits",
         Make(Box{0, 0, 1920, 30}, Box{1800, 0, 1920, 30}, true, 228, 32, 6), 1566, 2, 26, 0);
  Expect("compact 30 px bar borderless fits",
         Make(Box{0, 0, 1920, 30}, Box{1800, 0, 1920, 30}, true, 228, 32, 6, true, 2), 1566, 2,
         26, 0);

  // Max wins when the widget is wider than the bar.
  Expect("widget wider than bar",
         Make(Box{0, 0, 200, 48}, Box{100, 0, 200, 48}, true, 300, 32, 6), -104, 8, 32, 0);
  Expect("widget exactly fits",
         Make(Box{0, 0, 200, 48}, Box{100, 0, 200, 48}, true, 192, 32, 0), 4, 8, 32, 0);

  Expect("borderless", Make(Box{0, 0, 1920, 48}, Box{1800, 0, 1920, 48}, true, 228, 32, 6, true, 8),
         1566, 4, 40, 4);
  Expect("120 dpi values",
         Make(Box{0, 0, 2400, 60}, Box{2250, 0, 2400, 60}, true, 285, 40, 8), 1957, 10, 40, 0);
  Expect("144 dpi values",
         Make(Box{0, 0, 2880, 72}, Box{2700, 0, 2880, 72}, true, 342, 48, 9), 2349, 12, 48, 0);
  Expect("192 dpi values",
         Make(Box{0, 0, 3840, 96}, Box{3600, 0, 3840, 96}, true, 456, 64, 12), 3132, 16, 64, 0);

  Expect("gap 0", Make(Box{0, 0, 1920, 48}, Box{1800, 0, 1920, 48}, true, 228, 32, 0), 1572, 8,
         32, 0);
  Expect("gap 40", Make(Box{0, 0, 1920, 48}, Box{1800, 0, 1920, 48}, true, 228, 32, 40), 1532, 8,
         32, 0);
  Expect("oversized gap lands at far edge",
         Make(Box{0, 0, 1920, 48}, Box{1800, 0, 1920, 48}, true, 228, 32, 4000), 4, 8, 32, 0);
  Expect("oversized gap borderless lands at far edge",
         Make(Box{0, 0, 1920, 48}, Box{1800, 0, 1920, 48}, true, 228, 32, 4000, true, 8), 4, 4,
         40, 4);
  // The user's persisted Offset=1006 scaled to 125% lands in free space left
  // of the centered buttons; it is no longer capped toward the tray.
  Expect("offset 1006 at 125% keeps free-slot position",
         Make(Box{0, 0, 2400, 60}, Box{2250, 0, 2400, 60}, true, 285, 40, 1262), 703, 10, 40, 0);

  {
    // Live host layout at 125%: Start/Search/task buttons span 500-1419 px on
    // a 1920 px bar, tray starts at 1516, widget 241 px.
    anchor::Input base =
        Make(Box{0, 1140, 1920, 1200}, Box{1516, 1140, 1920, 1200}, true, 241, 40, 5);
    base.busy.push_back({500, 1140, 1419, 1200});
    anchor::Input off0 = base;
    off0.gapPx = 5;  // Offset 0 at 125%: (4 + 0) * 1.25 -> 5
    Expect("crowded bar default snaps left of buttons", off0, 255, 1150, 40, 0);
    anchor::Outcome o0 = anchor::Compute(off0);
    Check(o0.result && o0.result->collisionAvoided, "crowded bar default flagged collision");
    anchor::Input off200 = base;
    off200.gapPx = 255;  // Offset 200 at 125%: (4 + 200) * 1.25 -> 255
    Expect("crowded bar offset 200 still avoids buttons", off200, 255, 1150, 40, 0);
    anchor::Input off1006 = base;
    off1006.gapPx = 1263;  // Offset 1006 at 125%
    Expect("crowded bar offset 1006 sits in far-left free space", off1006, 12, 1150, 40, 0);
    anchor::Outcome o1006 = anchor::Compute(off1006);
    Check(o1006.result && !o1006.result->collisionAvoided,
          "offset 1006 free slot is not a collision");
    anchor::Input noBusy = base;
    noBusy.busy.clear();
    noBusy.gapPx = 5;
    Expect("without busies default stays beside tray", noBusy, 1270, 1150, 40, 0);
    // Mirror of the live host layout: tray at the left, buttons to its right.
    anchor::Input rtl = Make(Box{0, 1140, 1920, 1200}, Box{0, 1140, 404, 1200}, true,
                             241, 40, 5);
    rtl.busy.push_back({501, 1140, 1420, 1200});
    Expect("crowded RTL bar snaps right of buttons", rtl, 1424, 1150, 40, 0, true);
    anchor::Outcome rtlOut = anchor::Compute(rtl);
    Check(rtlOut.result && rtlOut.result->collisionAvoided,
          "crowded RTL bar flagged collision");
  }

  {
    // Big external monitor: an old 1006 offset would land over the search
    // pill (x = 1034-1227 on a 2560 px bar). It must snap to a free gap.
    anchor::Input in = Make(Box{0, 0, 2560, 48}, Box{2237, 0, 2560, 48}, true, 193, 32, 1010);
    in.busy.push_back({890, 0, 1900, 48});
    const anchor::Outcome out = anchor::Compute(in);
    Check(out.result != std::nullopt, "big monitor has placement");
    if (out.result) {
      const anchor::Result& r = *out.result;
      const int right = r.x + in.widgetW;
      bool overlaps = false;
      for (const anchor::Box& b : in.busy)
        if (r.x < b.right && right > b.left) overlaps = true;
      Check(r.collisionAvoided && !overlaps, "big monitor snapping avoids busy buttons");
      Check(r.x == 693, "big monitor snaps to nearest free gap left of group");
    }
  }

  {
    // A free gap between two button groups is used before crossing buttons.
    anchor::Input in = Make(Box{0, 0, 1000, 48}, Box{900, 0, 1000, 48}, true, 100, 32, 6);
    in.busy.push_back({0, 0, 300, 48});
    in.busy.push_back({500, 0, 700, 48});
    // Desired x = 900 - 6 - 100 = 794, overlaps the 500-700 group (forbidden
    // 397-703). Free range [704, 896] is nearest; x=794 is already inside it.
    Expect("free gap right of last group kept", in, 794, 8, 32, 0);
    in.gapPx = 300;  // desired x = 500, inside the 500-700 group (blocked 397-703)
    Expect("snap into middle free gap when desired collides", in, 396, 8, 32, 0);
    in.gapPx = 150;  // desired x = 650, nearer the right free gap [704, 800]
    Expect("snap into right free gap when desired collides", in, 704, 8, 32, 0);
    in.gapPx = 600;  // desired x = 200, inside 0-300 group (blocked 4-303)
    Expect("snap into left free gap when desired collides", in, 304, 8, 32, 0);
  }

  Expect("negative gap clamped",
         Make(Box{0, 0, 1920, 48}, Box{1800, 0, 1920, 48}, true, 228, 32, -100), 1572, 8, 32, 0);

  {
    anchor::Input noTray =
        Make(Box{0, 0, 1920, 48}, Box{1800, 0, 1920, 48}, true, 228, 32, 6);
    noTray.hasTray = false;
    ExpectNoAnchor("no tray", noTray);
    ExpectNoAnchor("zero-width tray",
                   Make(Box{0, 0, 1920, 48}, Box{1800, 0, 1800, 48}, true, 228, 32, 6));
    ExpectNoAnchor("zero-height tray",
                   Make(Box{0, 0, 1920, 48}, Box{1800, 0, 1920, 0}, true, 228, 32, 6));
    ExpectNoAnchor("tray outside bar",
                   Make(Box{0, 0, 1000, 48}, Box{900, 0, 1100, 48}, true, 228, 32, 6));
    Expect("tray wider than half accepted",
           Make(Box{0, 0, 1000, 48}, Box{0, 0, 700, 48}, true, 100, 32, 6), 706, 8, 32, 0,
           true);
  }

  {
    anchor::Input in =
        Make(Box{0, 0, 1000, 48}, Box{800, 0, 1000, 48}, true, 100, 32, 6);
    in.feeds[0] = Box{600, 0, 800, 48};
    in.feedsCount = 1;
    Expect("feeds LTR", in, 494, 8, 32, 0);
    ExpectFeedFallback("feeds LTR not fallback", in, false);
    in.feeds[1] = Box{700, 0, 800, 48};
    in.feedsCount = 2;
    // The 594 candidate overlaps feed[0] (600-800); snap left of both feeds.
    Expect("feeds LTR inboard", in, 496, 8, 32, 0);
    in.feeds[0] = Box{0, 0, 40, 48};
    in.feeds[1] = Box{};
    in.feedsCount = 1;
    Expect("feeds LTR fallback", in, 694, 8, 32, 0);
    ExpectFeedFallback("feeds LTR fallback flagged", in, true);
  }
  {
    anchor::Input in =
        Make(Box{0, 0, 1000, 48}, Box{0, 0, 200, 48}, true, 100, 32, 6);
    in.feeds[0] = Box{200, 0, 400, 48};
    in.feedsCount = 1;
    Expect("feeds RTL", in, 406, 8, 32, 0, true);
    ExpectFeedFallback("feeds RTL not fallback", in, false);
    in.feeds[1] = Box{200, 0, 300, 48};
    in.feedsCount = 2;
    // The overlapping feeds occupy 200-400; the nearest free slot is at 404.
    Expect("feeds RTL inboard", in, 404, 8, 32, 0, true);
    in.feeds[0] = Box{960, 0, 1000, 48};
    in.feeds[1] = Box{};
    in.feedsCount = 1;
    Expect("feeds RTL fallback", in, 206, 8, 32, 0, true);
    ExpectFeedFallback("feeds RTL fallback flagged", in, true);
  }

  Expect("vertical preserved",
         Make(Box{0, 0, 48, 1000}, Box{0, 900, 48, 1000}, false, 40, 32, 6), 4, 966, 32, 0);
  Expect("vertical borderless preserved",
         Make(Box{0, 0, 48, 1000}, Box{0, 900, 48, 1000}, false, 40, 32, 6, true, 8), 4, 6, 992,
         480);

  // Offset is the persisted inverse of the tray gap, derived from the placed x
  // so dragging stays smooth when collision snapping holds at a button edge.
  Check(anchor::OffsetFromX(12, 1516, 241, 1.25f, false, 4) == 1006,
        "offset inverse reproduces persisted 1006 at 125%");
  Check(anchor::OffsetFromX(255, 1516, 241, 1.25f, false, 4) == 812,
        "offset inverse for crowded bar snap edge");
  Check(anchor::OffsetFromX(126, 120, 228, 1.0f, true, 4) == 2,
        "offset inverse RTL right of tray");
  Check(anchor::OffsetFromX(1560, 1516, 241, 1.0f, false, 4) == 0,
        "offset inverse clamps at zero near tray");
  Check(anchor::OffsetFromX(-4000, 1516, 241, 1.0f, false, 4) == anchor::kMaxOffsetDip,
        "offset inverse clamps at max offset");
  const int dragBack = anchor::OffsetFromX(255, 1516, 241, 1.25f, false, 4);
  Expect("drag offset reproduces snapped x",
         Make(Box{0, 1140, 1920, 1200}, Box{1516, 1140, 1920, 1200}, true, 241, 40,
              (int)std::lround((4 + dragBack) * 1.25f)),
         255, 1150, 40, 0);
  const int dragRtl = anchor::OffsetFromX(126, 120, 228, 1.0f, true, 4);
  Expect("drag RTL offset reproduces x",
         Make(Box{0, 0, 1920, 48}, Box{0, 0, 120, 48}, true, 228, 32, 4 + dragRtl), 126, 8, 32,
         0, true);

  {
    // Iteration checks: signed coordinates, multi-box gaps and exact clearances.
    anchor::Input top = Make(Box{0, -48, 1200, 0}, Box{1000, -48, 1200, 0}, true, 100, 32, 300);
    top.busy.push_back({250, -48, 750, 0});
    // Desired 600 overlaps 250-750; the right gap next to the tray is the
    // nearest one, not the left gap at the far edge.
    Expect("top-docked busy box snaps into gap beside tray", top, 754, -40, 32, 0);

    anchor::Input neg = Make(Box{-1000, 0, 0, 48}, Box{-200, 0, 0, 48}, true, 100, 32, 500);
    neg.busy.push_back({-800, 0, -500, 48});
    // Desired -800 overlaps; -904 is nearer than -496.
    Expect("negative-origin busy box avoided", neg, -904, 8, 32, 0);

    anchor::Input exact = Make(Box{0, 0, 1000, 48}, Box{900, 0, 1000, 48}, true, 100, 32, 6);
    exact.busy.push_back({0, 0, 300, 48});
    exact.busy.push_back({500, 0, 700, 48});
    Expect("exact four-pixel gap on both sides", exact, 794, 8, 32, 0);
    exact.gapPx = 150;  // desired 650, nearer the right boundary at 704
    Expect("tie-free nearest gap right", exact, 704, 8, 32, 0);
    exact.gapPx = 180;  // desired 620: distance to 396 is 224, to 704 is 84
    Expect("right gap still nearer at 620", exact, 704, 8, 32, 0);
    exact.gapPx = 314;  // desired 486: blocked 397-703; 396 is closer than 704
    Expect("left boundary wins near midpoint", exact, 396, 8, 32, 0);

    anchor::Input ignored = Make(Box{0, 0, 1000, 48}, Box{900, 0, 1000, 48}, true, 100, 32, 6);
    ignored.busy.push_back({});  // zero area
    ignored.busy.push_back({0, 200, 800, 248});  // other row
    Expect("zero-area and other-row boxes ignored", ignored, 794, 8, 32, 0);
    ignored.gapPx = 600;  // desired 200, inside the 0-300 group
    ignored.busy.push_back({0, 0, 300, 48});
    ignored.busy.push_back({500, 0, 700, 48});
    Expect("other-row box cannot affect horizontal placement", ignored, 304, 8, 32, 0);

    anchor::Input wide = Make(Box{0, 0, 1000, 48}, Box{900, 0, 1000, 48}, true, 100, 32, 6);
    wide.busy.push_back({300, 0, 700, 48});
    wide.busy.push_back({350, 0, 650, 48});  // nested box
    wide.gapPx = 200;  // desired 600 inside the nested pair, nearest boundary 704
    Expect("nested busy boxes merge", wide, 704, 8, 32, 0);

    // A Windows 10 weather feed is the gap anchor. Dragging must round-trip
    // through the same anchor, not measure the gap to the tray instead.
    anchor::Input feed = Make(Box{0, 0, 1000, 48}, Box{800, 0, 1000, 48}, true, 100, 32, 6);
    feed.feeds[0] = Box{600, 0, 800, 48};
    feed.feedsCount = 1;
    Expect("feed anchor initial", feed, 494, 8, 32, 0);
    const int feedEdge = anchor::Compute(feed).result->gapEdge;
    Check(feedEdge == 600, "feed placement reports the feed edge as gap anchor");
    const int feedOffset = anchor::OffsetFromX(494, feedEdge, 100, 1.0f, false, 4);
    anchor::Input feedDragged = feed;
    feedDragged.gapPx = 4 + feedOffset;
    Expect("feed drag round-trip stays at same x", feedDragged, 494, 8, 32, 0);

    // Mirror the same situation for a right-to-left bar.
    anchor::Input feedRtl = Make(Box{0, 0, 1000, 48}, Box{0, 0, 200, 48}, true, 100, 32, 6);
    feedRtl.feeds[0] = Box{200, 0, 400, 48};
    feedRtl.feedsCount = 1;
    Expect("feed RTL anchor initial", feedRtl, 406, 8, 32, 0, true);
    const int feedRtlEdge = anchor::Compute(feedRtl).result->gapEdge;
    Check(feedRtlEdge == 400, "feed RTL placement reports the feed edge as gap anchor");
    const int feedRtlOffset = anchor::OffsetFromX(406, feedRtlEdge, 100, 1.0f, true, 4);
    anchor::Input feedRtlDragged = feedRtl;
    feedRtlDragged.gapPx = 4 + feedRtlOffset;
    Expect("feed RTL drag round-trip stays at same x", feedRtlDragged, 406, 8, 32, 0, true);

    // A feed whose candidate falls outside the bar falls back to the tray
    // anchor, so the drag inversion must measure from the tray edge again.
    anchor::Input feedFallback = Make(Box{0, 0, 1000, 48}, Box{800, 0, 1000, 48}, true, 100, 32, 6);
    feedFallback.feeds[0] = Box{0, 0, 40, 48};
    feedFallback.feedsCount = 1;
    const anchor::Outcome fallbackOut = anchor::Compute(feedFallback);
    Check(fallbackOut.result && fallbackOut.result->feedFallback,
          "feed fallback flagged for drag edge check");
    if (fallbackOut.result) {
      Check(fallbackOut.result->gapEdge == 800, "feed fallback reports tray edge as gap anchor");
      const int fallbackOffset =
          anchor::OffsetFromX(694, fallbackOut.result->gapEdge, 100, 1.0f, false, 4);
      anchor::Input fallbackDragged = feedFallback;
      fallbackDragged.gapPx = 4 + fallbackOffset;
      Expect("feed fallback drag round-trip stays at tray-anchored x", fallbackDragged, 694, 8, 32,
             0);
    }
  }

  {
    // Offset round-trip must keep an unobstructed dragged position within
    // one physical pixel at every supported scale, or dragging would drift.
    const float scales[] = {1.0f, 1.25f, 1.5f, 1.75f, 2.0f};
    bool withinOne = true;
    int worst = 0;
    for (float scale : scales) {
      const int barW = (int)std::lround(1920 * scale);
      const int trayW = (int)std::lround(160 * scale);
      const int widgetW = (int)std::lround(193 * scale);
      const int contentH = (int)std::lround(32 * scale);
      for (int target = 20; target <= barW - trayW - widgetW - 20; target += 7) {
        const int off = anchor::OffsetFromX(target, barW - trayW, widgetW, scale, false, 4);
        const int recomputedGap = (int)std::lround((4 + off) * scale);
        const int x = barW - trayW - recomputedGap - widgetW;
        const int diff = std::abs(x - target);
        worst = std::max(worst, diff);
        if (diff > 1) withinOne = false;
      }
    }
    Check(withinOne, "offset round-trip stays within one pixel at every scale");
    if (!withinOne) std::printf("  worst offset drift: %d px\n", worst);
  }

  // The shell-surface predicate is shared by both cover checks. The real
  // handwriting canvas appends a GUID to the class name; exact shell classes
  // must not become prefix matches, and normal apps must not be skipped.
  Check(anchor::IsShellSurface(L"ShellHandwritingCanvas_8C5F4F1E-2C3B-4A6D-9E8F-0A1B2C3D4E5F"),
        "handwriting canvas with GUID is a shell surface");
  Check(anchor::IsShellSurface(L"ShellHandwritingCanvas"), "bare handwriting canvas is a shell surface");
  Check(anchor::IsShellSurface(L"DesktopFlyoutHostClass.ABC123"), "flyout host is a shell surface");
  Check(anchor::IsShellSurface(L"Shell_TrayWnd"), "tray is a shell surface");
  Check(anchor::IsShellSurface(L"Windows.UI.Core.CoreWindow"), "core window is a shell surface");
  Check(anchor::IsShellSurface(L"ShellUXFrameWindowClass"),
        "search host frame is a shell surface");
  Check(!anchor::IsShellSurface(L"Chrome_WidgetWin_1"), "normal app is not a shell surface");
  Check(!anchor::IsShellSurface(L"MyShellHandwritingCanvasWindow"),
        "handwriting class must be a prefix, not a substring");
  Check(!anchor::IsShellSurface(L"Shell_TrayWnd2"), "exact classes are not prefix matches");
  Check(!anchor::IsShellSurface(L""), "empty class is not a shell surface");
  Check(!anchor::IsShellSurface(nullptr), "null class is not a shell surface");

  std::printf("anchor tests: %d checks, %d failures\n", g_checks, g_failures);
  return g_failures == 0 ? 0 : 1;
}
