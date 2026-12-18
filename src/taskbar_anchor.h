#pragma once

#include <algorithm>
#include <cmath>
#include <cwchar>
#include <optional>
#include <utility>
#include <vector>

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
  // Taskbar items (Start, Search, running/pinned buttons) the widget must not
  // cover when it can fit in free space elsewhere on the bar.
  std::vector<Box> busy;
};

struct Result {
  int x = 0;
  int y = 0;
  int h = 0;
  int offsetY = 0;
  bool widgetRightOfTray = false;
  bool feedFallback = false;
  bool collisionAvoided = false;
  // The boundary the gap was measured from: a feed's near edge when one is
  // used, otherwise the tray's edge. Drag inversion must use the same edge.
  int gapEdge = 0;
};

enum class Reason { None, NoAnchor };

struct Outcome {
  std::optional<Result> result;
  Reason reason = Reason::None;
};

// Offset is how far the widget has been dragged from the tray, toward the
// middle of the bar. The old drag clamp allowed crossing the whole bar. Stale
// offsets no longer strand the widget on a button: Compute relocates it to the
// nearest free slot.
constexpr int kMaxOffsetDip = 4000;
constexpr int kEdgeMarginPx = 2;
constexpr int kButtonGapPx = 4;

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

inline int ChooseFreeX(const Input& in, int desired, int lo, int hi, int widgetTop,
                       int widgetBottom, bool preferLarger, bool& avoided) {
  avoided = false;
  if (hi < lo) return desired;
  std::vector<std::pair<int, int>> blocked;
  auto add = [&](const Box& b) {
    if (b.right <= b.left || b.bottom <= b.top) return;
    // System tray contents live under the tray anchor and are not barriers.
    if (b.left >= in.tray.left && b.right <= in.tray.right) return;
    if (b.bottom <= widgetTop || b.top >= widgetBottom) return;
    // A gap of kButtonGapPx keeps the widget clear of the item's edge.
    int l = b.left - kButtonGapPx - in.widgetW + 1;
    int r = b.right + kButtonGapPx - 1;
    l = std::max(l, lo);
    r = std::min(r, hi);
    if (l <= r) blocked.emplace_back(l, r);
  };
  for (const Box& b : in.busy) add(b);
  const int feedCount = std::min(2, std::max(0, in.feedsCount));
  for (int i = 0; i < feedCount; ++i) add(in.feeds[i]);
  if (blocked.empty()) {
    const int x = std::clamp(desired, lo, hi);
    avoided = x != desired;
    return x;
  }
  std::sort(blocked.begin(), blocked.end());
  std::vector<std::pair<int, int>> merged;
  for (const auto& b : blocked) {
    if (merged.empty() || b.first > merged.back().second + 1)
      merged.push_back(b);
    else
      merged.back().second = std::max(merged.back().second, b.second);
  }
  bool found = false;
  int best = desired;
  int bestDist = 0x7fffffff;
  auto consider = [&](int a, int b) {
    if (b < a) return;
    const int x = std::clamp(desired, a, b);
    const int dist = std::abs(x - desired);
    if (!found || dist < bestDist ||
        (dist == bestDist && (preferLarger ? x > best : x < best))) {
      found = true;
      best = x;
      bestDist = dist;
    }
  };
  int cursor = lo;
  for (const auto& b : merged) {
    if (b.first > cursor) consider(cursor, b.first - 1);
    cursor = std::max(cursor, b.second + 1);
    if (cursor > hi) break;
  }
  if (cursor <= hi) consider(cursor, hi);
  if (!found) return desired;
  avoided = best != desired;
  return best;
}

inline Outcome Compute(const Input& in) {
  if (!in.hasTray) return {std::nullopt, Reason::NoAnchor};
  if (in.tray.right <= in.tray.left || in.tray.bottom <= in.tray.top)
    return {std::nullopt, Reason::NoAnchor};
  if (in.tray.left < in.bar.left || in.tray.right > in.bar.right ||
      in.tray.top < in.bar.top || in.tray.bottom > in.bar.bottom)
    return {std::nullopt, Reason::NoAnchor};

  const int barH = in.bar.bottom - in.bar.top;
  const int gapPx = std::max(0, in.gapPx);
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
    int gapEdge = r.widgetRightOfTray ? in.tray.right : in.tray.left;
    if (!r.widgetRightOfTray) {
      for (int i = 0; i < count; ++i)
        if (in.feeds[i].left <= in.tray.left &&
            (chosen < 0 || in.feeds[i].left > in.feeds[chosen].left))
          chosen = i;
      if (chosen >= 0) {
        const int candidate = in.feeds[chosen].left - gapPx - in.widgetW;
        if (candidate >= minX && candidate <= maxX) {
          x = candidate;
          gapEdge = in.feeds[chosen].left;
        } else {
          feedFallback = true;
        }
      }
    } else {
      for (int i = 0; i < count; ++i)
        if (in.feeds[i].right >= in.tray.right &&
            (chosen < 0 || in.feeds[i].right < in.feeds[chosen].right))
          chosen = i;
      if (chosen >= 0) {
        const int candidate = in.feeds[chosen].right + gapPx;
        if (candidate >= minX && candidate <= maxX) {
          x = candidate;
          gapEdge = in.feeds[chosen].right;
        } else {
          feedFallback = true;
        }
      }
    }
    r.feedFallback = feedFallback;
    r.gapEdge = gapEdge;
    const int widgetY = in.bar.top + (barH - h) / 2;
    // Keep the widget in the free space on its side of the tray. A stale or
    // monitor-dependent offset can otherwise land it over Start, Search or the
    // task buttons; snap to the nearest gap that fits the whole widget.
    int lo = minX;
    int hi = maxX;
    if (!r.widgetRightOfTray)
      hi = std::min(hi, in.tray.left - in.widgetW);
    else
      lo = std::max(lo, in.tray.right);
    bool avoided = false;
    x = ChooseFreeX(in, x, lo, hi, widgetY, widgetY + h, !r.widgetRightOfTray, avoided);
    r.collisionAvoided = avoided;
    r.x = x;
    r.y = widgetY;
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

// Inverse of the gap formula: the persisted offset that places the widget at
// widgetX relative to gapEdge (the active feed edge or the tray edge). Used
// while dragging once placement can snap around task buttons.
inline int OffsetFromX(int widgetX, int gapEdge, int widgetW, float scale,
                       bool widgetRightOfTray, int baseGapDip) {
  if (!(scale > 0.0f)) scale = 1.0f;
  const int gapPx =
      widgetRightOfTray ? widgetX - gapEdge : gapEdge - widgetX - widgetW;
  const int gapDip = (int)std::lround(gapPx / scale);
  return std::clamp(gapDip - baseGapDip, 0, kMaxOffsetDip);
}

}  // namespace anchor
