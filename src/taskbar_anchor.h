#pragma once

#include <algorithm>
#include <cmath>
#include <cwchar>
#include <optional>

namespace anchor {

struct Box {
  int left = 0;
  int top = 0;
  int right = 0;
  int bottom = 0;
};

struct Input {
  Box bar{};
  Box tray{};
  bool hasTray = false;
  Box feeds[2]{};
  int feedsCount = 0;
  bool horizontal = true;
  int widgetW = 0;
  int contentH = 0;
  int insetPx = 0;
  int gapPx = 0;
  bool borderless = false;
};

struct Result {
  int x = 0;
  int y = 0;
  int h = 0;
  int offsetY = 0;
  bool widgetRightOfTray = false;
  bool feedFallback = false;
};

enum class Reason { None, NoAnchor };

struct Outcome {
  std::optional<Result> result;
  Reason reason = Reason::None;
};

// Offset is a small nudge away from the tray, not a free position on the bar.
// A stale or corrupt persisted value (seen at ~1000) can otherwise strand the
// widget over Start/Search or against the far edge on a larger monitor.
constexpr int kMaxOffsetDip = 200;
constexpr int kEdgeMarginPx = 2;

// Shell-owned surfaces that can sit over the taskbar during Start, Search and
// flyouts, plus TabTip's touch handwriting canvas. None is a fullscreen app:
// treating one as a cover would hide the widget until it is dismissed. Shared
// by the foreground and z-order cover checks so the two cannot drift apart.
inline bool IsShellSurface(const wchar_t* cls) {
  if (!cls) return false;
  static const wchar_t* kExact[] = {
      L"Progman", L"WorkerW", L"Shell_TrayWnd", L"Shell_SecondaryTrayWnd",
      L"ForegroundStaging", L"XamlExplorerHostIslandWindow",
      L"TopLevelWindowForOverflowXamlIsland", L"Wnd_StartFeed",
      L"Windows.UI.Core.CoreWindow", L"ShellUXFrameWindowClass"};
  for (const wchar_t* shell : kExact)
    if (std::wcscmp(cls, shell) == 0) return true;
  // These shell classes append an instance GUID. The handwriting canvas is
  // the common stuck-fullscreen false positive; match its prefix so any
  // suffix is covered.
  if (!std::wcsncmp(cls, L"ShellHandwritingCanvas", 22)) return true;
  if (!std::wcsncmp(cls, L"DesktopFlyoutHostClass.", 23)) return true;
  return false;
}

inline Outcome Compute(const Input& in) {
  if (!in.hasTray) return {std::nullopt, Reason::NoAnchor};
  if (in.tray.right <= in.tray.left || in.tray.bottom <= in.tray.top)
    return {std::nullopt, Reason::NoAnchor};
  if (in.tray.left < in.bar.left || in.tray.right > in.bar.right ||
      in.tray.top < in.bar.top || in.tray.bottom > in.bar.bottom)
    return {std::nullopt, Reason::NoAnchor};

  const int barH = in.bar.bottom - in.bar.top;
  // Cap the effective gap at roughly one widget width. Offset is a nudge from
  // the tray; without this, an oversized value drags the widget into the
  // search area or clamps it to the far edge of a large external monitor.
  const int gapPx = std::clamp(in.gapPx, 0, std::max(in.widgetW, 64));
  // Reserve kEdgeMarginPx at the top and bottom to match the y clamp below,
  // so the widget fits even the compact 30 px taskbar instead of overflowing.
  const int maxH = std::max(0, barH - 2 * kEdgeMarginPx);
  int h = std::min(in.contentH, maxH);
  if (in.borderless) {
    const int full = barH - in.insetPx;
    if (full > h) h = full;  // grow toward the bar edges
    if (h > maxH) h = maxH;  // but never overflow the bar
  }
  const int offsetY = in.borderless ? std::max(0, (h - in.contentH) / 2) : 0;

  Result r;
  r.h = h;
  r.offsetY = offsetY;

  const int minX = in.bar.left + 4;
  const int maxX = in.bar.right - in.widgetW - 4;
  const int minY = in.bar.top + kEdgeMarginPx;
  const int maxY = in.bar.bottom - h - kEdgeMarginPx;

  if (in.horizontal) {
    // The tray hugs the nearer end of the bar. An exact tie uses the high-end
    // convention, so the result is deterministic without the RTL style bit.
    const long long barMid2 = (long long)in.bar.left + in.bar.right;
    const long long trayMid2 = (long long)in.tray.left + in.tray.right;
    r.widgetRightOfTray = trayMid2 < barMid2;
    int x = r.widgetRightOfTray ? in.tray.right + gapPx
                                : in.tray.left - gapPx - in.widgetW;

    const int count = std::min(2, std::max(0, in.feedsCount));
    int chosen = -1;
    bool feedFallback = false;
    if (!r.widgetRightOfTray) {
      for (int i = 0; i < count; ++i)
        if (in.feeds[i].left <= in.tray.left &&
            (chosen < 0 || in.feeds[i].left > in.feeds[chosen].left))
          chosen = i;
      if (chosen >= 0) {
        const int candidate = in.feeds[chosen].left - gapPx - in.widgetW;
        if (candidate >= minX && candidate <= maxX)
          x = candidate;
        else
          feedFallback = true;
      }
    } else {
      for (int i = 0; i < count; ++i)
        if (in.feeds[i].right >= in.tray.right &&
            (chosen < 0 || in.feeds[i].right < in.feeds[chosen].right))
          chosen = i;
      if (chosen >= 0) {
        const int candidate = in.feeds[chosen].right + gapPx;
        if (candidate >= minX && candidate <= maxX)
          x = candidate;
        else
          feedFallback = true;
      }
    }
    r.feedFallback = feedFallback;
    r.x = x;
    r.y = in.bar.top + (barH - h) / 2;
  } else {
    // Vertical taskbars are not supported; this is the old arithmetic, not a real layout.
    r.y = in.tray.bottom + gapPx;
    r.x = in.bar.left + (in.bar.right - in.bar.left - in.widgetW) / 2;
  }

  // The max clamp wins when the widget is wider than the bar, on purpose.
  if (r.x < minX) r.x = minX;
  if (r.x > maxX) r.x = maxX;
  if (r.y < minY) r.y = minY;
  if (r.y > maxY) r.y = maxY;
  return {r, Reason::None};
}

inline int DragGap(int startOffsetDip, int startCursorX, int cursorX, float scale,
                   bool widgetRightOfTray) {
  if (!(scale > 0.0f)) scale = 1.0f;
  const int delta = widgetRightOfTray ? cursorX - startCursorX : startCursorX - cursorX;
  const int offset = startOffsetDip + (int)std::lround(delta / scale);
  return std::clamp(offset, 0, kMaxOffsetDip);
}

}  // namespace anchor
