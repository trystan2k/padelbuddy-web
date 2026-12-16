#include <algorithm>
#include <cmath>
#include <vector>

#include "design_tokens.gen.h"
#include "ui/components/components.h"

namespace padel::ui {

namespace {

using theme::color;

struct Pt {
  double x;
  double y;
};

// Icon geometry lives on a 24-unit grid centred on (0, 0); `scale` = px / 24.
struct Pen {
  lv_obj_t* parent;
  std::uint32_t ink;
  int cx;
  int cy;
  double scale;
  int width;

  int px(double v) const { return static_cast<int>(std::lround(v * scale)); }

  void line(const std::vector<Pt>& pts) const {
    int minX = 1 << 20, minY = 1 << 20, maxX = -(1 << 20), maxY = -(1 << 20);
    std::vector<lv_point_precise_t> points;
    for (const Pt& p : pts) {
      const int x = cx + px(p.x);
      const int y = cy + px(p.y);
      minX = std::min(minX, x);
      minY = std::min(minY, y);
      maxX = std::max(maxX, x);
      maxY = std::max(maxY, y);
      points.push_back({static_cast<lv_value_precise_t>(x), static_cast<lv_value_precise_t>(y)});
    }
    lv_obj_t* obj = lv_line_create(parent);
    lv_obj_remove_flag(obj, static_cast<lv_obj_flag_t>(LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE));
    // Absolute points: the line object spans the whole screen area it draws in.
    lv_obj_set_pos(obj, 0, 0);
    lv_obj_set_size(obj, 410, 502);
    lv_obj_set_style_line_width(obj, width, 0);
    lv_obj_set_style_line_color(obj, color(ink), 0);
    lv_obj_set_style_line_rounded(obj, true, 0);
    auto* stored = new std::vector<lv_point_precise_t>(std::move(points));
    lv_line_set_points(obj, stored->data(), static_cast<std::uint32_t>(stored->size()));
    lv_obj_add_event_cb(
        obj, [](lv_event_t* e) { delete static_cast<std::vector<lv_point_precise_t>*>(lv_event_get_user_data(e)); },
        LV_EVENT_DELETE, stored);
  }

  static void arcPoints(std::vector<Pt>& pts, double ccx, double ccy, double r, double fromDeg, double toDeg) {
    const int steps = 14;
    for (int i = 0; i <= steps; ++i) {
      const double a = (fromDeg + (toDeg - fromDeg) * i / steps) * M_PI / 180.0;
      pts.push_back({ccx + r * std::cos(a), ccy + r * std::sin(a)});
    }
  }

  void arc(double ccx, double ccy, double r, double fromDeg, double toDeg) const {
    std::vector<Pt> pts;
    arcPoints(pts, ccx, ccy, r, fromDeg, toDeg);
    line(pts);
  }

  void outline(double ox, double oy, double w, double h, double radius) const {
    const int rw = std::max(px(w), 2);
    const int rh = std::max(px(h), 2);
    lv_obj_t* o = box(parent, {cx + px(ox) - rw / 2, cy + px(oy) - rh / 2, rw, rh}, 0, px(radius), width, ink);
    lv_obj_set_style_bg_opa(o, LV_OPA_TRANSP, 0);
  }

  void dot(double ox, double oy) const { line({{ox - 0.2, oy}, {ox + 0.2, oy}}); }

