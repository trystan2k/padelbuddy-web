/* Product LVGL configuration for the host simulator. Keep in sync with the firmware
 * target when it lands: same colour depth and fonts, no host-only widgets. */
#ifndef PADEL_LV_CONF_H
#define PADEL_LV_CONF_H

#define LV_COLOR_DEPTH 32

#define LV_USE_STDLIB_MALLOC LV_STDLIB_BUILTIN
#define LV_USE_STDLIB_STRING LV_STDLIB_BUILTIN
#define LV_USE_STDLIB_SPRINTF LV_STDLIB_BUILTIN
#define LV_MEM_SIZE (8 * 1024 * 1024U)

#define LV_USE_OS LV_OS_NONE
#define LV_DEF_REFR_PERIOD 16
#define LV_USE_LOG 0
#define LV_USE_ASSERT_NULL 1
#define LV_USE_ASSERT_MALLOC 1

/* Software renderer only; the SDL adapter in targets/simulator owns the window. */
#define LV_USE_DRAW_SW 1
#define LV_USE_SDL 0

/* Text is UTF-8; fonts are generated from the pinned Barlow files. */
#define LV_FONT_DEFAULT &lv_font_montserrat_14
/* Symbol glyphs for icons come from the built-in Montserrat sizes. */
#define LV_FONT_MONTSERRAT_14 1
#define LV_FONT_MONTSERRAT_16 1
#define LV_FONT_MONTSERRAT_18 1
#define LV_FONT_MONTSERRAT_22 1
#define LV_FONT_MONTSERRAT_44 1

#endif /* PADEL_LV_CONF_H */
