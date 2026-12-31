#include <pebble.h>

// Starry — port of the Fitbit "Starry" clockface (itself a re-creation of the
// original Pebble Starry). Time digits are constellation glyphs from the
// Milky Way font; battery is a moon phase, activity goal is a planet + orbit.

// ---------------------------------------------------------------------------
// Layout (per size class)
// ---------------------------------------------------------------------------
#if PBL_DISPLAY_HEIGHT == 228
#define DIGIT_W 68
#define DIGIT_H 84
#define H1_X 4
#define HH_Y 10
#define M2_RIGHT 196
#define MM_Y 126
#define MOON_X 162
#define MOON_Y 48
#define MOON_R 19
#define PLANET_X 38
#define PLANET_Y 160
#define PLANET_R 13
#define ORBIT_R 21
#define ORBIT_STROKE 3
#elif PBL_DISPLAY_HEIGHT == 260
// Gabbro (260x260 round): same glyph size as emery, centered and spread out
// to use the full circular display while keeping every element inside the rim.
#define DIGIT_W 68
#define DIGIT_H 84
#define H1_X 38
#define HH_Y 38
#define M2_RIGHT 220
#define MM_Y 142
#define MOON_X 208
#define MOON_Y 60
#define MOON_R 19
#define PLANET_X 50
#define PLANET_Y 190
#define PLANET_R 13
#define ORBIT_R 21
#define ORBIT_STROKE 3
#else
#define DIGIT_W 48
#define DIGIT_H 59
#define H1_X 2
#define HH_Y 6
#define M2_RIGHT 142
#define MM_Y 100
#define MOON_X 114
#define MOON_Y 36
#define MOON_R 14
#define PLANET_X 28
#define PLANET_Y 116
#define PLANET_R 9
#define ORBIT_R 15
#define ORBIT_STROKE 2
#endif

// ---------------------------------------------------------------------------
// Settings
// ---------------------------------------------------------------------------
enum ActivityMetric {
  ACT_DISABLED = 0,
  ACT_STEPS,
  ACT_CALORIES,
  ACT_DISTANCE,
  ACT_ACTIVE_MIN,
  ACT_COUNT,
};

// Persist keys (stable, do not renumber)
enum {
  PK_STAR_COLOR = 1,     // int, 0xRRGGBB
  PK_VACUUM_COLOR = 2,   // int, 0xRRGGBB
  PK_SHOW_BATTERY = 3,   // bool
  PK_SHOW_ACTIVITY = 4,  // int, ActivityMetric
  PK_GOAL_STEPS = 5,
  PK_GOAL_CALORIES = 6,
  PK_GOAL_DISTANCE = 7,
  PK_GOAL_ACTIVE_MIN = 8,
};

static int s_star_hex = 0xFFFFFF;
static int s_vacuum_hex = 0x000000;
static bool s_show_battery = true;
static int s_activity = ACT_DISABLED;
static int s_goal[ACT_COUNT];  // indexed by ActivityMetric, 0 = automatic

static GColor s_star_color;
static GColor s_vacuum_color;

static Window *s_window;
static Layer *s_starfield_layer;
static Layer *s_digits_layer;
static Layer *s_battery_layer;
static GBitmap *s_bg_bitmap;
static GBitmap *s_digit_bitmaps[10];
static char s_digits[4] = {'0', '0', '0', '0'};

static uint8_t s_bg_levels[4];  // original 0..3 gray level of each palette entry
static uint8_t s_bg_palette_size;

#if defined(PBL_HEALTH)
static Layer *s_activity_layer;
static int32_t s_activity_angle;  // cached sweep angle, TRIG_MAX_ANGLE scale
#endif

// ---------------------------------------------------------------------------
// Colors
// ---------------------------------------------------------------------------
#if defined(PBL_BW)
static GColor bw_from_hex(int hex) {
  int luminance = ((hex >> 16 & 0xFF) + (hex >> 8 & 0xFF) + (hex & 0xFF)) / 3;
  return luminance >= 128 ? GColorWhite : GColorBlack;
}
#endif