  void disc(double ox, double oy, double d) const {
    const int rd = std::max(px(d), 2);
    box(parent, {cx + px(ox) - rd / 2, cy + px(oy) - rd / 2, rd, rd}, ink, rd / 2);
  }
};

}  // namespace

lv_obj_t* drawIcon(lv_obj_t* parent, Icon icon, std::uint32_t ink, int px, int cx, int cy) {
  // Glyphs fill about 3/4 of the grid; small icons are drawn a little larger so they read.
  const double k = px / 24.0 * (px <= 22 ? 1.3 : 1.0);
  Pen p{parent, ink, cx, cy, k, std::max(2, static_cast<int>(std::lround(tokens::kIconStroke * px / 24.0)))};
  switch (icon) {
    case Icon::Check:
      p.line({{-7, 0}, {-2, 5}, {7, -5}});
      break;
    case Icon::Close:
      p.line({{-6, -6}, {6, 6}});
      p.line({{-6, 6}, {6, -6}});
      break;
    case Icon::Timer:
      p.outline(0, 0, 18, 18, 9);
      p.line({{0, -5}, {0, 0}, {3.5, 3.5}});
      break;
    case Icon::Chip:
      p.outline(0, 0, 13, 13, 2);
      p.outline(0, 0, 5.5, 5.5, 1);
      for (double s : {-3.5, 3.5}) {
        p.line({{s, -6.5}, {s, -10}});
        p.line({{s, 6.5}, {s, 10}});
        p.line({{-6.5, s}, {-10, s}});
        p.line({{6.5, s}, {10, s}});
      }
      break;
    case Icon::Bluetooth:
      p.line({{-5, -4.5}, {5, 4.5}, {0, 9}, {0, -9}, {5, -4.5}, {-5, 4.5}});
      break;
    case Icon::Keyboard:
      p.outline(0, 0, 21, 13, 2);
      for (double x : {-5.0, 0.0, 5.0}) p.dot(x, -2);
      p.line({{-5, 2.5}, {5, 2.5}});
      break;
    case Icon::NoLink:
      p.arc(0, 4, 8.5, 225, 315);
      p.arc(0, 4, 4.5, 225, 315);
      p.dot(0, 6.5);
      p.line({{-8, -9}, {9, 8}});
      break;
    case Icon::Product:
      p.outline(0, -4.5, 14, 14, 7);
      for (double x : {-2.0, 2.0}) {
        p.dot(x, -6.5);
        p.dot(x, -2.5);
      }
      p.line({{0, 2.5}, {0, 9}});
      p.line({{-4, 9.5}, {4, 9.5}});
      break;
    case Icon::Upload:
      p.line({{0, 5}, {0, -5}});
      p.line({{-4, -1}, {0, -5}, {4, -1}});
      break;
    case Icon::Dim: {  // crescent moon: the outer arc, then the inner arc back between the horns
      std::vector<Pt> moon;
      Pen::arcPoints(moon, 0, 0, 7, 50, 310);
      Pen::arcPoints(moon, 9, 0, 7, 230, 130);
      p.line(moon);
      break;
    }
    case Icon::Settings:
      p.line({{-6, -3}, {6, -3}});
      p.line({{3, -5}, {3, -1}});
      p.line({{-6, 3}, {6, 3}});
      p.line({{-3, 1}, {-3, 5}});
      break;
    case Icon::Lock:
      p.outline(0, 2, 11, 8, 1.5);
      p.arc(0, -1.5, 3.2, 180, 360);
      break;
    case Icon::Alert:
      p.line({{0, -8}, {8, 6}, {-8, 6}, {0, -8}});
      p.line({{0, -2}, {0, 2}});
      p.dot(0, 4);
      break;
    case Icon::Back:
      p.line({{3, -6}, {-3, 0}, {3, 6}});
      break;
    case Icon::Chevron:
      p.line({{-2.5, -5}, {2.5, 0}, {-2.5, 5}});
      break;
    case Icon::Link:
      p.outline(-3.5, 0, 10, 6.5, 3.2);
      p.outline(3.5, 0, 10, 6.5, 3.2);
      p.line({{-1.5, 0}, {1.5, 0}});
      break;
    case Icon::Sync:
      p.arc(0, 0, 7, 200, 340);
      p.line({{4.5, -7}, {7, -4}, {3.5, -3.2}});
      p.arc(0, 0, 7, 20, 160);
      p.line({{-4.5, 7}, {-7, 4}, {-3.5, 3.2}});
      break;
    case Icon::Globe:
      p.outline(0, 0, 18, 18, 9);
      p.outline(0, 0, 8, 18, 4);
      p.line({{-9, 0}, {9, 0}});
      break;
    case Icon::Sun:
      p.outline(0, 0, 8, 8, 4);
      for (int i = 0; i < 8; ++i) {
        const double a = i * M_PI / 4;
        p.line({{6.2 * std::cos(a), 6.2 * std::sin(a)}, {9 * std::cos(a), 9 * std::sin(a)}});
      }
      break;
    case Icon::Clock:
      p.outline(0, 0, 18, 18, 9);
      p.line({{0, -5}, {0, 0}, {4, 3}});
      break;
    case Icon::Vibrate:
      p.outline(0, 0, 7, 13, 1.5);
      p.line({{-6, -4}, {-6, 4}});
      p.line({{6, -4}, {6, 4}});
      p.line({{-9, -2.5}, {-9, 2.5}});
      p.line({{9, -2.5}, {9, 2.5}});
      break;
    case Icon::Info:
      p.outline(0, 0, 18, 18, 9);
      p.dot(0, -4);
      p.line({{0, -1}, {0, 5}});
      break;
    case Icon::RadioOff:
      p.outline(0, 0, 20, 20, 10);
      break;
    case Icon::RadioOn:
      p.outline(0, 0, 20, 20, 10);
      p.disc(0, 0, 10);
      break;
    case Icon::Spinner:
    case Icon::None:
      break;
  }
  return parent;
}

}  // namespace padel::ui