static void update_colors(void) {
#if defined(PBL_COLOR)
  s_star_color = GColorFromHEX(s_star_hex);
  s_vacuum_color = GColorFromHEX(s_vacuum_hex);
#else
  s_star_color = bw_from_hex(s_star_hex);
  s_vacuum_color = bw_from_hex(s_vacuum_hex);
#endif
}

#if defined(PBL_COLOR)
// level 0..3 -> blend of vacuum..star in 2-bit-per-channel space
static GColor blend_star_vacuum(uint8_t num, uint8_t den) {
  GColor c;
  c.a = 3;
  c.r = s_vacuum_color.r + ((s_star_color.r - s_vacuum_color.r) * num + den / 2) / den;
  c.g = s_vacuum_color.g + ((s_star_color.g - s_vacuum_color.g) * num + den / 2) / den;
  c.b = s_vacuum_color.b + ((s_star_color.b - s_vacuum_color.b) * num + den / 2) / den;
  return c;
}

#endif

static void tint_background(void) {
  if (s_bg_palette_size == 0) {
    return;  // non-palettized bitmap; drawn as-is
  }
  GColor *palette = gbitmap_get_palette(s_bg_bitmap);
  for (int i = 0; i < s_bg_palette_size; i++) {
#if defined(PBL_COLOR)
    GColor tinted = blend_star_vacuum(s_bg_levels[i], 3);
#else
    GColor tinted = s_bg_levels[i] >= 2 ? s_star_color : s_vacuum_color;
#endif
    tinted.a = palette[i].a;  // keep entry transparency, if any
    palette[i] = tinted;
  }
}

// Digit bitmaps are 1-bit palettized: entry 0 transparent, entry 1 the stars.
// Palette swap works on B&W too, where s_star_color is black or white.
static void tint_digits(void) {
  for (int d = 0; d < 10; d++) {
    GColor *palette = gbitmap_get_palette(s_digit_bitmaps[d]);
    for (int i = 0; i < 2; i++) {
      if (palette[i].a != 0) {
        GColor tinted = s_star_color;
        tinted.a = palette[i].a;
        palette[i] = tinted;
      }
    }
  }
}

// ---------------------------------------------------------------------------
// Layers
// ---------------------------------------------------------------------------
static void starfield_update_proc(Layer *layer, GContext *ctx) {
  GRect bounds = layer_get_bounds(layer);
  graphics_context_set_compositing_mode(ctx, GCompOpSet);
  graphics_draw_bitmap_in_rect(ctx, s_bg_bitmap, bounds);
}

static void digits_update_proc(Layer *layer, GContext *ctx) {
  const int m2_x = M2_RIGHT - DIGIT_W;
  const GRect cells[4] = {
      GRect(H1_X, HH_Y, DIGIT_W, DIGIT_H),
      GRect(H1_X + DIGIT_W, HH_Y, DIGIT_W, DIGIT_H),
      GRect(m2_x - DIGIT_W, MM_Y, DIGIT_W, DIGIT_H),
      GRect(m2_x, MM_Y, DIGIT_W, DIGIT_H),
  };
  graphics_context_set_compositing_mode(ctx, GCompOpSet);
  for (int i = 0; i < 4; i++) {
    graphics_draw_bitmap_in_rect(ctx, s_digit_bitmaps[s_digits[i] - '0'], cells[i]);
  }
}

// Battery as moon phase: a star-colored moon progressively revealed as a
// vacuum-colored "earth" disc slides off it (Fitbit: earth.cx = moon.cx +
// 2r * charge / 100; empty = new moon, full = full moon).
static void battery_update_proc(Layer *layer, GContext *ctx) {
  BatteryChargeState state = battery_state_service_peek();
  graphics_context_set_fill_color(ctx, s_star_color);
  graphics_fill_circle(ctx, GPoint(MOON_X, MOON_Y), MOON_R);
  int offset = 2 * MOON_R * state.charge_percent / 100;
  graphics_context_set_fill_color(ctx, s_vacuum_color);
  graphics_fill_circle(ctx, GPoint(MOON_X + offset, MOON_Y), MOON_R);
}

#if defined(PBL_HEALTH)
static void activity_update_proc(Layer *layer, GContext *ctx) {
  graphics_context_set_fill_color(ctx, s_star_color);
  graphics_fill_circle(ctx, GPoint(PLANET_X, PLANET_Y), PLANET_R);
  GRect orbit = GRect(PLANET_X - ORBIT_R, PLANET_Y - ORBIT_R, 2 * ORBIT_R + 1, 2 * ORBIT_R + 1);
  graphics_context_set_stroke_width(ctx, ORBIT_STROKE);
  // Fitbit renders the orbit at 0.7 opacity; approximate with a 70% blend.
  graphics_context_set_stroke_color(ctx, PBL_IF_COLOR_ELSE(blend_star_vacuum(7, 10), s_star_color));
  graphics_draw_arc(ctx, orbit, GOvalScaleModeFitCircle, 0, s_activity_angle);
}

static HealthMetric metric_for(int activity) {
  switch (activity) {
    case ACT_CALORIES: return HealthMetricActiveKCalories;
    case ACT_DISTANCE: return HealthMetricWalkedDistanceMeters;
    case ACT_ACTIVE_MIN: return HealthMetricActiveSeconds;
    default: return HealthMetricStepCount;
  }
}

static int default_goal(int activity) {
  switch (activity) {
    case ACT_CALORIES: return 2000;
    case ACT_DISTANCE: return 8000;   // meters
    case ACT_ACTIVE_MIN: return 30 * SECONDS_PER_MINUTE;
    default: return 10000;            // steps
  }
}

static int activity_value(int activity) {
  HealthMetric metric = metric_for(activity);
  time_t start = time_start_of_today();
  time_t end = time(NULL);
  if (!(health_service_metric_accessible(metric, start, end) &
        HealthServiceAccessibilityMaskAvailable)) {
    return -1;
  }
  int value = (int)health_service_sum_today(metric);
  if (activity == ACT_CALORIES &&
      (health_service_metric_accessible(HealthMetricRestingKCalories, start, end) &
       HealthServiceAccessibilityMaskAvailable)) {
    value += (int)health_service_sum_today(HealthMetricRestingKCalories);
  }
  return value;
}

static int activity_goal(int activity) {
  int configured = s_goal[activity];
  if (configured > 0) {
    // Config goals are in user units; ActiveSeconds is tracked in seconds.
    return activity == ACT_ACTIVE_MIN ? configured * SECONDS_PER_MINUTE : configured;
  }
  HealthMetric metric = metric_for(activity);
  time_t start = time_start_of_today();
  time_t end = start + SECONDS_PER_DAY;
  if (health_service_metric_averaged_accessible(metric, start, end, HealthServiceTimeScopeDaily) &
      HealthServiceAccessibilityMaskAvailable) {
    int avg = (int)health_service_sum_averaged(metric, start, end, HealthServiceTimeScopeDaily);
    if (avg > 0) {
      return avg;
    }
  }
  return default_goal(activity);
}

static void refresh_activity(void) {
  if (s_activity == ACT_DISABLED) {
    layer_set_hidden(s_activity_layer, true);
    return;
  }
  layer_set_hidden(s_activity_layer, false);
  int value = activity_value(s_activity);
  int32_t angle = 0;
  if (value >= 0) {
    int goal = activity_goal(s_activity);
    if (value > goal) {
      value = goal;
    }
    angle = (int32_t)((int64_t)TRIG_MAX_ANGLE * value / goal);
  }
  if (angle != s_activity_angle) {
    s_activity_angle = angle;
    layer_mark_dirty(s_activity_layer);
  }
}
#endif  // PBL_HEALTH

// ---------------------------------------------------------------------------
// Time
// ---------------------------------------------------------------------------
static void update_time(struct tm *tick_time) {
  int hour = tick_time->tm_hour;
  if (!clock_is_24h_style()) {
    hour %= 12;
    if (hour == 0) {
      hour = 12;
    }
  }
  // Leading zero is kept (matches the Fitbit original, e.g. "08:05").
  char digits[4] = {
      (char)('0' + hour / 10),
      (char)('0' + hour % 10),
      (char)('0' + tick_time->tm_min / 10),
      (char)('0' + tick_time->tm_min % 10),
  };
  if (memcmp(digits, s_digits, sizeof(digits)) != 0) {
    memcpy(s_digits, digits, sizeof(digits));
    layer_mark_dirty(s_digits_layer);
  }
}

static void tick_handler(struct tm *tick_time, TimeUnits units_changed) {
  update_time(tick_time);
#if defined(PBL_HEALTH)
  refresh_activity();
#endif
}

static void battery_handler(BatteryChargeState state) {
  layer_mark_dirty(s_battery_layer);
}

// ---------------------------------------------------------------------------
// Settings
// ---------------------------------------------------------------------------
static void apply_settings(void) {
  update_colors();
  window_set_background_color(s_window, s_vacuum_color);
  tint_background();
  tint_digits();
  layer_set_hidden(s_battery_layer, !s_show_battery);
#if defined(PBL_HEALTH)
  refresh_activity();
#endif
  layer_mark_dirty(window_get_root_layer(s_window));
}

static int tuple_int(Tuple *t) {
  if (t->type == TUPLE_CSTRING) {
    return atoi(t->value->cstring);
  }
  return (int)t->value->int32;
}

static void inbox_received_handler(DictionaryIterator *iter, void *context) {
  Tuple *t;
  if ((t = dict_find(iter, MESSAGE_KEY_starColor))) {
    s_star_hex = tuple_int(t);
    persist_write_int(PK_STAR_COLOR, s_star_hex);
  }
  if ((t = dict_find(iter, MESSAGE_KEY_vacuumColor))) {
    s_vacuum_hex = tuple_int(t);
    persist_write_int(PK_VACUUM_COLOR, s_vacuum_hex);
  }
  if ((t = dict_find(iter, MESSAGE_KEY_showBattery))) {
    s_show_battery = t->value->int32 != 0;
    persist_write_bool(PK_SHOW_BATTERY, s_show_battery);
  }
  if ((t = dict_find(iter, MESSAGE_KEY_showActivity))) {
    s_activity = tuple_int(t);
    if (s_activity < 0 || s_activity >= ACT_COUNT) {
      s_activity = ACT_DISABLED;
    }
    persist_write_int(PK_SHOW_ACTIVITY, s_activity);
  }
  if ((t = dict_find(iter, MESSAGE_KEY_goalSteps))) {
    s_goal[ACT_STEPS] = tuple_int(t);
    persist_write_int(PK_GOAL_STEPS, s_goal[ACT_STEPS]);
  }
  if ((t = dict_find(iter, MESSAGE_KEY_goalCalories))) {
    s_goal[ACT_CALORIES] = tuple_int(t);
    persist_write_int(PK_GOAL_CALORIES, s_goal[ACT_CALORIES]);
  }
  if ((t = dict_find(iter, MESSAGE_KEY_goalDistance))) {
    s_goal[ACT_DISTANCE] = tuple_int(t);
    persist_write_int(PK_GOAL_DISTANCE, s_goal[ACT_DISTANCE]);
  }
  if ((t = dict_find(iter, MESSAGE_KEY_goalActiveMinutes))) {
    s_goal[ACT_ACTIVE_MIN] = tuple_int(t);
    persist_write_int(PK_GOAL_ACTIVE_MIN, s_goal[ACT_ACTIVE_MIN]);
  }
  apply_settings();
}

static void load_settings(void) {
  s_star_hex = persist_exists(PK_STAR_COLOR) ? persist_read_int(PK_STAR_COLOR) : 0xFFFFFF;
  s_vacuum_hex = persist_exists(PK_VACUUM_COLOR) ? persist_read_int(PK_VACUUM_COLOR) : 0x000000;
  s_show_battery = persist_exists(PK_SHOW_BATTERY) ? persist_read_bool(PK_SHOW_BATTERY) : true;
  s_activity = persist_exists(PK_SHOW_ACTIVITY) ? persist_read_int(PK_SHOW_ACTIVITY) : ACT_DISABLED;
  s_goal[ACT_STEPS] = persist_exists(PK_GOAL_STEPS) ? persist_read_int(PK_GOAL_STEPS) : 0;
  s_goal[ACT_CALORIES] = persist_exists(PK_GOAL_CALORIES) ? persist_read_int(PK_GOAL_CALORIES) : 0;
  s_goal[ACT_DISTANCE] = persist_exists(PK_GOAL_DISTANCE) ? persist_read_int(PK_GOAL_DISTANCE) : 0;
  s_goal[ACT_ACTIVE_MIN] =
      persist_exists(PK_GOAL_ACTIVE_MIN) ? persist_read_int(PK_GOAL_ACTIVE_MIN) : 0;
  update_colors();
}

// ---------------------------------------------------------------------------
// Window lifecycle
// ---------------------------------------------------------------------------
static void window_load(Window *window) {
  Layer *root = window_get_root_layer(window);
  GRect bounds = layer_get_bounds(root);

  s_bg_bitmap = gbitmap_create_with_resource(RESOURCE_ID_IMAGE_BACKGROUND);
  // Remember each palette entry's gray level so re-tints stay stable.
  GBitmapFormat format = gbitmap_get_format(s_bg_bitmap);
  s_bg_palette_size = format == GBitmapFormat1BitPalette   ? 2
                      : format == GBitmapFormat2BitPalette ? 4
                                                           : 0;
  GColor *palette = gbitmap_get_palette(s_bg_bitmap);
  for (int i = 0; i < s_bg_palette_size; i++) {
    s_bg_levels[i] = palette[i].r;  // gray: r == g == b == level
  }
  const uint32_t digit_resources[10] = {
      RESOURCE_ID_DIGIT_0, RESOURCE_ID_DIGIT_1, RESOURCE_ID_DIGIT_2, RESOURCE_ID_DIGIT_3,
      RESOURCE_ID_DIGIT_4, RESOURCE_ID_DIGIT_5, RESOURCE_ID_DIGIT_6, RESOURCE_ID_DIGIT_7,
      RESOURCE_ID_DIGIT_8, RESOURCE_ID_DIGIT_9,
  };
  for (int d = 0; d < 10; d++) {
    s_digit_bitmaps[d] = gbitmap_create_with_resource(digit_resources[d]);
  }

  s_starfield_layer = layer_create(bounds);
  layer_set_update_proc(s_starfield_layer, starfield_update_proc);
  layer_add_child(root, s_starfield_layer);

  s_digits_layer = layer_create(bounds);
  layer_set_update_proc(s_digits_layer, digits_update_proc);
  layer_add_child(root, s_digits_layer);

  s_battery_layer = layer_create(bounds);
  layer_set_update_proc(s_battery_layer, battery_update_proc);
  layer_add_child(root, s_battery_layer);

#if defined(PBL_HEALTH)
  s_activity_layer = layer_create(bounds);
  layer_set_update_proc(s_activity_layer, activity_update_proc);
  layer_add_child(root, s_activity_layer);
#endif

  apply_settings();

  time_t now = time(NULL);
  update_time(localtime(&now));
}

static void window_unload(Window *window) {
  layer_destroy(s_starfield_layer);
  layer_destroy(s_digits_layer);
  layer_destroy(s_battery_layer);
#if defined(PBL_HEALTH)
  layer_destroy(s_activity_layer);
#endif
  for (int d = 0; d < 10; d++) {
    gbitmap_destroy(s_digit_bitmaps[d]);
  }
  gbitmap_destroy(s_bg_bitmap);
}

static void init(void) {
  load_settings();

  s_window = window_create();
  window_set_window_handlers(s_window, (WindowHandlers){
                                           .load = window_load,
                                           .unload = window_unload,
                                       });
  window_stack_push(s_window, true);

  tick_timer_service_subscribe(MINUTE_UNIT, tick_handler);
  battery_state_service_subscribe(battery_handler);

  app_message_register_inbox_received(inbox_received_handler);
  app_message_open(256, 64);
}

static void deinit(void) {
  tick_timer_service_unsubscribe();
  battery_state_service_unsubscribe();
  app_message_deregister_callbacks();
  window_destroy(s_window);
}

int main(void) {
  init();
  app_event_loop();
  deinit();
  return 0;
}
