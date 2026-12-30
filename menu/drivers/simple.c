/*  RetroArch - A frontend for libretro.
 *
 *  RetroArch is free software: you can redistribute it and/or modify it under the terms
 *  of the GNU General Public License as published by the Free Software Found-
 *  ation, either version 3 of the License, or (at your option) any later version.
 *
 *  RetroArch is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY;
 *  without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR
 *  PURPOSE.  See the GNU General Public License for more details.
 *
 *  You should have received a copy of the GNU General Public License along with RetroArch.
 *  If not, see <http://www.gnu.org/licenses/>.
 */

/* Phone-first menu driver for the Simple layout. A style test: it draws
 * the current list with the Simple type and spacing, and takes taps and
 * the normal menu buttons. Sizes are in dp, on a 360 x 780 dp design.
 * Gamepad mode draws the menu in a 4:3 box at the top, over the touch
 * controls. */

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include <compat/strl.h>
#include <file/file_path.h>
#include <lists/dir_list.h>
#include <string/stdstring.h>
#include <features/features_cpu.h>

#ifdef HAVE_CONFIG_H
#include "../../config.h"
#endif

#include "../menu_driver.h"
#include "../menu_cbs.h"
#include "../menu_displaylist.h"
#include "../../gfx/gfx_display.h"
#include "../../gfx/gfx_thumbnail.h"
#include "../../gfx/font_driver.h"
#include "../../configuration.h"
#include "../../core_info.h"
#include "../../defaults.h"
#include "../../file_path_special.h"
#include "../../paths.h"
#include "../../playlist.h"
#include "../../runtime_file.h"
#include "../../runloop.h"
#include "../../command.h"
#include "../../input/input_driver.h"
#include "../../input/input_osk.h"
#include "../../ui/ui_companion_driver.h"
#include "../menu_setting.h"
#include "../../setting_list.h"
#include "../../msg_hash_lbl_str.h"

#ifdef ANDROID
/* As in menu_setting.c: platform_unix.h brings in JNI */
unsigned android_app_get_cutout_top(void);
void android_app_update_viewport_inset(void);
bool android_animations_removed(void);
#endif

/* Test builds log pages, taps and actions to logcat for scripted runs */
#if defined(SIMPLE_MENU_TEST) && defined(ANDROID)
#include <stdarg.h>
#include <android/log.h>
#define SIMPLE_DEBUG 1
#else
#define SIMPLE_DEBUG 0
#endif

#define SIMPLE_CRUMB_PARTS    12
#define SIMPLE_CRUMB_PART     48
/* Widest a breadcrumb level may be, as a share of the line, once the
 * whole path is too wide */
#define SIMPLE_CRUMB_SHARE    0.45f
#define SIMPLE_DESIGN_WIDTH   360.0f
#define SIMPLE_GUTTER         22.0f
#define SIMPLE_HEADS          16
#define SIMPLE_HEAD_GAP       20.0f
/* The Settings page's notes name in turn what is behind each row. In
 * milliseconds: before the first change, and again after a touch or a
 * button; between changes; and between one row's and the next's. */
#define SIMPLE_CYCLE_START    2000.0f
#define SIMPLE_CYCLE_HOLD     4000.0f
#define SIMPLE_CYCLE_WAVE     100.0f
#define SIMPLE_CYCLE_FADE     250.0f   /* out, then the next name in */
#define SIMPLE_CYCLE_ROWS     8
#define SIMPLE_CYCLE_NAMES    8
/* Edge bounce, as Material UI's: drag resistance past an end, the
 * furthest it may go as a share of the view, and the spring back */
#define SIMPLE_OVER_RESIST    0.35f
#define SIMPLE_OVER_MAX       0.25f
#define SIMPLE_SPRING_K       70.0f
#define SIMPLE_SPRING_DAMP    14.0f
/* Small caps letter-spacing, as a share of the size */
#define SIMPLE_TRACKING       0.08f
/* Going into a page: how long the move takes, and how far the page left
 * behind goes as a share of the width, fading as it does */
#define SIMPLE_SLIDE_MS       300.0f
#define SIMPLE_SLIDE_BEHIND   0.3f
#define SIMPLE_CRUMB_LEN      (SIMPLE_CRUMB_PARTS * (SIMPLE_CRUMB_PART + 3) + 8)

/* The page's colours, dark or light (Light Mode). The light set flips
 * the dark one, keeping each colour's contrast with the page. */
typedef struct
{
   uint32_t bg, below, fg, muted, dim, line, sheet, select, tile;
} simple_palette_t;

static const simple_palette_t simple_dark = {
   0x15171CFF, 0x0E1014FF, 0xEEF0F4FF, 0x9AA0ADFF,
   0x7B818FFF,                      /* 4.5:1 on the page */
   0x2F333DFF, 0x20232BFF,
   0x4A5060FF,                      /* selected text */
   0x1E2128FF                       /* a cover without art */
};
static const simple_palette_t simple_light = {
   0xEEF0F4FF, 0xE2E5EBFF, 0x0E1014FF, 0x4F5563FF,
   0x6B707CFF,                      /* 4.6:1 on the page */
   0xD3D7DFFF, 0xFFFFFFFF,
   0xC9CDF0FF,
   0xFAFBFCFF                       /* a little lighter than the page */
};
/* Set as each frame is laid out */
static const simple_palette_t *simple_pal = &simple_dark;

#define SIMPLE_COL_BG         (simple_pal->bg)
#define SIMPLE_COL_BELOW      (simple_pal->below)
#define SIMPLE_COL_FG         (simple_pal->fg)
#define SIMPLE_COL_MUTED      (simple_pal->muted)
#define SIMPLE_COL_DIM        (simple_pal->dim)
#define SIMPLE_COL_LINE       (simple_pal->line)
#define SIMPLE_COL_SHEET      (simple_pal->sheet)
#define SIMPLE_COL_SELECT     (simple_pal->select)
#define SIMPLE_COL_TILE       (simple_pal->tile)

/* Games: Recent and Favorites as shelves of covers under a header line,
 * which opens the whole list. A gamepad stops at the header and then at
 * the covers. In dp. */
#define SIMPLE_SHELVES        2
#define SIMPLE_SHELF_COVERS   20
/* A flick's speed lost per 60th of a second, and the move to a cover */
#define SIMPLE_SHELF_DECAY    0.95f
#define SIMPLE_SHELF_EASE     0.25f
#define SIMPLE_SHELF_HEAD     48.0f
#define SIMPLE_SHELF_ABOVE    8.0f         /* header line to covers */
#define SIMPLE_SHELF_BELOW    14.0f        /* under the covers */
#define SIMPLE_COVER_W        88.0f
#define SIMPLE_COVER_H        118.0f
#define SIMPLE_COVER_GAP      10.0f
#define SIMPLE_SHELF_END      10.0f        /* above the rows below */
#define SIMPLE_GAMES_TITLE    56.0f        /* the title, under the crumb */
#define SIMPLE_TILE_LINES     4
#define SIMPLE_END_ROWS       2.0f         /* room under a list's last row */
#define SIMPLE_START_TITLE    25.0f        /* Add Folder, with no games: */
#define SIMPLE_START_COPY     43.0f        /* its title and copy */
#define SIMPLE_START_BELOW    15.0f
/* Corners' radii: covers, list rows' covers and system cards; and the
 * mask's size in pixels */
#define SIMPLE_R_COVER        4.0f
#define SIMPLE_R_ROW          3.0f
#define SIMPLE_R_CARD         10.0f
#define SIMPLE_CORNER_TEX     32
#define SIMPLE_CORNER_IN      4     /* with which corner: draw it, not round it */
/* A game list's rows: a small cover at the left, in dp */
#define SIMPLE_ROW_COVER_W    30.0f
#define SIMPLE_ROW_COVER_H    40.0f
#define SIMPLE_ROW_TEXT_X     44.0f
/* Rows in view at once, at most; more than a screen of them */
#define SIMPLE_ROW_ARTS       32
/* Systems: a grid of two cards a row, each with a fan of covers, in dp */
#define SIMPLE_SYS_H          167.0f
#define SIMPLE_SYS_GAP        10.0f
#define SIMPLE_SYS_PAD        12.0f
/* Above the grid; with the title's room, the grid starts where Games'
 * RECENT does */
#define SIMPLE_SYS_TOP        24.0f
#define SIMPLE_SYS_TITLE      SIMPLE_GAMES_TITLE
#define SIMPLE_FAN            3
#define SIMPLE_FAN_W          52.0f
#define SIMPLE_FAN_H          70.0f
#define SIMPLE_FAN_STEP       34.0f
#define SIMPLE_SYS_CARDS      16           /* in view at once, at most */
/* Quick Setup: a question, copy, a line for each system or two cards,
 * and its rows at the bottom. The gaps and cards are for a phone's
 * page; Gamepad Mode's are smaller. */
#define SIMPLE_SETUP_LINE     1.125f       /* the question's, of its size */
#define SIMPLE_SETUP_TOP      3.0f
#define SIMPLE_SETUP_GAP      12.0f        /* question to copy, and between
                                              paragraphs */
#define SIMPLE_SETUP_COPY     20.0f        /* a line of copy */
#define SIMPLE_SETUP_ABOVE    20.0f        /* what follows the copy */
#define SIMPLE_SETUP_INFO     1.6667f      /* a system's line, of its size */
#define SIMPLE_SETUP_BELOW    40.0f        /* the last row */
#define SIMPLE_SETUP_CARD_H   262.0f
#define SIMPLE_SETUP_PAD      7.0f
#define SIMPLE_SETUP_ART_H    212.0f
#define SIMPLE_SETUP_PHONE_W  115.0f
#define SIMPLE_SETUP_NAME     240.0f       /* a card's name, its middle */
#define SIMPLE_COL_PHONE      0x15171CFF   /* behind the pictures, which are
                                              of the dark menu */

enum simple_font
{
   SIMPLE_FONT_WORD = 0,
   SIMPLE_FONT_HOME,
   SIMPLE_FONT_NOTE,
   SIMPLE_FONT_TITLE,
   SIMPLE_FONT_FULL,       /* RetroArch's own lists */
   SIMPLE_FONT_MARK,       /* + - and arrows */
   SIMPLE_FONT_TILE,       /* a game's name on a cover without art */
   SIMPLE_FONT_BODY,       /* Quick Setup's copy */
   SIMPLE_FONT_LAST
};

/* RetroArch's full lists that have headings here */
enum simple_all
{
   SIMPLE_ALL_NONE = 0,
   SIMPLE_ALL_CONTROLS,
   SIMPLE_ALL_LIBRARY,
   SIMPLE_ALL_SAVING,
   SIMPLE_ALL_INTERFACE
};

/* All in dp */
typedef struct simple_metrics
{
   float font[SIMPLE_FONT_LAST];
   float header_y;
   float list_top;
   float list_row;
   float home_top;
   float home_row;
   float band_h;
   float cont_label_y;
   float cont_title_y;
   float cont_bottom;
} simple_metrics_t;

static const simple_metrics_t simple_touch = {
   { 24.0f, 30.0f, 11.0f, 48.0f, 18.0f, 24.0f, 13.0f, 14.0f },
   50.0f, 80.0f, 50.0f, 110.0f, 60.0f,
   360.0f, 262.0f, 304.0f, 352.0f };
/* Touch in a window too short for Home, as in landscape. Home does not
 * scroll: with Continue and four rows it fits in 360, the least there is. */
static const simple_metrics_t simple_short = {
   { 24.0f, 26.0f, 11.0f, 40.0f, 18.0f, 24.0f, 13.0f, 14.0f },
   30.0f, 54.0f, 50.0f, 70.0f, 48.0f,
   190.0f, 80.0f, 114.0f, 154.0f };
#define SIMPLE_HOME_ROWS 4
static const simple_metrics_t simple_gamepad = {
   { 17.0f, 20.0f, 9.5f, 22.0f, 14.0f, 18.0f, 10.0f, 14.0f },
   20.0f, 40.0f, 30.0f, 40.0f, 34.0f,
   104.0f, 46.0f, 74.0f, 96.0f };

/* The highlight, as enum menu_simple_color: 6:1 or more on the dark
 * page, and deeper shades, 4.5:1 or more, on the light one */
static const uint32_t simple_accent[2][MENU_SIMPLE_COLOR_LAST] = {
   { 0x9A8FD0FF, 0xF2D64BFF, 0xF5A04BFF, 0xFF7F76FF,
     0xF08BC0FF, 0x74B3FFFF, 0x6FD08CFF, 0xEEF0F4FF },
   { 0x5B4FC9FF, 0x8A6D00FF, 0xB35A00FF, 0xC2362BFF,
     0xB02C72FF, 0x1F6FD1FF, 0x1F8A45FF, 0x0E1014FF }
};

/* Art band colours, picked by the game's name where there is no box art */
static const uint32_t simple_band[][2] = {
   { 0x3B5BDBFF, 0x7048E8FF },
   { 0x0CA678FF, 0x1971C2FF },
   { 0xE8590CFF, 0xC2255CFF },
   { 0x5F3DC4FF, 0x2B8A3EFF },
   { 0x1098ADFF, 0x364FC7FF },
   { 0x862E9CFF, 0xD6336CFF }
};

/* What a frame drew of its page, so that it can be drawn again, moved
 * and faded, as the next page comes in */
enum simple_op_kind
{
   SIMPLE_OP_QUAD = 0,
   SIMPLE_OP_GRAD,
   SIMPLE_OP_TEXT,
   SIMPLE_OP_ART,
   SIMPLE_OP_COVER,         /* font is the shelf, align the cover */
   SIMPLE_OP_CORNER         /* font is which corner */
};

/* A cover on a shelf: its art, or its name where it has none */
typedef struct
{
   gfx_thumbnail_t thumb;
   char path[PATH_MAX_LENGTH];
   char title[NAME_MAX_LENGTH];
   char sys[32];
} simple_cover_t;

/* A game list's row in view: its cover, initial and last played */
typedef struct
{
   gfx_thumbnail_t thumb;
   size_t row;                      /* or (size_t)-1 */
   char path[PATH_MAX_LENGTH];
   char note[24];
   char initial[8];
} simple_row_art_t;

/* A system's card in view: its list's size and the art of its first
 * games, read a list a frame */
typedef struct
{
   gfx_thumbnail_t thumb[SIMPLE_FAN];
   size_t row;                      /* or (size_t)-1 */
   unsigned n_games;
   unsigned n_art;
   bool loaded;
   char path[SIMPLE_FAN][PATH_MAX_LENGTH];
   char name[NAME_MAX_LENGTH];
} simple_sys_card_t;

typedef struct
{
   float x, y, w, h;
   uint32_t c[4];
   size_t str;
   uint8_t kind;
   uint8_t font;
   uint8_t align;
} simple_op_t;

typedef struct
{
   simple_op_t *ops;
   char *str;
   size_t n, cap;
   size_t str_n, str_cap;
   float clip;              /* nothing of it is above this */
} simple_rec_t;

typedef struct simple_handle
{
   menu_input_pointer_t pointer;    /* int64_t alignment */
   retro_time_t slide_start;
   retro_time_t last_frame;
   simple_rec_t recs[2];
   simple_rec_t *rec;               /* being written, or NULL */
   gfx_thumbnail_t art;             /* the last game's, on Home */
   uintptr_t corner_tex;            /* a rounded corner's mask */
   uintptr_t corner_in_tex;         /* and what it leaves, the corner */
   simple_cover_t covers[SIMPLE_SHELVES][SIMPLE_SHELF_COVERS];
   unsigned n_covers[SIMPLE_SHELVES];
   /* Each of the Games page's first rows' shelf, or -1 */
   int row_shelf[SIMPLE_SHELVES];
   /* Shelves scroll sideways: how far, a flick's speed (pixels a 60th
    * of a second), and where the arrows move one to */
   float shelf_x[SIMPLE_SHELVES];
   float shelf_v[SIMPLE_SHELVES];
   float shelf_to[SIMPLE_SHELVES];
   bool shelf_keyed[SIMPLE_SHELVES];
   /* A touch on a shelf's covers; it drags the shelf once it moves more
    * across than down */
   int shelf_cand;
   int shelf_drag;
   bool shelf_decided;
   float shelf_px0;
   float shelf_py0;
   float shelf_x0;
   float shelf_last_px;
   float shelf_track_v;
   unsigned n_systems;
   unsigned n_games;
   int64_t games_mtime;             /* of the newest list, when counted */
   unsigned games_lists;
   /* Lists still to count, a frame each so as not to hold the menu up */
   struct string_list *count_lpls;
   size_t count_at;
   unsigned count_sum;
   bool games_counted;
   /* A cover tapped: its game's page opens once its list has */
   size_t pend_game;
   size_t pend_depth;
   unsigned pend_frames;
   /* The shelf's row whose covers have the focus, not its header, or
    * (size_t)-1; and which cover */
   size_t cover_row;
   unsigned cover_at;
   bool games;                      /* the Games page */
   bool games_empty;                /* no games: Auto-scan leads */
   bool add_page;                   /* Add Folder's own page */
   bool cores;                      /* the Cores page or a system's */
   bool touch_page;                 /* Touch Layout */
   unsigned pads;                   /* gamepads there are */
   char pad_name[64];               /* the one shown */
   size_t cores_seen;               /* installed when it was last drawn */
   unsigned start_lines;            /* of copy under the leading row */
   /* Quick Setup's page, laid out on the main thread; its places are
    * from the top of the page, in pixels */
   bool setup;
   menu_simple_setup_t setup_page;
   gfx_thumbnail_t setup_art[2];
   char setup_title[160];           /* wrapped */
   char setup_copy[640];            /* and with an empty line between
                                       paragraphs */
   float setup_copy_y;
   float setup_info_y;
   float setup_cards_y;
   float setup_rows_y;
   float setup_end;
   char scan_note[32];
   /* A list of games, each row with a cover, by row modulo their number */
   simple_row_art_t row_art[SIMPLE_ROW_ARTS];
   const file_list_t *rows_list;
   size_t rows_size;
   bool game_list;
   /* The Systems page: its cards are rows card_from to card_end */
   simple_sys_card_t sys_cards[SIMPLE_SYS_CARDS];
   const file_list_t *cards_list;
   size_t cards_size;
   size_t card_from;
   size_t card_end;
   size_t last_depth;
   bool systems;
   bool sys_focus;          /* the first card takes focus once there */
   bool art_off;            /* Show Box Art is Off: names, and plain rows */
   /* A game's page: its art in a band, its name and notes over it */
   gfx_thumbnail_t detail_art;
   bool detail;
   bool detail_fav;
   unsigned detail_pick;            /* band colours without art */
   char detail_art_path[PATH_MAX_LENGTH];
   char detail_title[NAME_MAX_LENGTH];
   char detail_sub[64];
   char detail_core[32];
   /* The game that runs: the Game menu's header, and Home's */
   bool playing;                    /* its Game menu is the page */
   bool paused;                     /* Home has it in Continue's place */
   bool run_stale;
   bool run_behind;                 /* its picture shows by the header */
   unsigned run_check;              /* frames until that is looked at */
   char run_title[NAME_MAX_LENGTH];
   font_data_impl_t fonts[SIMPLE_FONT_LAST];
   menu_entry_t entry;
   /* Main thread's own, for taps; entry above is the drawing thread's */
   menu_entry_t hit_entry;
   menu_entry_t log_entry;          /* descriptions, the action log */
   const simple_metrics_t *m;
   simple_metrics_t metrics;        /* m, moved clear of a camera cutout */
   const file_list_t *last_list;
   size_t first;
   size_t more_idx;
   /* Rows opened in place under More, or the list's size */
   size_t sub_from;
   /* Rows with a heading above them */
   size_t head_row[SIMPLE_HEADS];
   enum msg_hash_enums head_name[SIMPLE_HEADS];
   unsigned heads;
   float head_h;
   float head_gap;          /* above a heading, but the page's first */
   size_t last_selection;
   /* A number row opened to its slider, or (size_t)-1 */
   size_t open_idx;
   size_t open_depth;               /* stack depth it was opened at */
   float scroll_y;
   float desc_h;                    /* height of the description */
   float shift;                     /* dp the cutout moves the page */
   float drag_start_y;
   float drag_start_scroll;
   float spring_v;
   unsigned dims;
   uint32_t accent;
   unsigned n_lists;
   unsigned n_cores;
   float scale;
   float box_w;             /* the menu's width, and its left edge */
   float left;
   bool is_home;
   bool full;               /* one of RetroArch's own lists: smaller type */
   bool has_continue;
   bool gamepad;
   bool dragging;
   bool bouncing;
   bool sliding;
   bool was_pressed;
   bool opts;               /* the option list opt_path names */
   bool opts_color;         /* the highlight's */
   bool downloads;          /* the Downloads page */
   bool headed;             /* a page with sections */
   enum simple_all all;     /* RetroArch's own list of a Settings page */
   bool more_opens;         /* the More row does so in place */
   bool more_open;
   bool settings_page;
   bool keep_asked;
   size_t home_depth;
   bool keys;               /* moved by buttons since the last touch */
   double cycle_ms;         /* for which names have changed */
   float cycle_wait;        /* until they do again */
   unsigned cycle_count[SIMPLE_CYCLE_ROWS];
   unsigned cycle_at[SIMPLE_CYCLE_ROWS];
   float cycle_alpha[SIMPLE_CYCLE_ROWS];
   bool cycle_still;        /* Android's "Remove animations" */
   bool setup_seen;         /* Quick Setup looked at for this layout */
   unsigned setup_wait;     /* frames until it is */
   unsigned layout;         /* menu_layout + 1; 0 before the first frame */
   char cycle_name[SIMPLE_CYCLE_ROWS][SIMPLE_CYCLE_NAMES][64];
   char core_note[64];
   char art_path[PATH_MAX_LENGTH];
   char msgbox[1024];
   /* Of the setting whose option list was last opened */
   char opt_path[16];
   char opt_title[NAME_MAX_LENGTH];
   char opt_desc[MENU_LABEL_MAX_LENGTH];
   char desc_text[MENU_LABEL_MAX_LENGTH];
   /* The prompt card, laid out on the main thread for the drawing one */
   char card_text[1024];
   float card_y;
   float card_h;
   float card_rows_y;
   unsigned card_lines;
   float card_line;         /* the height of one, in dp */
   unsigned desc_lines;
   /* Text being typed, laid out as the card is; kb_open as it began */
   char kb_text[1024];
   char kb_open[1024];
   char kb_label[NAME_MAX_LENGTH];
   float kb_cursor_x;
   unsigned kb_lines;
   unsigned kb_cursor_line;
   bool kb_on;
   bool kb_untouched;
   bool kb_selected;
   bool card_on;
   bool card_confirm;
   bool msg_seen;
   /* Test builds: what was last logged */
   size_t log_sel;
   size_t log_size;
   size_t log_depth;
   unsigned log_dims;
   float log_scroll;
   bool log_gamepad;
   bool log_rows;
   char log_title[NAME_MAX_LENGTH];
   char crumb[SIMPLE_CRUMB_PARTS][SIMPLE_CRUMB_PART];
   /* The page move, drawn on the drawing thread */
   size_t slide_depth;      /* of the last frame */
   unsigned rec_last;       /* the last frame's record */
   unsigned rec_out;        /* the page moving away */
   int slide_dir;           /* 1 in, -1 back */
   float slide_t;           /* 0 to 1 */
   bool slide_on;
   bool rec_have;
   char crumb_now[SIMPLE_CRUMB_LEN];
   char crumb_old[SIMPLE_CRUMB_LEN];
} simple_handle_t;

/* Adds to @r, as far as memory allows */
static void simple_rec_add(simple_rec_t *r, enum simple_op_kind kind,
      float x, float y, float w, float h, const uint32_t *c, unsigned n_c,
      unsigned font, unsigned align, const char *s)
{
   simple_op_t *op;
   unsigned i;
   if (r->n == r->cap)
   {
      size_t cap      = r->cap ? r->cap * 2 : 256;
      simple_op_t *p  = (simple_op_t*)realloc(r->ops, cap * sizeof(*p));
      if (!p)
         return;
      r->ops = p;
      r->cap = cap;
   }
   op        = &r->ops[r->n];
   op->kind  = (uint8_t)kind;
   op->x     = x;
   op->y     = y;
   op->w     = w;
   op->h     = h;
   op->font  = (uint8_t)font;
   op->align = (uint8_t)align;
   op->str   = 0;
   for (i = 0; i < 4; i++)
      op->c[i] = c ? c[i < n_c ? i : 0] : 0xFFFFFFFF;
   if (s)
   {
      size_t len = strlen(s) + 1;
      if (r->str_n + len > r->str_cap)
      {
         size_t cap = r->str_cap ? r->str_cap : 4096;
         char *p;
         while (cap < r->str_n + len)
            cap *= 2;
         if (!(p = (char*)realloc(r->str, cap)))
            return;
         r->str     = p;
         r->str_cap = cap;
      }
      memcpy(r->str + r->str_n, s, len);
      op->str   = r->str_n;
      r->str_n += len;
   }
   r->n++;
}

static void simple_rec_free(simple_rec_t *r)
{
   free(r->ops);
   free(r->str);
   memset(r, 0, sizeof(*r));
}

/* @c with its alpha times @a */
static uint32_t simple_fade(uint32_t c, float a)
{
   return (c & ~0xFFu) | (uint32_t)((float)(c & 0xFF) * a + 0.5f);
}

static void simple_color(float *c, int vert, uint32_t rgba)
{
   c[vert * 4 + 0] = ((rgba >> 24) & 0xFF) / 255.0f;
   c[vert * 4 + 1] = ((rgba >> 16) & 0xFF) / 255.0f;
   c[vert * 4 + 2] = ((rgba >>  8) & 0xFF) / 255.0f;
   c[vert * 4 + 3] = ( rgba        & 0xFF) / 255.0f;
}

static int simple_hex(char c)
{
   if (c >= '0' && c <= '9')
      return c - '0';
   if (c >= 'A' && c <= 'F')
      return c - 'A' + 10;
   if (c >= 'a' && c <= 'f')
      return c - 'a' + 10;
   return -1;
}

static void simple_unescape(char *s)
{
   char *to = s;
   for (; *s; s++, to++)
   {
      int hi = (*s == '%') ? simple_hex(s[1]) : -1;
      int lo = (hi >= 0) ? simple_hex(s[2]) : -1;
      *to    = *s;
      if (lo >= 0 && (hi || lo))
      {
         *to = (char)(hi * 16 + lo);
         s  += 2;
      }
   }
   *to = '\0';
}

/* Leaves a folder's own name of a saf:// link in @s. The link is the one
 * the system's picker gave, escaped, which ends in the storage's id, a
 * colon and the folder; then a slash and the path inside it, as it is. */
static void simple_saf_name(char *s)
{
   char *p;
   char *link = strstr(s, "saf://");
   char *name = link ? link + STRLEN_CONST("saf://") : NULL;
   char *path = name ? strchr(name, '/') : NULL;

   if (!link)
      return;
   if (path)
   {
      size_t n = strlen(path);
      while (n > 1 && path[n - 1] == '/')
         path[--n] = '\0';
   }
   if (path && path[1])
      name = strrchr(path, '/') + 1;
   else
   {
      if (path)
         *path = '\0';
      /* The id was escaped for the picker's link, too */
      simple_unescape(name);
      simple_unescape(name);
      if ((p = strrchr(name, '/')) && p[1])
         name = p + 1;
      if ((p = strrchr(name, ':')) && p[1])
         name = p + 1;
   }
   memmove(link, name, strlen(name) + 1);
}

static void simple_upper(char *dst, const char *src, size_t len)
{
   size_t i;
   for (i = 0; i + 1 < len && src[i]; i++)
      dst[i] = (src[i] >= 'a' && src[i] <= 'z') ? src[i] - 32 : src[i];
   dst[i] = '\0';
}

/* The menu's box and scale. Gamepad mode keeps 4:3: a window wider than
 * that has the box in its middle, so in landscape the menu looks as it
 * does in portrait, between the touch controls. Positions in the rest of
 * this file are from the box's left edge. */
static void simple_set_box(simple_handle_t *sm, unsigned dims)
{
   float w     = (float)VIDEO_SCALE_W(dims);
   float h     = (float)VIDEO_SCALE_H(dims);
   bool narrow = sm->gamepad && w * 0.75f > h;

   sm->dims  = dims;
   sm->box_w = narrow ? (float)(int)(h / 0.75f) : w;
   sm->left  = (float)(int)((w - sm->box_w) * 0.5f);
   sm->scale = (narrow || w < h ? sm->box_w : h) / SIMPLE_DESIGN_WIDTH;
   if (sm->scale < 0.5f)
      sm->scale = 0.5f;
}

/* Bottom of the area the menu draws in, in pixels */
static float simple_box_bottom(const simple_handle_t *sm, unsigned dims)
{
   float w = (float)VIDEO_SCALE_W(dims);
   float h = (float)VIDEO_SCALE_H(dims);
   if (sm->gamepad && w * 0.75f + sm->shift * sm->scale < h)
      return w * 0.75f + sm->shift * sm->scale;
   return h;
}

/* The Game menu's header, in dp from the window's top: low enough for
 * two lines of a name, or Continue's where there is less room */
#define SIMPLE_PLAY_H         240.0f
#define SIMPLE_PLAY_LABEL     148.0f
#define SIMPLE_PLAY_TITLE     187.0f

static bool simple_play_small(const simple_handle_t *sm)
{
   return sm->gamepad || sm->m->cont_bottom - sm->shift < SIMPLE_PLAY_H;
}

static float simple_play_h(const simple_handle_t *sm)
{
   return simple_play_small(sm) ? sm->m->cont_bottom
      : SIMPLE_PLAY_H + (sm->shift > 20.0f ? sm->shift - 20.0f : 0.0f);
}

#define SIMPLE_CUTOUT_GAP 12.0f

/* The mode's metrics, moved down so the header is below a cutout the
 * window reaches behind */
static void simple_set_metrics(simple_handle_t *sm)
{
   float inset = 0.0f;
   simple_metrics_t *m = &sm->metrics;

   *m = sm->gamepad ? simple_gamepad : simple_touch;
   if (     !sm->gamepad && (float)VIDEO_SCALE_H(sm->dims) / sm->scale
         < m->cont_bottom + SIMPLE_HOME_ROWS * m->home_row)
      *m = simple_short;
#ifdef ANDROID
   inset = (float)android_app_get_cutout_top() / sm->scale;
   android_app_update_viewport_inset();
#endif
   sm->shift = inset > 0.0f ? inset + SIMPLE_CUTOUT_GAP - m->header_y : 0.0f;
   if (sm->shift < 0.0f)
      sm->shift = 0.0f;
   m->header_y     += sm->shift;
   m->list_top     += sm->shift;
   m->home_top     += sm->shift;
   m->band_h       += sm->shift;
   m->cont_label_y += sm->shift;
   m->cont_title_y += sm->shift;
   m->cont_bottom  += sm->shift;
   sm->m            = m;
}

static void simple_fonts_free(simple_handle_t *sm)
{
   int i;
   for (i = 0; i < SIMPLE_FONT_LAST; i++)
   {
      if (sm->fonts[i].font)
         font_driver_free(sm->fonts[i].font);
      sm->fonts[i].font = NULL;
   }
}

static void simple_fonts_load(simple_handle_t *sm, bool is_threaded)
{
   static const char *files[SIMPLE_FONT_LAST] = {
      "WorkSans-Light.ttf", "WorkSans-Light.ttf",
      "IBMPlexMono-Medium.ttf", "WorkSans-Light.ttf",
      "WorkSans-Light.ttf", "IBMPlexMono-Medium.ttf",
      "WorkSans-Light.ttf", "WorkSans-Light.ttf" };
   char dir[DIR_MAX_LENGTH];
   char pkg[DIR_MAX_LENGTH];
   char path[PATH_MAX_LENGTH];
   settings_t *settings  = config_get_ptr();
   gfx_display_t *p_disp = disp_get_ptr();
   int i;

   simple_fonts_free(sm);
   fill_pathname_join_special(dir, settings->paths.directory_assets,
         "simple", sizeof(dir));
   fill_pathname_join_special(pkg, settings->paths.directory_assets,
         "pkg", sizeof(pkg));

   for (i = 0; i < SIMPLE_FONT_LAST; i++)
   {
      font_data_impl_t *f = &sm->fonts[i];
      fill_pathname_join_special(path, dir, files[i], sizeof(path));
      /* Missing files fall back to the default font */
      f->font = gfx_display_font_file(p_disp,
            path_is_valid(path) ? path : NULL,
            sm->m->font[i] * sm->scale, is_threaded);
      if (f->font)
      {
         /* Where the fonts for other scripts are. No path of its own, so
          * the menu's language does not change this one. */
         font_driver_set_language_font(f->font, pkg, NULL);
         f->line_height        = (int)(f->font->metrics.height + 0.5f);
         f->line_ascender      = (int)(f->font->metrics.ascender + 0.5f);
         f->line_centre_offset = (int)((f->font->metrics.ascender
               - f->font->metrics.descender) * 0.5f + 0.5f);
      }
   }
}

static void simple_text(simple_handle_t *sm, enum simple_font fi,
      const char *s, float x, float y_centre, unsigned dims,
      uint32_t color, enum text_alignment align)
{
   font_data_impl_t *f = &sm->fonts[fi];
   if (!f->font || !s || !*s)
      return;
   if (sm->rec)
      simple_rec_add(sm->rec, SIMPLE_OP_TEXT, x, y_centre, 0.0f, 0.0f,
            &color, 1, fi, align, s);
   /* Drawn when it begins off the screen too, as a moving page's can */
   gfx_display_draw_text(f->font, s, x + sm->left,
         y_centre + (float)f->line_centre_offset, dims,
         color, align, 1.0f, false, 0.0f, true);
}

static size_t simple_utf8_len(unsigned char c)
{
   if (c < 0x80)
      return 1;
   if ((c & 0xE0) == 0xC0)
      return 2;
   if ((c & 0xF0) == 0xE0)
      return 3;
   return 4;
}

/* Hebrew or Arabic in @s. Notes are drawn a letter at a time, for their
 * spacing; these are drawn whole, so the font driver orders and joins
 * them. */
static bool simple_is_rtl(const char *s)
{
   const unsigned char *p;
   for (p = (const unsigned char*)s; *p; p++)
      if ((*p & 0xFE) == 0xD6 || (*p & 0xFC) == 0xD8)
         return true;
   return false;
}

static float simple_note_width(simple_handle_t *sm, const char *s)
{
   const char *p;
   float width         = 0.0f;
   font_data_impl_t *f = &sm->fonts[SIMPLE_FONT_NOTE];
   float track         = sm->m->font[SIMPLE_FONT_NOTE] * sm->scale
      * SIMPLE_TRACKING;
   if (!f->font || !s || !*s)
      return 0.0f;
   if (simple_is_rtl(s))
      return font_driver_get_message_width(f->font, s, strlen(s), 1.0f);
   for (p = s; *p; )
   {
      size_t n = simple_utf8_len((unsigned char)*p);
      width   += font_driver_get_message_width(f->font, p, n, 1.0f) + track;
      p       += n;
   }
   return width - track;
}

/* Copies @src, cut short with an ellipsis if it is wider than @max_w */
static void simple_fit(simple_handle_t *sm, enum simple_font fi,
      const char *src, float max_w, char *dst, size_t len)
{
   size_t n;
   font_data_t *font = sm->fonts[fi].font;

   n = strlcpy(dst, src, len);
   if (!font || n >= len
         || font_driver_get_message_width(font, dst, n, 1.0f) <= max_w)
      return;
   while (n > 0)
   {
      do
         n--;
      while (n > 0 && ((unsigned char)dst[n] & 0xC0) == 0x80);
      while (n > 0 && dst[n - 1] == ' ')
         n--;
      if (n + 4 > len)
         continue;
      memcpy(dst + n, "\xE2\x80\xA6", 4);
      if (font_driver_get_message_width(font, dst, n + 3, 1.0f) <= max_w)
         return;
   }
}

/* As simple_fit, for notes: their width has the letter-spacing */
static void simple_fit_note(simple_handle_t *sm, const char *src,
      float max_w, char *dst, size_t len)
{
   size_t n = strlcpy(dst, src, len);

   if (n >= len)
      n = len - 1;
   if (simple_note_width(sm, dst) <= max_w)
      return;
   while (n > 0)
   {
      do
         n--;
      while (n > 0 && ((unsigned char)dst[n] & 0xC0) == 0x80);
      while (n > 0 && dst[n - 1] == ' ')
         n--;
      if (n + 4 > len)
         continue;
      memcpy(dst + n, "\xE2\x80\xA6", 4);
      if (simple_note_width(sm, dst) <= max_w)
         return;
   }
}

/* Widths of the marks as drawn, as a share of the size, and how far up
 * puts them level with notes */
#define SIMPLE_MARK_ARROW 0.28f
#define SIMPLE_MARK_SIGN  0.52f
#define SIMPLE_MARK_UP    0.09f

static float simple_mark_size(const simple_handle_t *sm)
{
   return sm->m->font[SIMPLE_FONT_MARK] * sm->scale;
}

/* + - and the arrows, larger than notes so they look the same size */
static void simple_mark(simple_handle_t *sm, const char *s, float x_centre,
      float y_centre, unsigned dims, uint32_t color)
{
   font_data_t *font = sm->fonts[SIMPLE_FONT_MARK].font;
   if (font)
      simple_text(sm, SIMPLE_FONT_MARK, s, x_centre - 0.5f
            * (float)font_driver_get_message_width(font, s, strlen(s), 1.0f),
            y_centre - simple_mark_size(sm) * SIMPLE_MARK_UP, dims, color,
            TEXT_ALIGN_LEFT);
}

/* Small caps notes, drawn a glyph at a time for the letter-spacing */
static void simple_note(simple_handle_t *sm, const char *s,
      float x, float y_centre, unsigned dims, uint32_t color,
      enum text_alignment align)
{
   char glyph[8];
   const char *p;
   float width          = 0.0f;
   font_data_impl_t *f  = &sm->fonts[SIMPLE_FONT_NOTE];
   float track          = sm->m->font[SIMPLE_FONT_NOTE] * sm->scale
      * SIMPLE_TRACKING;

   if (!f->font || !s || !*s)
      return;
   if (simple_is_rtl(s))
   {
      simple_text(sm, SIMPLE_FONT_NOTE, s, x, y_centre, dims, color, align);
      return;
   }

   for (p = s; *p; )
   {
      size_t n = simple_utf8_len((unsigned char)*p);
      width   += font_driver_get_message_width(f->font, p, n, 1.0f) + track;
      p       += n;
   }
   width -= track;
   if (align == TEXT_ALIGN_RIGHT)
      x -= width;
   else if (align == TEXT_ALIGN_CENTER)
      x -= width * 0.5f;

   for (p = s; *p; )
   {
      size_t n = simple_utf8_len((unsigned char)*p);
      if (n >= sizeof(glyph))
         break;
      memcpy(glyph, p, n);
      glyph[n] = '\0';
      if (*p != ' ')
         simple_text(sm, SIMPLE_FONT_NOTE, glyph, x, y_centre, dims,
               color, TEXT_ALIGN_LEFT);
      x += font_driver_get_message_width(f->font, p, n, 1.0f) + track;
      p += n;
   }
}

static void simple_quad(const simple_handle_t *sm, gfx_display_t *p_disp,
      void *userdata, unsigned dims, float x, float y, float w, float h, uint32_t rgba)
{
   float c[16];
   int i;
   if (sm->rec)
      simple_rec_add(sm->rec, SIMPLE_OP_QUAD, x, y, w, h, &rgba, 1, 0, 0,
            NULL);
   for (i = 0; i < 4; i++)
      simple_color(c, i, rgba);
   gfx_display_draw_quad(p_disp, userdata, dims,
         (int)(x + sm->left + 0.5f), (int)(y + 0.5f),
         VIDEO_SCALE_PACK((unsigned)(w + 0.5f), (unsigned)(h + 0.5f)),
         dims, c, NULL);
}

/* The rows of the Settings page whose notes name what is behind them */
static const enum msg_hash_enums simple_cycled[SIMPLE_CYCLE_ROWS] = {
   MENU_ENUM_LABEL_SIMPLE_CONTROLS,
   MENU_ENUM_LABEL_SIMPLE_SCREEN,
   MENU_ENUM_LABEL_SIMPLE_SOUND,
   MENU_ENUM_LABEL_SIMPLE_SAVING,
   MENU_ENUM_LABEL_SIMPLE_LIBRARY,
   MENU_ENUM_LABEL_SIMPLE_ACCOUNTS,
   MENU_ENUM_LABEL_SIMPLE_ACCESSIBILITY,
   MENU_ENUM_LABEL_SIMPLE_INTERFACE
};

/* Vertices run bottom-left, bottom-right, top-left, top-right */
static void simple_grad_rect(const simple_handle_t *sm,
      gfx_display_t *p_disp, void *userdata, unsigned dims,
      float x, float y, float w, float h,
      uint32_t top_l, uint32_t top_r, uint32_t bot_l, uint32_t bot_r)
{
   float c[16];
   if (sm->rec)
   {
      uint32_t cs[4];
      cs[0] = top_l;
      cs[1] = top_r;
      cs[2] = bot_l;
      cs[3] = bot_r;
      simple_rec_add(sm->rec, SIMPLE_OP_GRAD, x, y, w, h, cs, 4, 0, 0,
            NULL);
   }
   simple_color(c, 0, bot_l);
   simple_color(c, 1, bot_r);
   simple_color(c, 2, top_l);
   simple_color(c, 3, top_r);
   gfx_display_draw_quad(p_disp, userdata, dims, (int)(sm->left + x),
         (int)(y + 0.5f),
         VIDEO_SCALE_PACK((unsigned)w, (unsigned)(h + 0.5f)),
         dims, c, NULL);
}

static void simple_grad_quad(const simple_handle_t *sm,
      gfx_display_t *p_disp, void *userdata, unsigned dims, float y, float h,
      uint32_t top_l, uint32_t top_r, uint32_t bot_l, uint32_t bot_r)
{
   simple_grad_rect(sm, p_disp, userdata, dims, 0.0f, y, sm->box_w, h,
         top_l, top_r, bot_l, bot_r);
}

/* Behind the fade: the colours, until box art takes their place. Short
 * of the fade's end, so that rounding leaves no edge. */
static void simple_band_back(const simple_handle_t *sm,
      gfx_display_t *p_disp, void *userdata, unsigned dims, float h, uint32_t left, uint32_t right)
{
   simple_grad_quad(sm, p_disp, userdata, dims, 0.0f, h - 2.0f,
         left, right, left, right);
}

/* Whether Home has art to show, or on its way */
static bool simple_art_on(simple_handle_t *sm)
{
   return *sm->art_path
      && retro_atomic_load_acquire_int(&sm->art.status)
         != GFX_THUMBNAIL_STATUS_MISSING;
}

/* Left edge of the art on Home: a band too wide for a cover has it at
 * the right, and the text at the left on the page's grey */
static float simple_art_left(const simple_handle_t *sm)
{
   float h = sm->m->band_h * sm->scale;
   return sm->box_w > h * 1.8f ? (float)(int)(sm->box_w - h * 1.6f) : 0.0f;
}

/* @t's art in @x, @y, @w, @h, filled and cropped: the sides alike, and
 * @top_share of what is left over off the top */
static void simple_tex_draw(simple_handle_t *sm, gfx_display_t *p_disp,
      void *userdata, unsigned dims, gfx_thumbnail_t *t,
      float x, float y, float w, float h, float top_share)
{
   int i;
   gfx_display_ctx_draw_t draw;
   struct video_coords coords;
   math_matrix_4x4 mymat;
   float color[16];
   float uv[8];
   static const float base[8]        = { 0, 1, 1, 1, 0, 0, 1, 0 };
   gfx_display_ctx_driver_t *dispctx = p_disp->dispctx;
   const float *def                  = NULL;
   float tw                          = (float)VIDEO_SCALE_W(t->dims);
   float th                          = (float)VIDEO_SCALE_H(t->dims);
   float u                           = 1.0f;
   float v                           = 1.0f;

   if (     !dispctx || tw < 1.0f || th < 1.0f || h < 1.0f || w < 1.0f
         || retro_atomic_load_acquire_int(&t->status)
            != GFX_THUMBNAIL_STATUS_AVAILABLE)
      return;
   if (dispctx->get_default_tex_coords)
      def = dispctx->get_default_tex_coords();
   if (!def)
      def = base;
   if (tw * h > th * w)
      u = (w * th) / (h * tw);
   else
      v = (h * tw) / (w * th);
   for (i = 0; i < 4; i++)
   {
      uv[i * 2]     = (1.0f - u) * 0.5f + def[i * 2] * u;
      uv[i * 2 + 1] = (1.0f - v) * top_share + def[i * 2 + 1] * v;
      simple_color(color, i, 0xFFFFFFFF);
   }
   gfx_display_set_alpha(color, t->alpha);

   coords.vertices      = 4;
   coords.vertex        = NULL;
   coords.tex_coord     = uv;
   coords.lut_tex_coord = NULL;
   coords.color         = color;
   draw.pos             = VIDEO_POS_PACK((int)(sm->left + x + 0.5f),
         (int)VIDEO_SCALE_H(dims) - (int)(y + h + 0.5f));
   draw.dims            = VIDEO_SCALE_PACK((unsigned)(w + 0.5f),
         (unsigned)(h + 0.5f));
   draw.coords          = &coords;
   draw.matrix_data     = &mymat;
   draw.texture         = t->texture;
   draw.pipeline_id     = 0;
   draw.scale_factor    = 1.0f;
   draw.rotation        = 0.0f;

   gfx_display_blend_begin(dispctx, userdata);
   if (!dispctx->handles_transform)
      gfx_display_rotate_z(p_disp, &mymat, 1.0f, 0.0f, userdata);
   gfx_display_draw(dispctx, &draw, userdata, dims);
   gfx_display_blend_end(dispctx, userdata);
}

/* Box art from @x to the box's right edge, @h high, less off the top,
 * where a cover has its name */
static void simple_art_draw(simple_handle_t *sm, gfx_display_t *p_disp,
      void *userdata, unsigned dims, float x, float h)
{
   if (     sm->rec && retro_atomic_load_acquire_int(&sm->art.status)
         == GFX_THUMBNAIL_STATUS_AVAILABLE)
      simple_rec_add(sm->rec, SIMPLE_OP_ART, x, 0.0f, 0.0f, h, NULL, 0, 0,
            0, NULL);
   simple_tex_draw(sm, p_disp, userdata, dims, &sm->art, x, 0.0f,
         sm->box_w - x, h, 0.3f);
}

/* Cover @c of shelf @k, or with @k past the shelves a list row's */
static gfx_thumbnail_t *simple_cover_thumb(simple_handle_t *sm,
      unsigned k, unsigned c)
{
   if (k < SIMPLE_SHELVES)
      return c < SIMPLE_SHELF_COVERS ? &sm->covers[k][c].thumb : NULL;
   if (k == SIMPLE_SHELVES)
      return c < SIMPLE_ROW_ARTS ? &sm->row_art[c].thumb : NULL;
   /* A system card's fan, a cover each past that */
   k -= SIMPLE_SHELVES + 1;
   if (k == SIMPLE_FAN)
      return c < ARRAY_SIZE(sm->setup_art) ? &sm->setup_art[c] : NULL;
   return (k < SIMPLE_FAN && c < SIMPLE_SYS_CARDS)
      ? &sm->sys_cards[c].thumb[k] : NULL;
}

/* That cover's art, if it has come */
static void simple_cover_draw(simple_handle_t *sm, gfx_display_t *p_disp,
      void *userdata, unsigned dims, unsigned k, unsigned c,
      float x, float y, float w, float h)
{
   gfx_thumbnail_t *t = simple_cover_thumb(sm, k, c);
   if (!t)
      return;
   if (     sm->rec && retro_atomic_load_acquire_int(&t->status)
         == GFX_THUMBNAIL_STATUS_AVAILABLE)
      simple_rec_add(sm->rec, SIMPLE_OP_COVER, x, y, w, h, NULL, 0, k, c,
            NULL);
   simple_tex_draw(sm, p_disp, userdata, dims, t, x, y, w, h, 0.0f);
}

/* Corner @c (top left, top right, bottom left, bottom right) of a box
 * at @x, @y, @r wide, in @color: what is outside its curve */
static void simple_corner(simple_handle_t *sm, gfx_display_t *p_disp,
      void *userdata, unsigned dims, unsigned c, float x, float y, float r,
      uint32_t color)
{
   int i;
   gfx_display_ctx_draw_t draw;
   struct video_coords coords;
   math_matrix_4x4 mymat;
   float col[16];
   float uv[8];
   static const float base[8]        = { 0, 1, 1, 1, 0, 0, 1, 0 };
   gfx_display_ctx_driver_t *dispctx = p_disp->dispctx;
   const float *def                  = NULL;

   uintptr_t tex                     = (c & SIMPLE_CORNER_IN)
      ? sm->corner_in_tex : sm->corner_tex;

   if (!dispctx || !tex || r < 1.0f)
      return;
   if (sm->rec)
      simple_rec_add(sm->rec, SIMPLE_OP_CORNER, x, y, r, r, &color, 1, c,
            0, NULL);
   if (dispctx->get_default_tex_coords)
      def = dispctx->get_default_tex_coords();
   if (!def)
      def = base;
   for (i = 0; i < 4; i++)
   {
      uv[i * 2]     = (c & 1) ? 1.0f - def[i * 2]     : def[i * 2];
      uv[i * 2 + 1] = (c & 2) ? 1.0f - def[i * 2 + 1] : def[i * 2 + 1];
      simple_color(col, i, color);
   }
   coords.vertices      = 4;
   coords.vertex        = NULL;
   coords.tex_coord     = uv;
   coords.lut_tex_coord = NULL;
   coords.color         = col;
   draw.pos             = VIDEO_POS_PACK((int)(sm->left + x + 0.5f),
         (int)VIDEO_SCALE_H(dims) - (int)(y + r + 0.5f));
   draw.dims            = VIDEO_SCALE_PACK((unsigned)(r + 0.5f),
         (unsigned)(r + 0.5f));
   draw.coords          = &coords;
   draw.matrix_data     = &mymat;
   draw.texture         = tex;
   draw.pipeline_id     = 0;
   draw.scale_factor    = 1.0f;
   draw.rotation        = 0.0f;
   gfx_display_blend_begin(dispctx, userdata);
   if (!dispctx->handles_transform)
      gfx_display_rotate_z(p_disp, &mymat, 1.0f, 0.0f, userdata);
   gfx_display_draw(dispctx, &draw, userdata, dims);
   gfx_display_blend_end(dispctx, userdata);
}

/* Rounds a box @r dp in the corners, with @bg, the colour behind it */
static void simple_round(simple_handle_t *sm, gfx_display_t *p_disp,
      void *userdata, unsigned dims, float x, float y, float w, float h,
      float r, uint32_t bg)
{
   r *= sm->scale;
   if (r * 2.0f > w)
      r = w * 0.5f;
   if (r * 2.0f > h)
      r = h * 0.5f;
   r = (float)(int)(r + 0.5f);
   simple_corner(sm, p_disp, userdata, dims, 0, x, y, r, bg);
   simple_corner(sm, p_disp, userdata, dims, 1, x + w - r, y, r, bg);
   simple_corner(sm, p_disp, userdata, dims, 2, x, y + h - r, r, bg);
   simple_corner(sm, p_disp, userdata, dims, 3, x + w - r, y + h - r, r,
         bg);
}

/* A box @r dp round in the corners, over anything: simple_round() needs one
 * colour behind it. On whole pixels, so that its parts meet. */
static void simple_round_quad(simple_handle_t *sm, gfx_display_t *p_disp,
      void *userdata, unsigned dims, float x, float y, float w, float h,
      float r, uint32_t color)
{
   float x1 = (float)(int)(x + w + 0.5f);
   float y1 = (float)(int)(y + h + 0.5f);

   x = (float)(int)(x + 0.5f);
   y = (float)(int)(y + 0.5f);
   w = x1 - x;
   h = y1 - y;
   r = (float)(int)(r * sm->scale + 0.5f);
   if (!sm->corner_in_tex || r < 1.0f || r * 2.0f > w || r * 2.0f > h)
   {
      simple_quad(sm, p_disp, userdata, dims, x, y, w, h, color);
      return;
   }
   simple_quad(sm, p_disp, userdata, dims, x + r, y, w - 2.0f * r, r, color);
   simple_quad(sm, p_disp, userdata, dims, x, y + r, w, h - 2.0f * r, color);
   simple_quad(sm, p_disp, userdata, dims, x + r, y1 - r, w - 2.0f * r, r,
         color);
   simple_corner(sm, p_disp, userdata, dims, SIMPLE_CORNER_IN, x, y, r,
         color);
   simple_corner(sm, p_disp, userdata, dims, SIMPLE_CORNER_IN | 1, x1 - r, y,
         r, color);
   simple_corner(sm, p_disp, userdata, dims, SIMPLE_CORNER_IN | 2, x, y1 - r,
         r, color);
   simple_corner(sm, p_disp, userdata, dims, SIMPLE_CORNER_IN | 3, x1 - r,
         y1 - r, r, color);
}

static void simple_corner_free(simple_handle_t *sm)
{
   if (sm->corner_tex)
      video_driver_texture_unload(&sm->corner_tex);
   if (sm->corner_in_tex)
      video_driver_texture_unload(&sm->corner_in_tex);
   sm->corner_tex    = 0;
   sm->corner_in_tex = 0;
}

/* The mask: clear inside a quarter circle about its bottom right,
 * the rest solid, smoothed along the curve. And the other way round. */
static void simple_corner_load(simple_handle_t *sm)
{
   int x, y, in;
   struct texture_image ti;
   const int n = SIMPLE_CORNER_TEX;
   uint32_t *px;

   simple_corner_free(sm);
   if (!(px = (uint32_t*)malloc(n * n * sizeof(*px))))
      return;
   for (in = 0; in < 2; in++)
   {
      for (y = 0; y < n; y++)
         for (x = 0; x < n; x++)
         {
            float dx = (float)n - (float)x - 0.5f;
            float dy = (float)n - (float)y - 0.5f;
            float a  = (float)sqrt(dx * dx + dy * dy) - (float)n + 0.5f;
            a        = a < 0.0f ? 0.0f : (a > 1.0f ? 1.0f : a);
            if (in)
               a     = 1.0f - a;
            px[y * n + x] = ((uint32_t)(a * 255.0f + 0.5f) << 24) | 0xFFFFFFu;
         }
      memset(&ti, 0, sizeof(ti));
      ti.pixels        = px;
      ti.width         = n;
      ti.height        = n;
      ti.supports_rgba = true;
      video_driver_texture_load(&ti, TEXTURE_FILTER_LINEAR,
            in ? &sm->corner_in_tex : &sm->corner_tex);
   }
   free(px);
}

/* Draws @r again @dx to the right, its alpha times @a */
static void simple_replay(simple_handle_t *sm, gfx_display_t *p_disp,
      void *userdata, unsigned dims, const simple_rec_t *r, float dx,
      float a)
{
   size_t i;
   float left = sm->left;
   sm->left  += dx;
   sm->rec    = NULL;
   for (i = 0; i < r->n; i++)
   {
      const simple_op_t *op = &r->ops[i];
      switch (op->kind)
      {
         case SIMPLE_OP_QUAD:
            simple_quad(sm, p_disp, userdata, dims, op->x, op->y, op->w,
                  op->h, simple_fade(op->c[0], a));
            break;
         case SIMPLE_OP_GRAD:
            simple_grad_rect(sm, p_disp, userdata, dims, op->x, op->y,
                  op->w, op->h, simple_fade(op->c[0], a),
                  simple_fade(op->c[1], a), simple_fade(op->c[2], a),
                  simple_fade(op->c[3], a));
            break;
         case SIMPLE_OP_TEXT:
            if (r->str)
               simple_text(sm, (enum simple_font)op->font, r->str + op->str,
                     op->x, op->y, dims, simple_fade(op->c[0], a),
                     (enum text_alignment)op->align);
            break;
         case SIMPLE_OP_ART:
            {
               float art_a    = sm->art.alpha;
               sm->art.alpha *= a;
               simple_art_draw(sm, p_disp, userdata, dims, op->x, op->h);
               sm->art.alpha  = art_a;
            }
            break;
         case SIMPLE_OP_CORNER:
            simple_corner(sm, p_disp, userdata, dims, op->font, op->x,
                  op->y, op->w, simple_fade(op->c[0], a));
            break;
         case SIMPLE_OP_COVER:
            {
               gfx_thumbnail_t *t = simple_cover_thumb(sm, op->font,
                     op->align);
               float cover_a;
               if (!t)
                  break;
               cover_a            = t->alpha;
               t->alpha          *= a;
               simple_cover_draw(sm, p_disp, userdata, dims, op->font,
                     op->align, op->x, op->y, op->w, op->h);
               t->alpha           = cover_a;
            }
            break;
      }
   }
   sm->left = left;
}

/* The page's grey over whatever is behind, clear at the top and solid
 * at the bottom, so it has no edge. Over art, dark enough that text is
 * 4.5:1 on a white cover: from Continue down, and behind the top line.
 * Art at the right of a wide band fades into the grey at its left. */
static void simple_band_fade(simple_handle_t *sm,
      gfx_display_t *p_disp, void *userdata, unsigned dims, float h)
{
   bool art       = simple_art_on(sm);
   float x        = simple_art_left(sm);
   float h1       = (float)(int)(art
         ? (sm->m->cont_label_y - 12.0f) * sm->scale : h * 0.45f);
   uint32_t clear = SIMPLE_COL_BG & 0xFFFFFF00;
   uint32_t most  = clear | ((art && x < 1.0f) ? 0xE6 : 0xBF);
   if (art)
   {
      simple_grad_quad(sm, p_disp, userdata, dims, 0.0f,
            sm->m->header_y * 3.0f * sm->scale,
            clear | 0xCC, clear | 0xCC, clear, clear);
      if (x >= 1.0f)
         simple_grad_rect(sm, p_disp, userdata, dims, x, 0.0f,
               (sm->box_w - x) * 0.6f, h,
               SIMPLE_COL_BG, clear, SIMPLE_COL_BG, clear);
   }
   simple_grad_quad(sm, p_disp, userdata, dims, 0.0f, h1,
         clear, clear, most, most);
   simple_grad_quad(sm, p_disp, userdata, dims, h1, h - h1, most, most,
         SIMPLE_COL_BG, SIMPLE_COL_BG);
}

static bool simple_is_more(const char *label)
{
   return label && (
         string_is_equal(label, MENU_ENUM_LABEL_SIMPLE_ALL_SETTINGS_STR)
      || string_is_equal(label, MENU_ENUM_LABEL_SIMPLE_GAMES_MORE_STR)
      || string_is_equal(label, MENU_ENUM_LABEL_SIMPLE_PLAYING_MORE_STR)
      || string_is_equal(label, MENU_ENUM_LABEL_SIMPLE_CONTROLS_MORE_STR)
      || string_is_equal(label, MENU_ENUM_LABEL_SIMPLE_SCREEN_MORE_STR)
      || string_is_equal(label, MENU_ENUM_LABEL_SIMPLE_SOUND_MORE_STR)
      || string_is_equal(label, MENU_ENUM_LABEL_SIMPLE_SAVING_MORE_STR)
      || string_is_equal(label, MENU_ENUM_LABEL_SIMPLE_LIBRARY_MORE_STR)
      || string_is_equal(label, MENU_ENUM_LABEL_SIMPLE_ACCOUNTS_MORE_STR)
      || string_is_equal(label, MENU_ENUM_LABEL_SIMPLE_INTERFACE_MORE_STR)
      || string_is_equal(label, MENU_ENUM_LABEL_SIMPLE_DOWNLOADS_MORE_STR));
}

static rarch_setting_t *simple_row_setting(const file_list_t *list,
      size_t i)
{
   menu_file_list_cbs_t *cbs = (list && i < list->size)
      ? (menu_file_list_cbs_t*)list->list[i].actiondata : NULL;
   return cbs ? cbs->setting : NULL;
}

static void simple_log(const char *fmt, ...)
{
#if SIMPLE_DEBUG
   va_list ap;
   va_start(ap, fmt);
   __android_log_vprint(ANDROID_LOG_INFO, "RASimple", fmt, ap);
   va_end(ap);
#else
   (void)fmt;
#endif
}

static const char *simple_action_name(enum menu_action action)
{
   switch (action)
   {
      case MENU_ACTION_UP:     return "up";
      case MENU_ACTION_DOWN:   return "down";
      case MENU_ACTION_LEFT:   return "left";
      case MENU_ACTION_RIGHT:  return "right";
      case MENU_ACTION_OK:     return "ok";
      case MENU_ACTION_CANCEL: return "cancel";
      case MENU_ACTION_INFO:   return "info";
      case MENU_ACTION_SELECT: return "select";
      case MENU_ACTION_START:  return "start";
      default:                 break;
   }
   return "other";
}

/* Keeps the name and description of row @i for its option list */
static void simple_keep_options(simple_handle_t *sm, size_t i)
{
   struct menu_state *menu_st = menu_state_get_ptr();
   menu_entry_t *e            = &sm->log_entry;
   const file_list_t *list    = menu_st->entries.list
      ? MENU_LIST_GET_SELECTION(menu_st->entries.list, 0) : NULL;
   rarch_setting_t *setting   = simple_row_setting(list, i);

   sm->kb_label[0] = '\0';
   if (sm->is_home || !setting)
      return;
   MENU_ENTRY_INITIALIZE((*e));
   e->flags |= MENU_ENTRY_FLAG_RICH_LABEL_ENABLED
             | MENU_ENTRY_FLAG_SUBLABEL_ENABLED;
   menu_entry_get(e, 0, i, NULL, true);
   snprintf(sm->opt_path, sizeof(sm->opt_path), "%d",
         (int)setting->enum_idx);
   strlcpy(sm->opt_title, e->rich_label[0] ? e->rich_label : e->path,
         sizeof(sm->opt_title));
   strlcpy(sm->opt_desc, e->sublabel, sizeof(sm->opt_desc));
   /* Rows without one bound: the setting's own, kept between its id and
    * its name */
   if (     !sm->opt_desc[0] && setting->short_description
         && setting->enum_idx != MSG_UNKNOWN
         && string_is_equal(setting->short_description, msg_hash_to_str(
               (enum msg_hash_enums)(setting->enum_idx + 2))))
   {
      const char *desc = msg_hash_to_str(
            (enum msg_hash_enums)(setting->enum_idx + 1));
      if (desc && !string_is_equal(desc, "null"))
         strlcpy(sm->opt_desc, desc, sizeof(sm->opt_desc));
   }
   simple_upper(sm->kb_label, sm->opt_title, sizeof(sm->kb_label));
}

#ifdef HAVE_CONFIGFILE
/* Whether one of two lists is open, at any level */
static bool simple_on_stack(const file_list_t *stack,
      enum msg_hash_enums a, enum msg_hash_enums b)
{
   size_t i;
   for (i = 0; stack && i < stack->size; i++)
      if (     string_is_equal(stack->list[i].label, msg_hash_to_str(a))
            || string_is_equal(stack->list[i].label, msg_hash_to_str(b)))
         return true;
   return false;
}

/* Leaving the Game menu's Controls or Screen with settings changed asks
 * what they are for. Any way out of the question is Just for now. */
static bool simple_keep(simple_handle_t *sm)
{
   struct menu_state *menu_st = menu_state_get_ptr();
   const file_list_t *stack   = menu_st->entries.list
      ? MENU_LIST_GET(menu_st->entries.list, 0) : NULL;
   bool playing               =
         (runloop_get_flags() & RUNLOOP_FLAG_CORE_RUNNING)
      && !retroarch_ctl(RARCH_CTL_IS_DUMMY_CORE, NULL)
      && config_get_ptr()->uints.menu_layout == MENU_LAYOUT_SIMPLE;
   bool on_page               = simple_on_stack(stack,
         MENU_ENUM_LABEL_DEFERRED_SIMPLE_GAME_CONTROLS_LIST,
         MENU_ENUM_LABEL_DEFERRED_SIMPLE_GAME_SCREEN_LIST);

   if (!config_keep_active())
   {
      sm->keep_asked = false;
      if (playing && on_page)
         config_keep_begin();
      return false;
   }
   if (on_page)
      return false;
   if (!playing)
   {
      /* The game has closed, which read retroarch.cfg again */
      config_keep_end(false);
      return false;
   }
   if (simple_on_stack(stack, MENU_ENUM_LABEL_DEFERRED_SIMPLE_KEEP_LIST,
            MENU_ENUM_LABEL_DEFERRED_SIMPLE_KEEP_LIST))
      return false;
   if (sm->keep_asked)
   {
      menu_cbs_simple_keep_none();
      return false;
   }
   if (!config_keep_changes())
   {
      config_keep_end(false);
      return false;
   }
   sm->keep_asked = true;
   generic_action_ok_displaylist_push("", NULL,
         MENU_ENUM_LABEL_DEFERRED_SIMPLE_KEEP_LIST_STR, 0,
         menu_st->selection_ptr, 0, ACTION_OK_DL_SIMPLE_KEEP_LIST);
   return true;
}

static void simple_home_save(void)
{
   const char *msg;
   unsigned ret = config_home_save();
   if (!(ret & (CONFIG_HOME_FAILED | CONFIG_HOME_OWN)))
      return;
   msg = msg_hash_to_str((ret & CONFIG_HOME_FAILED)
         ? MENU_ENUM_LABEL_VALUE_SIMPLE_KEEP_FAILED
         : MENU_ENUM_LABEL_VALUE_SIMPLE_HOME_OWN);
   runloop_msg_queue_push(msg, strlen(msg), 1, 180, true, NULL,
         MESSAGE_QUEUE_ICON_DEFAULT, (ret & CONFIG_HOME_FAILED)
         ? MESSAGE_QUEUE_CATEGORY_ERROR : MESSAGE_QUEUE_CATEGORY_INFO);
}

/* Changes made outside the Game menu are for every game. With settings of
 * the game's own in use, they are saved one page at a time. */
static void simple_home(simple_handle_t *sm)
{
   struct menu_state *menu_st = menu_state_get_ptr();
   const file_list_t *stack   = menu_st->entries.list
      ? MENU_LIST_GET(menu_st->entries.list, 0) : NULL;
   size_t depth               = stack ? stack->size : 0;
   bool own                   =
         (runloop_get_flags() & RUNLOOP_FLAG_OVERRIDES_ACTIVE) != 0;
   bool home                  = own && depth > 0 && !config_keep_active()
      && config_get_ptr()->uints.menu_layout == MENU_LAYOUT_SIMPLE
      && !simple_on_stack(stack, MENU_ENUM_LABEL_CONTENT_SETTINGS,
            MENU_ENUM_LABEL_DEFERRED_SIMPLE_KEEP_LIST);

   if (!config_home_active())
   {
      if (home)
         config_home_begin();
   }
   else if (!own)
      config_home_end();
   else if (!home || depth != sm->home_depth)
   {
      simple_home_save();
      if (!home)
         config_home_end();
   }
   sm->home_depth = depth;
}
#endif

static bool simple_detail_is_fav(void);
static float simple_shelf_step(const simple_handle_t *sm);
static float simple_shelf_max(const simple_handle_t *sm, int k);
static bool simple_is_shelf(const simple_handle_t *sm, size_t i);
static bool simple_is_card(const simple_handle_t *sm, size_t i);
static void simple_entry_rect(const simple_handle_t *sm, size_t i,
      float *top, float *h);
static float simple_view_top(const simple_handle_t *sm);
static float simple_rows_bottom(const simple_handle_t *sm, unsigned dims);
static int simple_open_cover(simple_handle_t *sm, size_t row,
      unsigned cover);

/* Focus on cover @c of the shelf at row @i, scrolled into view */
static void simple_cover_focus(simple_handle_t *sm, size_t i, unsigned c)
{
   int k      = sm->row_shelf[i];
   float step = simple_shelf_step(sm);
   float to   = sm->shelf_keyed[k] ? sm->shelf_to[k] : sm->shelf_x[k];
   float max  = simple_shelf_max(sm, k);
   float left = (float)c * step;
   float wide = sm->box_w - 2.0f * SIMPLE_GUTTER * sm->scale;
   float cw   = SIMPLE_COVER_W * (sm->gamepad ? 0.6f : 1.0f) * sm->scale;

   if (to > left)
      to = left;
   if (to < left + cw - wide)
      to = left + cw - wide;
   if (to > max)
      to = max;
   if (to < 0.0f)
      to = 0.0f;
   sm->shelf_v[k]     = 0.0f;
   sm->shelf_to[k]    = to;
   sm->shelf_keyed[k] = true;
   sm->cover_row      = i;
   sm->cover_at       = c;
   sm->keys           = true;
   /* The page may have been scrolled away from the row by touch */
   sm->last_selection = (size_t)-1;
}

/* A shelf is two stops, its header and then its covers, on one row of
 * the list. Returns true if @action was for them. */
static bool simple_shelf_action(simple_handle_t *sm, menu_entry_t *entry,
      size_t i, enum menu_action action, int *ret)
{
   bool shelf  = simple_is_shelf(sm, i);
   bool covers = shelf && sm->cover_row == i;

   *ret = 0;
   switch (action)
   {
      case MENU_ACTION_DOWN:
         if (shelf && !covers)
         {
            simple_cover_focus(sm, i, 0);
            return true;
         }
         break;
      case MENU_ACTION_UP:
         if (covers)
         {
            sm->cover_row      = (size_t)-1;
            sm->last_selection = (size_t)-1;
            return true;
         }
         break;
      case MENU_ACTION_LEFT:
         if (covers && sm->cover_at > 0)
            simple_cover_focus(sm, i, sm->cover_at - 1);
         return covers;
      case MENU_ACTION_RIGHT:
         if (covers && sm->cover_at + 1 < sm->n_covers[sm->row_shelf[i]])
            simple_cover_focus(sm, i, sm->cover_at + 1);
         return covers;
      case MENU_ACTION_OK:
      case MENU_ACTION_SELECT:
         if (covers)
            *ret = simple_open_cover(sm, i, sm->cover_at);
         return covers;
      default:
         return false;
   }

   /* Up from the row under a shelf is to its covers */
   sm->cover_row = (size_t)-1;
   *ret          = generic_menu_entry_action(sm, entry, i, action);
   {
      size_t now = menu_state_get_ptr()->selection_ptr;
      if (action == MENU_ACTION_UP && now < i && simple_is_shelf(sm, now))
         simple_cover_focus(sm, now, 0);
   }
   return true;
}

static int simple_entry_action(void *userdata, menu_entry_t *entry,
      size_t i, enum menu_action action)
{
   simple_handle_t *sm = (simple_handle_t*)userdata;

#ifdef HAVE_CONFIGFILE
   if (sm && action == MENU_ACTION_NOOP)
   {
      simple_home(sm);
      if (simple_keep(sm))
         return 0;
   }
#endif
   /* Taps never move the selection so */
   if (sm && (action == MENU_ACTION_UP || action == MENU_ACTION_DOWN))
   {
      sm->keys       = true;
      sm->cycle_wait = SIMPLE_CYCLE_START;
   }
   if (sm && sm->games)
   {
      int ret;
      if (simple_shelf_action(sm, entry, i, action, &ret))
         return ret;
   }
   /* Left and right on a shelf's header scroll it by a cover */
   if (     sm && sm->games && i < SIMPLE_SHELVES && sm->row_shelf[i] >= 0
         && (action == MENU_ACTION_LEFT || action == MENU_ACTION_RIGHT))
   {
      int k      = sm->row_shelf[i];
      float step = simple_shelf_step(sm);
      float from = sm->shelf_keyed[k] ? sm->shelf_to[k] : sm->shelf_x[k];
      float to   = (float)(int)(from / step + 0.5f) * step
         + (action == MENU_ACTION_RIGHT ? step : -step);
      float max  = simple_shelf_max(sm, k);
      /* The end may fall between two covers */
      if (to > max)
         to = (from < max - 0.5f) ? max : from;
      if (to < 0.0f)
         to = 0.0f;
      sm->shelf_v[k]     = 0.0f;
      sm->shelf_to[k]    = to;
      sm->shelf_keyed[k] = true;
      sm->keys           = true;
      return 0;
   }
   /* A game's Favorite row turns it on and off */
   if (     sm && sm->detail
         && (action == MENU_ACTION_OK || action == MENU_ACTION_SELECT))
   {
      struct menu_state *menu_st = menu_state_get_ptr();
      file_list_t *list          = menu_st->entries.list
         ? MENU_LIST_GET_SELECTION(menu_st->entries.list, 0) : NULL;
      if (     list && i < list->size
            && string_is_equal(list->list[i].label,
               MENU_ENUM_LABEL_ADD_TO_FAVORITES_PLAYLIST_STR))
      {
         int ret = 0;
         if (sm->detail_fav)
            menu_cbs_simple_favorite_remove();
         else
            ret = generic_menu_entry_action(userdata, entry, i, action);
         sm->detail_fav = simple_detail_is_fav();
         return ret;
      }
   }
   /* Systems' grid: up and down a row of cards, left and right across */
   if (     sm && sm->setup
         && (action == MENU_ACTION_UP || action == MENU_ACTION_DOWN
            || action == MENU_ACTION_OK || action == MENU_ACTION_SELECT))
   {
      float top, h;
      float view_t = simple_view_top(sm);
      float bottom = simple_rows_bottom(sm, sm->dims);
      float step   = (bottom - view_t) * 0.5f;
      simple_entry_rect(sm, i, &top, &h);
      /* A page too long for its rows to show scrolls to them, and from
       * the first back up to its top */
      if (action != MENU_ACTION_UP && top >= bottom - h * 0.5f)
      {
         float by      = top + h - bottom;
         sm->scroll_y += (action != MENU_ACTION_DOWN || by < step)
            ? by : step;
         return 0;
      }
      if (     action == MENU_ACTION_UP && sm->scroll_y > 0.5f
            && (!i || simple_is_card(sm, i)))
      {
         sm->scroll_y -= step;
         if (sm->scroll_y < 0.0f)
            sm->scroll_y = 0.0f;
         return 0;
      }
      if (     simple_is_card(sm, i)
            && (action == MENU_ACTION_UP || action == MENU_ACTION_DOWN))
      {
         if (     action == MENU_ACTION_DOWN
               && sm->card_end < MENU_LIST_GET_SELECTION(
                  menu_state_get_ptr()->entries.list, 0)->size)
            menu_state_get_ptr()->selection_ptr = sm->card_end;
         return 0;
      }
   }
   if (     sm && (sm->systems || sm->setup)
         && i >= sm->card_from && i < sm->card_end)
   {
      size_t col = (i - sm->card_from) % 2;
      size_t to  = i;
      switch (action)
      {
         case MENU_ACTION_UP:
            if (i >= sm->card_from + 2)
               to = i - 2;
            else if (sm->card_from > 0)
               to = sm->card_from - 1;
            break;
         case MENU_ACTION_DOWN:
            if (i + 2 < sm->card_end)
               to = i + 2;
            else if (col == 0 && i + 1 < sm->card_end)
               to = i + 1;
            else if (sm->card_end < sm->cards_size)
               to = sm->card_end;
            break;
         case MENU_ACTION_LEFT:
            if (col == 1)
               to = i - 1;
            break;
         case MENU_ACTION_RIGHT:
            if (col == 0 && i + 1 < sm->card_end)
               to = i + 1;
            break;
         default:
            to = (size_t)-1;
            break;
      }
      if (to != (size_t)-1)
      {
         sm->keys                            = true;
         menu_state_get_ptr()->selection_ptr = to;
         return 0;
      }
   }
   if (sm && (action == MENU_ACTION_OK || action == MENU_ACTION_SELECT))
      simple_keep_options(sm, i);

   /* NOOP comes every frame */
   if (SIMPLE_DEBUG && sm && action != MENU_ACTION_NOOP)
   {
      menu_entry_t *e = &sm->log_entry;
      MENU_ENTRY_INITIALIZE((*e));
      e->flags |= MENU_ENTRY_FLAG_RICH_LABEL_ENABLED;
      menu_entry_get(e, 0, i, NULL, true);
      simple_log("action %s(%d) %u \"%s\"", simple_action_name(action),
            (int)action, (unsigned)i,
            e->rich_label[0] ? e->rich_label : e->path);
   }
   return generic_menu_entry_action(userdata, entry, i, action);
}

static float simple_number_get(const rarch_setting_t *setting)
{
   switch (setting->type)
   {
      case ST_FLOAT:
         return *setting->value.target.fraction;
      case ST_INT:
         return (float)*setting->value.target.integer;
      default:
         break;
   }
   return (float)setting_uint_get(setting);
}

/* A number with a range opens to a slider; other values step. Named
 * options are ranged integers too, and can start with a digit ("90 deg",
 * "4:3"), so an integer's text has to start with its value. */
static bool simple_is_number(const rarch_setting_t *setting,
      const char *value)
{
   const char *v = value;
   if (v && (*v == '-' || *v == '+'))
      v++;
   if (!v || *v < '0' || *v > '9')
      return false;
   if (!setting || !(setting->flags & SD_FLAG_HAS_RANGE)
         || setting->step <= 0.0f || setting->max <= setting->min)
      return false;
   if (setting->type == ST_FLOAT)
      return true;
   if (setting->type != ST_UINT && setting->type != ST_INT)
      return false;
   return     setting->ui_type != ST_UI_TYPE_UINT_COMBOBOX
           && setting->ui_type != ST_UI_TYPE_UINT_RADIO_BUTTONS
           && (setting->max - setting->min) / setting->step <= 400.0f
           && (float)strtol(value, NULL, 10) == simple_number_get(setting);
}

static bool simple_is_choice(const rarch_setting_t *setting,
      const char *value)
{
   if (!setting || simple_is_number(setting, value))
      return false;
   return    setting->type == ST_UINT || setting->type == ST_INT
          || setting->type == ST_FLOAT
          || setting->type == ST_STRING_OPTIONS;
}

#define SIMPLE_OPTIONS_STEP 5      /* as many step with a tap */
#define SIMPLE_OPTIONS_MAX  200

/* How many options a choice has; 0 is more than a list can show */
static unsigned simple_options(const rarch_setting_t *setting)
{
   float n;
   if (setting->type == ST_STRING_OPTIONS)
   {
      unsigned c    = 1;
      const char *p = setting->aux.values;
      if (!p)
         return 0;
      for (; *p; p++)
         if (*p == '|')
            c++;
      return c;
   }
   if (     (setting->type != ST_UINT && setting->type != ST_INT)
         || !(setting->flags & SD_FLAG_ENFORCE_MAXRANGE))
      return 0;
   n = (setting->max - ((setting->flags & SD_FLAG_ENFORCE_MINRANGE)
            ? setting->min : 0.0f))
      / (setting->step < 1.0f ? 1.0f : setting->step) + 1.0f;
   return (n < 1.0f || n > (float)SIMPLE_OPTIONS_MAX) ? 0 : (unsigned)n;
}

/* Moves a number to @frac of its range a step at a time, so every
 * handler the setting has runs as it would for left and right */
static void simple_number_set(rarch_setting_t *setting, unsigned type,
      float frac)
{
   int n;
   float target;
   if (frac < 0.0f)
      frac = 0.0f;
   if (frac > 1.0f)
      frac = 1.0f;
   target = setting->min + frac * (setting->max - setting->min);
   n      = (int)((target - simple_number_get(setting)) / setting->step
         + (target >= simple_number_get(setting) ? 0.5f : -0.5f));
   while (n > 0)
   {
      menu_action_handle_setting(setting, type, MENU_ACTION_RIGHT, false);
      n--;
   }
   while (n < 0)
   {
      menu_action_handle_setting(setting, type, MENU_ACTION_LEFT, false);
      n++;
   }
}

/* Top and height of entry @i, in pixels */
/* A More row is drawn as a section's label, as far from the row above as
 * the others; its row is taller than theirs, to be tapped */
static float simple_more_gap(const simple_handle_t *sm)
{
   return sm->head_gap + sm->head_h - sm->m->list_row * sm->scale;
}

/* Shelves are smaller in gamepad mode's short box */
static float simple_shelf_k(const simple_handle_t *sm)
{
   return sm->gamepad ? 0.6f : 1.0f;
}

static bool simple_is_shelf(const simple_handle_t *sm, size_t i)
{
   return sm->games && i < SIMPLE_SHELVES && sm->row_shelf[i] >= 0;
}

/* With no games, Add Folder under START HERE, with a line of copy */
static bool simple_is_start(const simple_handle_t *sm, size_t i)
{
   return (sm->games_empty || sm->add_page) && i == 0;
}

static float simple_start_line(const simple_handle_t *sm)
{
   return sm->m->font[SIMPLE_FONT_FULL] * 1.2f;
}

/* The heading over the start, which Add Folder's page does without, and
 * the height of what is under it, in pixels */
static float simple_start_head(const simple_handle_t *sm)
{
   return sm->games_empty ? SIMPLE_SHELF_HEAD * simple_shelf_k(sm)
      * sm->scale : 0.0f;
}

static float simple_start_h(const simple_handle_t *sm)
{
   return ((SIMPLE_START_COPY + SIMPLE_START_BELOW) * simple_shelf_k(sm)
         + (float)sm->start_lines * simple_start_line(sm)) * sm->scale;
}

/* A shelf or the start: a heading line over a tall block */
static bool simple_is_block(const simple_handle_t *sm, size_t i)
{
   return simple_is_shelf(sm, i) || simple_is_start(sm, i);
}

/* Height of Games row @i in pixels: a shelf's has its covers */
static float simple_games_row_h(const simple_handle_t *sm, size_t i)
{
   if (simple_is_shelf(sm, i))
      return (SIMPLE_SHELF_HEAD + SIMPLE_SHELF_ABOVE + SIMPLE_COVER_H
            + SIMPLE_SHELF_BELOW) * simple_shelf_k(sm)
         * sm->scale;
   if (simple_is_start(sm, i))
      return simple_start_head(sm) + simple_start_h(sm);
   return sm->m->list_row * sm->scale;
}

/* How far Games row @i is below the first, with the gap after the
 * shelves; gaps count only above rows before @end */
static float simple_games_off(const simple_handle_t *sm, size_t i,
      size_t end)
{
   size_t j;
   float y = 0.0f;
   for (j = 0; j < i; j++)
      y += simple_games_row_h(sm, j);
   for (j = 1; j <= i && j < end; j++)
      if (!simple_is_block(sm, j) && simple_is_block(sm, j - 1))
         y += SIMPLE_SHELF_END * simple_shelf_k(sm) * sm->scale;
   return y;
}

/* A question, a system's or a card's size next to a phone page's */
static float simple_setup_k(const simple_handle_t *sm)
{
   return sm->gamepad ? 0.5f : 1.0f;
}

/* Systems' cards are smaller in gamepad mode's short box */
static float simple_sys_k(const simple_handle_t *sm)
{
   return sm->gamepad ? 0.7f : 1.0f;
}

static bool simple_is_card(const simple_handle_t *sm, size_t i)
{
   return (sm->systems || sm->setup)
      && i >= sm->card_from && i < sm->card_end;
}

/* How far Systems row @i is below the first: rows, then the grid's
 * rows of two cards, then rows again */
static float simple_sys_off(const simple_handle_t *sm, size_t i)
{
   float s      = sm->scale;
   float k      = simple_sys_k(sm);
   float row    = sm->m->list_row * s;
   float card   = (SIMPLE_SYS_H + SIMPLE_SYS_GAP) * k * s;
   size_t cards = sm->card_end - sm->card_from;
   if (i < sm->card_from)
      return (float)i * row;
   if (i < sm->card_end)
      return (float)sm->card_from * row + SIMPLE_SYS_TOP * k * s
         + (float)((i - sm->card_from) / 2) * card;
   return (float)sm->card_from * row + SIMPLE_SYS_TOP * k * s
      + (float)((cards + 1) / 2) * card + (float)(i - sm->card_end) * row;
}

/* A card's left edge and width */
static void simple_card_x(const simple_handle_t *sm, size_t i, float *x,
      float *w)
{
   float s   = sm->scale;
   float gap = SIMPLE_SYS_GAP * simple_sys_k(sm) * s;
   *w        = (sm->box_w - 2.0f * SIMPLE_GUTTER * s - gap) * 0.5f;
   *x        = SIMPLE_GUTTER * s
      + (float)((i - sm->card_from) % 2) * (*w + gap);
}

/* From one cover on a shelf to the next, in pixels */
static float simple_shelf_step(const simple_handle_t *sm)
{
   return (SIMPLE_COVER_W + SIMPLE_COVER_GAP) * simple_shelf_k(sm)
      * sm->scale;
}

/* How far shelf @k scrolls: its last cover to the right gutter */
static float simple_shelf_max(const simple_handle_t *sm, int k)
{
   float s    = sm->scale;
   float x    = SIMPLE_GUTTER * s;
   float gap  = SIMPLE_COVER_GAP * simple_shelf_k(sm) * s;
   float wide = (float)sm->n_covers[k] * simple_shelf_step(sm) - gap;
   float max  = wide - (sm->box_w - 2.0f * x);
   return max > 0.0f ? max : 0.0f;
}

static float simple_shelf_clamp(const simple_handle_t *sm, int k, float v)
{
   float max = simple_shelf_max(sm, k);
   return v < 0.0f ? 0.0f : (v > max ? max : v);
}


/* A touch on a shelf's covers: across, it scrolls them, and a flick
 * carries on; down, the page scrolls as ever */
static void simple_shelf_touch(simple_handle_t *sm)
{
   size_t i;
   float frame_ms = anim_get_ptr()->delta_time;
   float t;
   bool pressed   = (sm->pointer.flags & MENU_INP_PTR_FLG_PRESSED) != 0;
   bool dragged   = (sm->pointer.flags & MENU_INP_PTR_FLG_DRAGGED) != 0;
   float px       = (float)VIDEO_POS_X(sm->pointer.pos) - sm->left;
   float py       = (float)VIDEO_POS_Y(sm->pointer.pos);

   if (frame_ms < 1.0f || frame_ms > 33.3f)
      frame_ms = 16.667f;
   t = frame_ms / 16.667f;
   if (!sm->games)
   {
      sm->shelf_cand = -1;
      sm->shelf_drag = -1;
      return;
   }
   if (pressed && !sm->was_pressed)
   {
      sm->shelf_cand    = -1;
      sm->shelf_decided = false;
      for (i = 0; i < SIMPLE_SHELVES; i++)
      {
         float top, h;
         if (!simple_is_shelf(sm, i))
            continue;
         simple_entry_rect(sm, i, &top, &h);
         if (     py >= top + (SIMPLE_SHELF_HEAD + SIMPLE_SHELF_ABOVE)
                  * simple_shelf_k(sm)
               * sm->scale && py < top + h)
         {
            int k               = sm->row_shelf[i];
            sm->shelf_cand      = k;
            sm->shelf_px0       = px;
            sm->shelf_py0       = py;
            sm->shelf_x0        = sm->shelf_x[k];
            sm->shelf_last_px   = px;
            sm->shelf_track_v   = 0.0f;
            sm->shelf_v[k]      = 0.0f;
            sm->shelf_keyed[k]  = false;
         }
      }
   }
   if (     pressed && dragged && sm->shelf_cand >= 0
         && !sm->shelf_decided)
   {
      float dx = px - sm->shelf_px0;
      float dy = py - sm->shelf_py0;
      sm->shelf_decided = true;
      if ((dx < 0.0f ? -dx : dx) > (dy < 0.0f ? -dy : dy))
         sm->shelf_drag = sm->shelf_cand;
   }
   if (sm->shelf_drag >= 0)
   {
      int k = sm->shelf_drag;
      /* The page does not move, nor carry on, while a shelf does */
      menu_state_get_ptr()->input_state.pointer.y_accel = 0.0f;
      sm->pointer.y_accel                               = 0.0f;
      if (pressed)
      {
         sm->shelf_x[k]       = simple_shelf_clamp(sm, k,
               sm->shelf_x0 - (px - sm->shelf_px0));
         sm->shelf_track_v    = sm->shelf_track_v * 0.6f
            + ((sm->shelf_last_px - px) / t) * 0.4f;
         sm->shelf_last_px    = px;
      }
      else
      {
         sm->shelf_v[k] = sm->shelf_track_v;
         sm->shelf_drag = -1;
      }
   }
   if (!pressed)
      sm->shelf_cand = -1;

   for (i = 0; i < SIMPLE_SHELVES; i++)
   {
      int k = (int)i;
      if (k == sm->shelf_drag)
         continue;
      if (sm->shelf_v[k] > 0.1f || sm->shelf_v[k] < -0.1f)
      {
         float free_x = sm->shelf_x[k] + sm->shelf_v[k] * t;
         float to     = simple_shelf_clamp(sm, k, free_x);
         /* An end stops it */
         sm->shelf_v[k] = (to != free_x) ? 0.0f
            : sm->shelf_v[k] * (float)pow(SIMPLE_SHELF_DECAY, t);
         sm->shelf_x[k] = to;
      }
      else if (sm->shelf_keyed[k])
      {
         float d = sm->shelf_to[k] - sm->shelf_x[k];
         float e = SIMPLE_SHELF_EASE * t;
         if (d < 0.5f && d > -0.5f)
         {
            sm->shelf_x[k]     = sm->shelf_to[k];
            sm->shelf_keyed[k] = false;
         }
         else
            sm->shelf_x[k] += d * (e > 1.0f ? 1.0f : e);
      }
      else
         sm->shelf_x[k] = simple_shelf_clamp(sm, k, sm->shelf_x[k]);
   }
}

static void simple_entry_rect(const simple_handle_t *sm, size_t i,
      float *top, float *h)
{
   const simple_metrics_t *m = sm->m;
   float s                   = sm->scale;

   if (sm->is_home && sm->has_continue)
   {
      if (i == 0)
      {
         /* The art is the row's too, up to the top line */
         float from = MIN(m->list_top, m->cont_label_y - 14.0f);
         *top       = from * s;
         *h         = (m->cont_bottom - from) * s;
      }
      else
      {
         *top = (m->cont_bottom + (float)(i - 1) * m->home_row) * s;
         *h   = m->home_row * s;
      }
      return;
   }
   if (sm->is_home)
   {
      *top = (m->home_top + (float)i * m->home_row) * s;
      *h   = m->home_row * s;
      return;
   }
   if (sm->games)
   {
      *top = m->list_top * s - sm->scroll_y + sm->desc_h
         + simple_games_off(sm, i, i + 1)
         + (i >= sm->more_idx ? simple_more_gap(sm) : 0.0f);
      *h   = simple_games_row_h(sm, i);
      return;
   }
   if (sm->systems)
   {
      *top = m->list_top * s - sm->scroll_y + sm->desc_h
         + simple_sys_off(sm, i)
         + (i >= sm->more_idx ? simple_more_gap(sm) : 0.0f);
      *h   = simple_is_card(sm, i)
         ? SIMPLE_SYS_H * simple_sys_k(sm) * s : m->list_row * s;
      return;
   }
   if (sm->setup)
   {
      bool card = simple_is_card(sm, i);
      *top = m->list_top * s - sm->scroll_y + (card ? sm->setup_cards_y
            : sm->setup_rows_y + (float)(i - sm->card_end) * m->list_row
            * s);
      *h   = card ? SIMPLE_SETUP_CARD_H * simple_setup_k(sm) * s
         : m->list_row * s;
      return;
   }
   *top = (m->list_top + (float)i * m->list_row) * s - sm->scroll_y
      + sm->desc_h;
   *h   = m->list_row * s;
   if (sm->add_page)
   {
      if (i == 0)
         *h    = simple_start_h(sm);
      else
         *top += simple_start_h(sm) - m->list_row * s;
   }
   {
      unsigned k;
      for (k = 0; k < sm->heads && sm->head_row[k] <= i; k++)
         *top += sm->head_h + (sm->head_row[k] ? sm->head_gap : 0.0f);
   }
   if (i >= sm->more_idx)
      *top += simple_more_gap(sm);
   if (i > sm->open_idx)
      *top += m->list_row * s;
}

static bool simple_prompt_on(const file_list_t *stack)
{
   return stack && stack->size > 1 && string_is_equal(
         stack->list[stack->size - 1].label,
         MENU_ENUM_LABEL_INFO_SCREEN_STR);
}

/* How deep the page is. A prompt is on the stack too, but it is over the
 * page and not one of its own. */
static size_t simple_page_depth(menu_list_t *menu_list)
{
   const file_list_t *stack = menu_list ? MENU_LIST_GET(menu_list, 0) : NULL;
   return stack ? stack->size - (simple_prompt_on(stack) ? 1 : 0) : 0;
}

/* Pages scroll under the header: a drag follows the finger, a flick
 * carries on with the menu's own decaying acceleration, and a move by
 * buttons brings the selection into view. */
static void simple_scroll(simple_handle_t *sm, const file_list_t *list,
      size_t selection, float bottom)
{
   menu_list_t *menu_list = menu_state_get_ptr()->entries.list;
   float top, h, max;
   float s      = sm->scale;
   float view_t = sm->m->list_top * s + sm->desc_h;
   size_t size  = list ? list->size : 0;
   float extent = (float)size * sm->m->list_row * s
      + (sm->more_idx < size ? simple_more_gap(sm) : 0.0f)
      + (sm->open_idx < size ? sm->m->list_row * s : 0.0f)
      + (float)sm->heads * (sm->head_h + sm->head_gap)
      - ((sm->heads && !sm->head_row[0]) ? sm->head_gap : 0.0f)
      + (sm->add_page ? simple_start_h(sm) - sm->m->list_row * s : 0.0f);

   if (sm->games)
      extent = simple_games_off(sm, size, size)
         + (sm->more_idx < size ? simple_more_gap(sm) : 0.0f);
   else if (sm->systems)
      extent = simple_sys_off(sm, size)
         - (sm->card_end == size && size > sm->card_from
            ? SIMPLE_SYS_GAP * simple_sys_k(sm) * s : 0.0f)
         + (sm->more_idx < size ? simple_more_gap(sm) : 0.0f);
   /* Room at the end, clear of the messages at the bottom */
   extent += SIMPLE_END_ROWS * sm->m->list_row * s;
   if (sm->setup)
      extent = sm->setup_end;
   max     = extent - (bottom - view_t);
   if (max < 0.0f)
      max = 0.0f;

   if (list != sm->last_list)
   {
      sm->last_list      = list;
      sm->scroll_y       = 0.0f;
      sm->last_selection = (size_t)-1;
      sm->open_idx       = (size_t)-1;
      sm->dragging       = false;
      sm->bouncing       = false;
   }

   if (     (sm->pointer.flags & MENU_INP_PTR_FLG_PRESSED)
         && (sm->pointer.flags & MENU_INP_PTR_FLG_DRAGGED)
         && !sm->sliding && sm->shelf_drag < 0)
   {
      float y = (float)VIDEO_POS_Y(sm->pointer.pos);
      if (!sm->dragging)
      {
         sm->dragging          = true;
         sm->bouncing          = false;
         sm->drag_start_y      = y;
         sm->drag_start_scroll = sm->scroll_y;
      }
      sm->scroll_y = sm->drag_start_scroll - (y - sm->drag_start_y);
      if (sm->scroll_y < 0.0f)
         sm->scroll_y *= SIMPLE_OVER_RESIST;
      else if (sm->scroll_y > max)
         sm->scroll_y = max + (sm->scroll_y - max) * SIMPLE_OVER_RESIST;
   }
   else
   {
      struct menu_state *menu_st = menu_state_get_ptr();
      float frame_ms             = anim_get_ptr()->delta_time;
      if (frame_ms < 1.0f || frame_ms > 33.3f)
         frame_ms = 16.667f;
      sm->dragging = false;

      if (!sm->bouncing)
      {
         sm->scroll_y -= sm->pointer.y_accel;
         /* Past an end: hand what is left of a flick to the spring */
         if (sm->scroll_y < 0.0f || sm->scroll_y > max)
         {
            sm->bouncing  = true;
            sm->spring_v  = -sm->pointer.y_accel * (1000.0f / frame_ms);
            menu_st->input_state.pointer.y_accel = 0.0f;
         }
      }
      if (sm->bouncing)
      {
         float target = sm->scroll_y < 0.0f ? 0.0f
            : (sm->scroll_y > max ? max : sm->scroll_y);
         float dt     = frame_ms / 1000.0f;
         float disp   = sm->scroll_y - target;
         sm->spring_v += (-SIMPLE_SPRING_K * disp
               - SIMPLE_SPRING_DAMP * sm->spring_v) * dt;
         sm->scroll_y += sm->spring_v * dt;
         if (     disp < 0.5f && disp > -0.5f
               && sm->spring_v < 5.0f && sm->spring_v > -5.0f)
         {
            sm->scroll_y = target;
            sm->bouncing = false;
         }
      }
   }

   /* The page stays where it is under a prompt */
   if (menu_list && simple_prompt_on(MENU_LIST_GET(menu_list, 0)))
      sm->last_selection = selection;
   if (     selection != sm->last_selection
         && !sm->dragging && !sm->bouncing && size)
   {
      float head = 0.0f;
      size_t k;
      /* A heading comes with its row, but not under a finger: pages share
       * the scroll, so one can open with its first heading out of view */
      if (sm->gamepad || sm->keys || !selection)
         for (k = 0; k < sm->heads; k++)
            if (sm->head_row[k] == selection)
               head = sm->head_h;
      simple_entry_rect(sm, selection, &top, &h);
      if (top - head < view_t)
         sm->scroll_y -= view_t - (top - head);
      else if (top + h > bottom)
         sm->scroll_y += top + h - bottom;
      /* Buttons have no other way to the room at the end */
      if (selection + 1 == size && (sm->gamepad || sm->keys))
         sm->scroll_y = max;
      sm->last_selection = selection;
   }

   {
      float over = (bottom - view_t) * SIMPLE_OVER_MAX;
      if (sm->dragging || sm->bouncing)
      {
         if (sm->scroll_y < -over)
            sm->scroll_y = -over;
         if (sm->scroll_y > max + over)
            sm->scroll_y = max + over;
      }
      else
      {
         if (sm->scroll_y > max)
            sm->scroll_y = max;
         if (sm->scroll_y < 0.0f)
            sm->scroll_y = 0.0f;
      }
   }
   sm->first = sm->scroll_y > 0.0f
      ? (size_t)(sm->scroll_y / (sm->m->list_row * s)) : 0;
   /* Gaps, headings and an open slider put rows lower than that */
   if (sm->setup)
      sm->first = 0;
   while (sm->first > 0)
   {
      simple_entry_rect(sm, sm->first - 1, &top, &h);
      if (top + h <= view_t)
         break;
      sm->first--;
   }
}

/* Top of the scrolling rows; above it is the header */
static float simple_view_top(const simple_handle_t *sm)
{
   float top, h;
   if (sm->is_home)
   {
      simple_entry_rect(sm, 0, &top, &h);
      return top;
   }
   return sm->m->list_top * sm->scale + sm->desc_h;
}

/* Bottom of the rows: gamepad mode keeps a line for button hints */
static float simple_rows_bottom(const simple_handle_t *sm, unsigned dims)
{
   return simple_box_bottom(sm, dims)
      - (sm->gamepad ? 28.0f * sm->scale : 0.0f);
}

#define SIMPLE_ARROW_GAP 10.0f

/* The open number's slider row: its top and the ends of its track */
static bool simple_slider_rect(const simple_handle_t *sm, unsigned dims,
      float *top, float *x0, float *x1)
{
   float h;
   float s = sm->scale;
   float x = SIMPLE_GUTTER * s;
   if (sm->is_home || sm->open_idx == (size_t)-1)
      return false;
   simple_entry_rect(sm, sm->open_idx, top, &h);
   *top += h;
   *x0   = x + 36.0f * s;
   *x1   = sm->box_w - x - 36.0f * s;
   return true;
}

/* Centres of a choice's arrows, for a value @value_w wide */
static void simple_arrows(simple_handle_t *sm, unsigned dims,
      float value_w, float *left_c, float *right_c, float *value_r)
{
   float s  = sm->scale;
   float aw = simple_mark_size(sm) * SIMPLE_MARK_ARROW;
   float r  = sm->box_w - SIMPLE_GUTTER * s;
   *right_c = r - aw * 0.5f;
   *value_r = r - aw - SIMPLE_ARROW_GAP * s;
   *left_c  = *value_r - value_w - SIMPLE_ARROW_GAP * s - aw * 0.5f;
}

/* The last game's box art, as Show Box Art says */
static void simple_art_find(simple_handle_t *sm)
{
   const char *path                = "";
   gfx_thumbnail_path_data_t *data = gfx_thumbnail_path_init();
   playlist_t *history             = g_defaults.content_history;

   if (!data)
      return;
   gfx_thumbnail_set_system(data, "history", history);
   if (     history && playlist_size(history) > 0
         && gfx_thumbnail_set_content_playlist(data, history, 0)
         && gfx_thumbnail_update_path(data, GFX_THUMBNAIL_RIGHT)
         && path_is_valid(data->right_path))
      path = data->right_path;
   if (!string_is_equal(path, sm->art_path))
   {
      strlcpy(sm->art_path, path, sizeof(sm->art_path));
      gfx_thumbnail_reset(&sm->art);
   }
   free(data);
}

/* "Maker - System (Core)": the maker is the part to lose */
static void simple_system_note(simple_handle_t *sm, const char *s)
{
   const char *name = strstr(s, " - ");
   const char *core = strchr(s, '(');
   simple_upper(sm->core_note, (name && (!core || name < core))
         ? name + 3 : s, sizeof(sm->core_note));
}

static bool simple_is_running(void)
{
   return (runloop_get_flags() & RUNLOOP_FLAG_CORE_RUNNING)
      && !retroarch_ctl(RARCH_CTL_IS_DUMMY_CORE, NULL);
}

/* The name, system and box art of the game that runs, which need not be
 * in Recent or any list, or be a file at all */
static void simple_run_find(simple_handle_t *sm)
{
   size_t i;
   unsigned k;
   core_info_t *info                  = NULL;
   const char *art                    = "";
   const char *path                   = path_get(RARCH_PATH_CONTENT);
   const struct playlist_entry *entry = NULL;
   gfx_thumbnail_path_data_t *data    = gfx_thumbnail_path_init();
   playlist_t *lists[3];

   lists[0]          = g_defaults.content_history;
   lists[1]          = g_defaults.content_favorites;
   lists[2]          = playlist_get_cached();
   sm->run_title[0]  = '\0';
   sm->core_note[0]  = '\0';
   core_info_get_current_core(&info);
   if (info && info->display_name)
      simple_system_note(sm, info->display_name);

   for (k = 0; path && *path && k < 3 && !sm->run_title[0]; k++)
      for (i = 0; lists[k] && i < playlist_size(lists[k]); i++)
      {
         playlist_get_index(lists[k], i, &entry);
         if (!entry || !string_is_equal(entry->path, path))
            continue;
         if (entry->label && *entry->label)
            strlcpy(sm->run_title, entry->label, sizeof(sm->run_title));
         else
            break;
         if (data)
         {
            gfx_thumbnail_set_system(data, "history", lists[k]);
            if (     gfx_thumbnail_set_content_playlist(data, lists[k], i)
                  && gfx_thumbnail_update_path(data, GFX_THUMBNAIL_RIGHT)
                  && path_is_valid(data->right_path))
               art = data->right_path;
         }
         break;
      }
   if (!sm->run_title[0] && path && *path)
   {
      strlcpy(sm->run_title, path_basename(path), sizeof(sm->run_title));
      path_remove_extension(sm->run_title);
      if (data && info && info->databases_list
            && info->databases_list->size)
      {
         gfx_thumbnail_set_system(data,
               info->databases_list->elems[0].data, NULL);
         if (     gfx_thumbnail_set_content(data, sm->run_title)
               && gfx_thumbnail_update_path(data, GFX_THUMBNAIL_RIGHT)
               && path_is_valid(data->right_path))
            art = data->right_path;
      }
   }
   /* A core that needs no file goes by its own name */
   if (!sm->run_title[0])
      strlcpy(sm->run_title, (info && info->core_name) ? info->core_name
            : runloop_state_get_ptr()->system.info.library_name
            ? runloop_state_get_ptr()->system.info.library_name : "",
            sizeof(sm->run_title));
   if (!string_is_equal(art, sm->art_path))
   {
      strlcpy(sm->art_path, art, sizeof(sm->art_path));
      gfx_thumbnail_reset(&sm->art);
   }
   free(data);
}

/* Whether the game's picture is behind most of the Game menu's header */
static bool simple_run_behind(const simple_handle_t *sm)
{
   struct video_viewport vp;
   float full_w, full_h, head, top, end;

   memset(&vp, 0, sizeof(vp));
   if (!video_driver_get_viewport_info(&vp))
      return false;
   full_w = (float)VIDEO_SCALE_W(vp.full_dims);
   full_h = (float)VIDEO_SCALE_H(vp.full_dims);
   if (full_w < 1.0f || full_h < 1.0f)
      return false;
   /* From under a cutout to the name, in the window's own pixels */
   head   = simple_play_h(sm) * sm->scale / (float)VIDEO_SCALE_H(sm->dims);
   top    = (float)VIDEO_POS_Y(vp.pos) / full_h;
   end    = top + (float)VIDEO_SCALE_H(vp.dims) / full_h;
   return     top < head * 0.4f && end > head * 0.75f
           && (float)VIDEO_SCALE_W(vp.dims) >= full_w * 0.5f;
}

/* A system's list: not a history or Favorites, as the Systems list has */
static bool simple_is_system_lpl(const char *path)
{
   return path
      && !string_ends_with_size(path, "_history.lpl", strlen(path),
            STRLEN_CONST("_history.lpl"))
      && !string_is_equal(path_basename(path), FILE_PATH_CONTENT_FAVORITES);
}

static void simple_home_counts(simple_handle_t *sm)
{
   size_t i;
   settings_t *settings     = config_get_ptr();
   core_info_list_t *cores  = NULL;
   struct string_list *lpls = dir_list_new(
         settings->paths.directory_playlist, "lpl",
         false, false, false, false);
   const struct playlist_entry *entry = NULL;

   /* The same ones as on Games */
   sm->n_lists   = 0;
   for (i = 0; lpls && i < lpls->size; i++)
      if (simple_is_system_lpl(lpls->elems[i].data))
         sm->n_lists++;
   if (lpls)
      dir_list_free(lpls);
   sm->n_cores   = core_info_get_list(&cores) && cores
      ? (unsigned)cores->count : 0;

   if (sm->paused)
   {
      simple_run_find(sm);
      return;
   }
   simple_art_find(sm);
   sm->core_note[0] = '\0';
   if (     g_defaults.content_history
         && playlist_size(g_defaults.content_history) > 0)
   {
      playlist_get_index(g_defaults.content_history, 0, &entry);
      if (     entry && entry->core_name && *entry->core_name
            && !string_is_equal(entry->core_name, "DETECT"))
         simple_system_note(sm, entry->core_name);
   }
}

/* Covers' art goes with the context; it is asked for again when shown */
static void simple_covers_reset(simple_handle_t *sm)
{
   unsigned k, c;
   gfx_thumbnail_reset(&sm->detail_art);
   for (k = 0; k < ARRAY_SIZE(sm->setup_art); k++)
      gfx_thumbnail_reset(&sm->setup_art[k]);
   for (k = 0; k < SIMPLE_SHELVES; k++)
      for (c = 0; c < SIMPLE_SHELF_COVERS; c++)
         gfx_thumbnail_reset(&sm->covers[k][c].thumb);
   for (c = 0; c < SIMPLE_ROW_ARTS; c++)
   {
      gfx_thumbnail_reset(&sm->row_art[c].thumb);
      sm->row_art[c].row = (size_t)-1;
   }
   for (c = 0; c < SIMPLE_SYS_CARDS; c++)
   {
      for (k = 0; k < SIMPLE_FAN; k++)
         gfx_thumbnail_reset(&sm->sys_cards[c].thumb[k]);
      sm->sys_cards[c].row = (size_t)-1;
   }
}

/* "3D AGO": how long ago @secs was, with no space before the unit */
static void simple_ago(int64_t secs, char *s, size_t len)
{
   if (secs < 60)
      strlcpy(s, "JUST NOW", len);
   else if (secs < 3600)
      snprintf(s, len, "%uMIN AGO", (unsigned)(secs / 60));
   else if (secs < 86400)
      snprintf(s, len, "%uH AGO", (unsigned)(secs / 3600));
   else if (secs < 2 * 86400)
      strlcpy(s, "YESTERDAY", len);
   else if (secs < 7 * 86400)
      snprintf(s, len, "%uD AGO", (unsigned)(secs / 86400));
   else if (secs < 60 * 86400)
      snprintf(s, len, "%uW AGO", (unsigned)(secs / (7 * 86400)));
   else if (secs < 365 * 86400)
      snprintf(s, len, "%uMO AGO", (unsigned)(secs / (30 * 86400)));
   else
      snprintf(s, len, "%uY AGO", (unsigned)(secs / (365 * 86400)));
}

/* A system's short name from its list's: the part after the maker, or
 * its initials if that is longer than @max ("SNES", "GBA") */
static void simple_sys_short(const char *db_name, size_t max, bool upper,
      char *s, size_t len)
{
   char name[NAME_MAX_LENGTH];
   const char *part, *p;
   size_t n = 0;

   s[0] = '\0';
   if (!db_name || !*db_name)
      return;
   strlcpy(name, path_basename(db_name), sizeof(name));
   path_remove_extension(name);
   part = name;
   while ((p = strstr(part, " - ")))
      part = p + 3;
   if (strlen(part) <= max)
   {
      if (upper)
         simple_upper(s, part, len);
      else
         strlcpy(s, part, len);
      return;
   }
   for (p = part; *p && n + 1 < len; p++)
      if ((p == part || p[-1] == ' ') && *p != ' ')
         s[n++] = (*p >= 'a' && *p <= 'z') ? *p - 32 : *p;
   s[n] = '\0';
}

/* Fills shelf @k from @pl, a cover for each of its first games */
static void simple_shelf_find(simple_handle_t *sm, unsigned k,
      playlist_t *pl, const char *system)
{
   unsigned c;
   size_t size                     = pl ? playlist_size(pl) : 0;
   gfx_thumbnail_path_data_t *data = gfx_thumbnail_path_init();

   sm->n_covers[k] = (unsigned)MIN(size, SIMPLE_SHELF_COVERS);
   for (c = 0; c < SIMPLE_SHELF_COVERS; c++)
   {
      simple_cover_t *cv                 = &sm->covers[k][c];
      const struct playlist_entry *entry = NULL;
      const char *path                   = "";
      char *tags;

      if (c >= sm->n_covers[k])
      {
         cv->path[0] = '\0';
         gfx_thumbnail_reset(&cv->thumb);
         continue;
      }
      playlist_get_index(pl, c, &entry);
      cv->title[0] = '\0';
      cv->sys[0]   = '\0';
      if (entry)
      {
         if (entry->label && *entry->label)
            strlcpy(cv->title, entry->label, sizeof(cv->title));
         else if (entry->path)
         {
            strlcpy(cv->title, path_basename(entry->path),
                  sizeof(cv->title));
            path_remove_extension(cv->title);
         }
         simple_sys_short(entry->db_name, 12, true, cv->sys, sizeof(cv->sys));
      }
      /* "(USA)" and "[!]" are too much for a tile */
      if (     ((tags = strstr(cv->title, " (")) && tags != cv->title)
            || ((tags = strstr(cv->title, " [")) && tags != cv->title))
         *tags = '\0';
      if (data)
      {
         gfx_thumbnail_set_system(data, system, pl);
         if (     gfx_thumbnail_set_content_playlist(data, pl, c)
               && gfx_thumbnail_update_path(data, GFX_THUMBNAIL_RIGHT)
               && path_is_valid(data->right_path))
            path = data->right_path;
      }
      if (!string_is_equal(path, cv->path))
      {
         strlcpy(cv->path, path, sizeof(cv->path));
         gfx_thumbnail_reset(&cv->thumb);
      }
   }
   free(data);
}

/* Reads the next list for the number of games, if one is left */
static void simple_games_count_step(simple_handle_t *sm)
{
   playlist_config_t cfg;
   playlist_t *pl;
   const char *path;
   settings_t *settings = config_get_ptr();

   if (!sm->count_lpls)
      return;
   while (     sm->count_at < sm->count_lpls->size
         && !simple_is_system_lpl(
               sm->count_lpls->elems[sm->count_at].data))
      sm->count_at++;
   if (sm->count_at >= sm->count_lpls->size)
   {
      dir_list_free(sm->count_lpls);
      sm->count_lpls    = NULL;
      sm->n_games       = sm->count_sum;
      sm->games_counted = true;
      return;
   }
   path = sm->count_lpls->elems[sm->count_at++].data;
   memset(&cfg, 0, sizeof(cfg));
   cfg.capacity            = COLLECTION_SIZE;
   cfg.old_format          = settings->bools.playlist_use_old_format;
   cfg.compress            = settings->bools.playlist_compression;
   cfg.fuzzy_archive_match = settings->bools.playlist_fuzzy_archive_match;
   playlist_config_set_path(&cfg, path);
   if ((pl = playlist_init(&cfg)))
   {
      sm->count_sum += (unsigned)playlist_size(pl);
      playlist_free(pl);
   }
}

/* What the Games page shows, read as it opens. The lists are counted
 * again only when one has changed. */
static void simple_games_find(simple_handle_t *sm)
{
   size_t i;
   int64_t newest           = 0;
   unsigned n_systems       = 0;
   settings_t *settings     = config_get_ptr();
   struct string_list *lpls = dir_list_new(
         settings->paths.directory_playlist, "lpl",
         false, false, false, false);
   playlist_t *favs         = g_defaults.content_favorites;

   simple_shelf_find(sm, 0, g_defaults.content_history, "history");
   simple_shelf_find(sm, 1, favs, "favorites");

   for (i = 0; lpls && i < lpls->size; i++)
   {
      int64_t mtime    = 0;
      const char *path = lpls->elems[i].data;
      if (!simple_is_system_lpl(path))
         continue;
      n_systems++;
      if (path_get_mtime(path, &mtime) && mtime > newest)
         newest = mtime;
   }
   sm->n_systems    = n_systems;
   sm->scan_note[0] = '\0';
   if (newest > 0)
   {
      char ago[24];
      int64_t secs = (int64_t)time(NULL) - newest;
      simple_ago(secs > 0 ? secs : 0, ago, sizeof(ago));
      snprintf(sm->scan_note, sizeof(sm->scan_note), "SCANNED %s", ago);
   }

   if (     newest != sm->games_mtime || n_systems != sm->games_lists
         || !sm->games_counted)
   {
      if (sm->count_lpls)
         dir_list_free(sm->count_lpls);
      sm->count_lpls    = lpls;
      sm->count_at      = 0;
      sm->count_sum     = 0;
      sm->n_games       = 0;
      sm->games_counted = !lpls;
      sm->games_mtime   = newest;
      sm->games_lists   = n_systems;
      return;
   }
   if (lpls)
      dir_list_free(lpls);
}

/* Shelf rows on the Games page: Recent and Favorites, with games */
static void simple_find_shelves(simple_handle_t *sm, const file_list_t *list)
{
   size_t i;
   for (i = 0; i < SIMPLE_SHELVES; i++)
   {
      const char *label = (sm->games && list && i < list->size)
         ? list->list[i].label : NULL;
      sm->row_shelf[i]  = -1;
      if (string_is_equal(label, MENU_ENUM_LABEL_LOAD_CONTENT_HISTORY_STR)
            && sm->n_covers[0])
         sm->row_shelf[i] = 0;
      else if (string_is_equal(label, MENU_ENUM_LABEL_GOTO_FAVORITES_STR)
            && sm->n_covers[1])
         sm->row_shelf[i] = 1;
   }
}

/* A cover tapped opened its shelf's list: its game's row is opened as
 * soon as the list has it */
static void simple_pend_game(simple_handle_t *sm, menu_list_t *menu_list,
      const file_list_t *list)
{
   size_t i;
   size_t depth = menu_list ? MENU_LIST_GET_STACK_SIZE(menu_list, 0) : 0;

   if (!sm->pend_frames)
      return;
   if (depth != sm->pend_depth || !list)
   {
      /* Not there yet, or gone elsewhere */
      if (depth > sm->pend_depth || --sm->pend_frames == 0)
         sm->pend_frames = 0;
      return;
   }
   for (i = 0; i < list->size; i++)
      if (     list->list[i].type == FILE_TYPE_RPL_ENTRY
            && list->list[i].entry_idx == sm->pend_game)
      {
         sm->pend_frames = 0;
         menu_state_get_ptr()->selection_ptr = i;
         MENU_ENTRY_INITIALIZE(sm->hit_entry);
         menu_entry_get(&sm->hit_entry, 0, i, NULL, true);
         simple_entry_action(sm, &sm->hit_entry, i, MENU_ACTION_OK);
         return;
      }
   if (--sm->pend_frames == 0)
      simple_log("cover: game %u not in its list", (unsigned)sm->pend_game);
}

/* When @entry was last played, as "3D AGO", if the runtime logs say */
static void simple_played_note(const struct playlist_entry *entry,
      char *s, size_t len)
{
   struct tm when;
   time_t then;
   int64_t secs;

   if (     PLAYLIST_RUNTIME_STATUS(entry) != PLAYLIST_RUNTIME_VALID
         || !PLAYLIST_LAST_PLAYED_YEAR(entry))
   {
      strlcpy(s, "NEVER", len);
      return;
   }
   memset(&when, 0, sizeof(when));
   when.tm_year  = (int)PLAYLIST_LAST_PLAYED_YEAR(entry) - 1900;
   when.tm_mon   = (int)PLAYLIST_LAST_PLAYED_MONTH(entry) - 1;
   when.tm_mday  = (int)PLAYLIST_LAST_PLAYED_DAY(entry);
   when.tm_hour  = (int)PLAYLIST_LAST_PLAYED_HOUR(entry);
   when.tm_min   = (int)PLAYLIST_LAST_PLAYED_MINUTE(entry);
   when.tm_sec   = (int)PLAYLIST_LAST_PLAYED_SECOND(entry);
   when.tm_isdst = -1;
   then          = mktime(&when);
   secs          = (int64_t)(time(NULL) - then);
   simple_ago(secs > 0 ? secs : 0, s, len);
}

/* The first letter of @name, for a tile without art */
static void simple_initial(const char *name, char *s, size_t len)
{
   size_t n;
   s[0] = '\0';
   if (!name || !*name)
      return;
   n = simple_utf8_len((unsigned char)*name);
   if (n >= len || n > strlen(name))
      return;
   memcpy(s, name, n);
   s[n] = '\0';
   if (n == 1 && *name >= 'a' && *name <= 'z')
      s[0] = *name - 32;
}

/* The covers and notes of a game list's rows in view, found as they come
 * into it: on the main thread, as reading runtime logs is file work */
static void simple_rows_find(simple_handle_t *sm, const file_list_t *list,
      float bottom)
{
   size_t i;
   settings_t *settings            = config_get_ptr();
   struct menu_state *menu_st      = menu_state_get_ptr();
   playlist_t *pl                  = playlist_get_cached();
   gfx_thumbnail_path_data_t *data = NULL;
   size_t size                     = list ? list->size : 0;
   bool runtime                    = settings->bools.content_runtime_log
      || settings->bools.content_runtime_log_aggregate;

   if (list != sm->rows_list || size != sm->rows_size)
   {
      for (i = 0; i < SIMPLE_ROW_ARTS; i++)
      {
         gfx_thumbnail_reset(&sm->row_art[i].thumb);
         sm->row_art[i].row = (size_t)-1;
      }
      sm->rows_list = list;
      sm->rows_size = size;
   }
   for (i = sm->first; i < size; i++)
   {
      float top, h;
      const struct playlist_entry *entry = NULL;
      simple_row_art_t *ra               = &sm->row_art[i % SIMPLE_ROW_ARTS];
      const char *name                   = list->list[i].path;
      size_t idx                         = list->list[i].entry_idx;

      simple_entry_rect(sm, i, &top, &h);
      if (top >= bottom)
         break;
      if (ra->row == i)
      {
         if (     ra->path[0] && retro_atomic_load_acquire_int(
                  &ra->thumb.status) == GFX_THUMBNAIL_STATUS_UNKNOWN)
            gfx_thumbnail_request_file(ra->path, &ra->thumb,
                  settings->uints.gfx_thumbnail_upscale_threshold);
         continue;
      }
      gfx_thumbnail_reset(&ra->thumb);
      ra->row        = i;
      ra->path[0]    = '\0';
      ra->note[0]    = '\0';
      simple_initial(name, ra->initial, sizeof(ra->initial));
      if (     !pl || list->list[i].type != FILE_TYPE_RPL_ENTRY
            || idx >= playlist_size(pl))
         continue;
      if (runtime)
      {
         playlist_get_index(pl, idx, &entry);
         if (entry && PLAYLIST_RUNTIME_STATUS(entry)
               == PLAYLIST_RUNTIME_UNKNOWN)
            runtime_update_playlist(pl, idx);
         playlist_get_index(pl, idx, &entry);
         if (entry)
            simple_played_note(entry, ra->note, sizeof(ra->note));
      }
      if (!data && !(data = gfx_thumbnail_path_init()))
         continue;
      gfx_thumbnail_set_system(data, menu_st->thumbnail_path_data
            ? menu_st->thumbnail_path_data->system : "", pl);
      if (     gfx_thumbnail_set_content_playlist(data, pl, idx)
            && gfx_thumbnail_update_path(data, GFX_THUMBNAIL_RIGHT)
            && path_is_valid(data->right_path))
      {
         strlcpy(ra->path, data->right_path, sizeof(ra->path));
         gfx_thumbnail_request_file(ra->path, &ra->thumb,
               settings->uints.gfx_thumbnail_upscale_threshold);
      }
   }
   free(data);
}

/* Systems' cards in view: names at once, and a list a frame read for its
 * size and the art of its first games */
static void simple_cards_find(simple_handle_t *sm, const file_list_t *list,
      float bottom)
{
   size_t i;
   bool read                       = false;
   settings_t *settings            = config_get_ptr();
   gfx_thumbnail_path_data_t *data = NULL;
   size_t size                     = list ? list->size : 0;

   if (list != sm->cards_list || size != sm->cards_size)
   {
      for (i = 0; i < SIMPLE_SYS_CARDS; i++)
      {
         unsigned f;
         for (f = 0; f < SIMPLE_FAN; f++)
            gfx_thumbnail_reset(&sm->sys_cards[i].thumb[f]);
         sm->sys_cards[i].row = (size_t)-1;
      }
      sm->cards_list = list;
      sm->cards_size = size;
   }
   for (i = MAX(sm->first, sm->card_from); i < sm->card_end; i++)
   {
      unsigned f;
      float top, h;
      simple_sys_card_t *sc = &sm->sys_cards[i % SIMPLE_SYS_CARDS];
      const char *path      = list->list[i].path;

      simple_entry_rect(sm, i, &top, &h);
      if (top >= bottom)
         break;
      if (top + h <= 0.0f)
         continue;
      if (sc->row != i)
      {
         for (f = 0; f < SIMPLE_FAN; f++)
         {
            gfx_thumbnail_reset(&sc->thumb[f]);
            sc->path[f][0] = '\0';
         }
         sc->row     = i;
         sc->loaded  = false;
         sc->n_games = 0;
         sc->n_art   = 0;
         simple_sys_short(path, 20, false, sc->name, sizeof(sc->name));
      }
      if (!sc->loaded && !read && path && *path)
      {
         playlist_config_t cfg;
         playlist_t *pl;
         read = true;
         memset(&cfg, 0, sizeof(cfg));
         cfg.capacity            = COLLECTION_SIZE;
         cfg.old_format          = settings->bools.playlist_use_old_format;
         cfg.compress            = settings->bools.playlist_compression;
         cfg.fuzzy_archive_match = settings->bools.playlist_fuzzy_archive_match;
         playlist_config_set_path(&cfg, path);
         if ((pl = playlist_init(&cfg)))
         {
            size_t g;
            char system[NAME_MAX_LENGTH];
            size_t n    = playlist_size(pl);
            sc->n_games = (unsigned)n;
            strlcpy(system, path_basename(path), sizeof(system));
            path_remove_extension(system);
            if (!data)
               data = gfx_thumbnail_path_init();
            /* The first games with art, looking some way only */
            for (g = 0; data && g < n && g < 20 * SIMPLE_FAN
                  && sc->n_art < SIMPLE_FAN; g++)
            {
               gfx_thumbnail_set_system(data, system, pl);
               if (     gfx_thumbnail_set_content_playlist(data, pl, g)
                     && gfx_thumbnail_update_path(data, GFX_THUMBNAIL_RIGHT)
                     && path_is_valid(data->right_path))
                  strlcpy(sc->path[sc->n_art++], data->right_path,
                        sizeof(sc->path[0]));
            }
            playlist_free(pl);
         }
         sc->loaded = true;
      }
      for (f = 0; f < sc->n_art; f++)
         if (retro_atomic_load_acquire_int(&sc->thumb[f].status)
               == GFX_THUMBNAIL_STATUS_UNKNOWN)
            gfx_thumbnail_request_file(sc->path[f], &sc->thumb[f],
                  settings->uints.gfx_thumbnail_upscale_threshold);
   }
   free(data);
}

/* Whether the game a game's page is for is in Favorites */
static bool simple_detail_is_fav(void)
{
   const struct playlist_entry *entry = NULL;
   playlist_t *pl                     = playlist_get_cached();
   menu_handle_t *menu                = menu_state_get_ptr()->driver_data;
   if (!pl || !menu || !g_defaults.content_favorites)
      return false;
   playlist_get_index(pl, menu->rpl_entry_selection_ptr, &entry);
   return entry && entry->path && *entry->path
      && playlist_entry_exists(g_defaults.content_favorites, entry->path);
}

/* A game's page, as it opens: its name, system, last played, emulator
 * and art */
static void simple_detail_find(simple_handle_t *sm)
{
   char sys[32];
   char played[24];
   const char *art                    = "";
   const char *name;
   unsigned hash                      = 0;
   settings_t *settings               = config_get_ptr();
   struct menu_state *menu_st         = menu_state_get_ptr();
   const struct playlist_entry *entry = NULL;
   playlist_t *pl                     = playlist_get_cached();
   menu_handle_t *menu                = menu_st->driver_data;
   size_t idx                         = menu ? menu->rpl_entry_selection_ptr : 0;

   sm->detail_title[0] = '\0';
   sm->detail_sub[0]   = '\0';
   sm->detail_core[0]  = '\0';
   sys[0]              = '\0';
   played[0]           = '\0';
   if (pl && idx < playlist_size(pl))
      playlist_get_index(pl, idx, &entry);
   if (entry)
   {
      char *tags;
      if (entry->label && *entry->label)
         strlcpy(sm->detail_title, entry->label, sizeof(sm->detail_title));
      else if (entry->path)
      {
         strlcpy(sm->detail_title, path_basename(entry->path),
               sizeof(sm->detail_title));
         path_remove_extension(sm->detail_title);
      }
      if ((tags = strstr(sm->detail_title, " (")) && tags != sm->detail_title)
         *tags = '\0';
      if (entry->db_name && *entry->db_name)
         simple_sys_short(entry->db_name, 12, true, sys, sizeof(sys));
      else if (simple_is_system_lpl(playlist_get_conf_path(pl)))
         simple_sys_short(playlist_get_conf_path(pl), 12, true, sys,
               sizeof(sys));
      if (     settings->bools.content_runtime_log
            || settings->bools.content_runtime_log_aggregate)
      {
         if (PLAYLIST_RUNTIME_STATUS(entry) == PLAYLIST_RUNTIME_UNKNOWN)
            runtime_update_playlist(pl, idx);
         playlist_get_index(pl, idx, &entry);
         if (entry)
            simple_played_note(entry, played, sizeof(played));
      }
      /* "Maker - System (Core - Version)": the core's own name */
      if (     entry && entry->core_name && *entry->core_name
            && !string_is_equal(entry->core_name, "DETECT"))
      {
         char core[NAME_MAX_LENGTH];
         char *p;
         const char *open = strchr(entry->core_name, '(');
         strlcpy(core, open ? open + 1 : entry->core_name, sizeof(core));
         if ((p = strchr(core, ')')))
            *p = '\0';
         if ((p = strstr(core, " - ")))
            *p = '\0';
         simple_upper(sm->detail_core, core, sizeof(sm->detail_core));
      }
      else
         strlcpy(sm->detail_core, "NOT SET", sizeof(sm->detail_core));
   }
   /* "SNES · 2H AGO" */
   strlcpy(sm->detail_sub, sys, sizeof(sm->detail_sub));
   if (played[0] && !string_is_equal(played, "NEVER"))
   {
      if (sm->detail_sub[0])
         strlcat(sm->detail_sub, " \xC2\xB7 ", sizeof(sm->detail_sub));
      strlcat(sm->detail_sub, played, sizeof(sm->detail_sub));
   }
   sm->detail_fav = simple_detail_is_fav();

   for (name = sm->detail_title; *name; name++)
      hash = hash * 31 + (unsigned char)*name;
   sm->detail_pick = hash % (sizeof(simple_band) / sizeof(simple_band[0]));

   if (pl && entry)
   {
      gfx_thumbnail_path_data_t *data = gfx_thumbnail_path_init();
      if (data)
      {
         gfx_thumbnail_set_system(data, menu_st->thumbnail_path_data
               ? menu_st->thumbnail_path_data->system : "", pl);
         if (     gfx_thumbnail_set_content_playlist(data, pl, idx)
               && gfx_thumbnail_update_path(data, GFX_THUMBNAIL_RIGHT)
               && path_is_valid(data->right_path))
            art = data->right_path;
         if (!string_is_equal(art, sm->detail_art_path))
         {
            strlcpy(sm->detail_art_path, art, sizeof(sm->detail_art_path));
            gfx_thumbnail_reset(&sm->detail_art);
         }
         free(data);
      }
   }
}

/* The band of a game's page, in dp: about half the box's height */
static float simple_detail_band(const simple_handle_t *sm)
{
   float h = simple_box_bottom(sm, sm->dims) / sm->scale;
   return (float)(int)(h * 0.46f);
}

static void *simple_init(void **userdata, bool video_is_threaded)
{
   simple_handle_t *sm  = NULL;
   settings_t *settings = config_get_ptr();
   menu_handle_t *menu  = (menu_handle_t*)calloc(1, sizeof(*menu));

   if (!menu)
      return NULL;
   if (!(sm = (simple_handle_t*)calloc(1, sizeof(*sm))))
   {
      free(menu);
      return NULL;
   }
   gfx_thumbnail_init_blank(&sm->art);
   gfx_thumbnail_init_blank(&sm->detail_art);
   sm->shelf_cand = -1;
   sm->shelf_drag = -1;
   {
      unsigned k, c;
      for (k = 0; k < SIMPLE_SHELVES; k++)
      {
         sm->row_shelf[k] = -1;
         for (c = 0; c < SIMPLE_SHELF_COVERS; c++)
            gfx_thumbnail_init_blank(&sm->covers[k][c].thumb);
      }
      for (c = 0; c < SIMPLE_ROW_ARTS; c++)
      {
         gfx_thumbnail_init_blank(&sm->row_art[c].thumb);
         sm->row_art[c].row = (size_t)-1;
      }
      for (c = 0; c < SIMPLE_SYS_CARDS; c++)
      {
         for (k = 0; k < SIMPLE_FAN; k++)
            gfx_thumbnail_init_blank(&sm->sys_cards[c].thumb[k]);
         sm->sys_cards[c].row = (size_t)-1;
      }
   }
   gfx_thumbnail_set_fade_duration(-1.0f);
   gfx_thumbnail_set_fade_missing(false);
   sm->gamepad  = settings->bools.menu_simple_gamepad_mode;
   sm->open_idx = (size_t)-1;
   sm->cover_row = (size_t)-1;
   simple_set_box(sm, video_driver_get_output_dims());
   simple_set_metrics(sm);
   *userdata   = sm;
   return menu;
}

static void simple_free(void *data)
{
   simple_handle_t *sm = (simple_handle_t*)data;
   int i;
   if (!sm)
      return;
#ifdef HAVE_CONFIGFILE
   config_home_save();
   config_home_end();
#endif
   gfx_thumbnail_cancel_pending_requests();
   gfx_thumbnail_reset(&sm->art);
   simple_covers_reset(sm);
   if (sm->count_lpls)
      dir_list_free(sm->count_lpls);
   for (i = 0; i < SIMPLE_FONT_LAST; i++)
      video_coord_array_free(&sm->fonts[i].raster_block.carr);
   simple_rec_free(&sm->recs[0]);
   simple_rec_free(&sm->recs[1]);
}

static void simple_toggle(void *data, bool menu_on)
{
   simple_handle_t *sm = (simple_handle_t*)data;
   /* The menu opens without a move */
   if (sm)
   {
      sm->rec_have  = false;
      sm->run_stale = true;         /* it may be another game */
   }
#ifdef HAVE_CONFIGFILE
   if (!menu_on && config_home_active())
   {
      simple_home_save();
      config_home_end();
   }
#endif
}

static void simple_context_reset(void *data, bool is_threaded)
{
   simple_handle_t *sm = (simple_handle_t*)data;
   if (!sm)
      return;
   simple_set_box(sm, video_driver_get_output_dims());
   simple_set_metrics(sm);
   simple_fonts_load(sm, is_threaded);
   simple_corner_load(sm);
   video_driver_monitor_reset();
}

static void simple_context_destroy(void *data)
{
   simple_handle_t *sm = (simple_handle_t*)data;
   if (!sm)
      return;
   simple_fonts_free(sm);
   simple_corner_free(sm);
   gfx_thumbnail_cancel_pending_requests();
   gfx_thumbnail_reset(&sm->art);
   simple_covers_reset(sm);
}

static void simple_render_messagebox(void *data, const char *msg)
{
   simple_handle_t *sm = (simple_handle_t*)data;
   if (sm && msg)
   {
      strlcpy(sm->msgbox, msg, sizeof(sm->msgbox));
      sm->msg_seen = true;
   }
}

#define SIMPLE_CARD_PAD    22.0f
#define SIMPLE_CARD_LINE   30.0f
#define SIMPLE_CARD_ASK    20.0f     /* a line of a question */
#define SIMPLE_CARD_GAP    14.0f
#define SIMPLE_CARD_MAX    10

/* Wraps @src to @max_w, a line per '\n' in @dst */
static unsigned simple_wrap(simple_handle_t *sm, enum simple_font fi,
      const char *src, float max_w, char *dst, size_t len)
{
   size_t n          = 0;
   size_t line_start = 0;
   unsigned lines    = 1;
   font_data_t *font = sm->fonts[fi].font;

   dst[0] = '\0';
   while (*src && n + 2 < len && lines <= SIMPLE_CARD_MAX)
   {
      size_t w = strcspn(src, " \n");
      bool nl  = src[w] == '\n';
      size_t at = n;
      if (n > line_start)
         dst[n++] = ' ';
      if (n + w + 1 >= len)
         break;
      memcpy(dst + n, src, w);
      dst[n + w] = '\0';
      if (     n > line_start && font
            && font_driver_get_message_width(font, dst + line_start,
               n + w - line_start, 1.0f) > max_w)
      {
         dst[at]    = '\n';
         n          = at + 1;
         line_start = n;
         lines++;
         memcpy(dst + n, src, w);
         dst[n + w] = '\0';
      }
      n   += w;
      src += w;
      if (*src)
         src++;
      if (nl && *src)
      {
         dst[n++]   = '\n';
         line_start = n;
         lines++;
      }
   }
   dst[n] = '\0';
   return lines > SIMPLE_CARD_MAX ? SIMPLE_CARD_MAX : lines;
}

#define SIMPLE_KB_LINES   5
#define SIMPLE_KB_LINE    1.3f
#define SIMPLE_KB_PAD     16.0f

/* Lays out the text being typed, broken anywhere: an address has no
 * spaces. A password shows as stars. */
static void simple_kb_layout(simple_handle_t *sm, unsigned dims)
{
   size_t i, n, cursor;
   size_t pos          = 0;
   size_t line_start   = 0;
   bool seen           = false;
   bool secret         = input_driver_text_entry_type()
      == INPUT_TEXT_TYPE_PASSWORD;
   const char *text    = NULL;
   font_data_t *font   = sm->fonts[SIMPLE_FONT_FULL].font;
   float max_w         = sm->box_w
      - 4.0f * SIMPLE_GUTTER * sm->scale;

   if (!menu_input_dialog_get_display_kb())
   {
      if (sm->kb_on)
         sm->kb_label[0] = '\0';
      sm->kb_on = false;
      return;
   }
   cursor = 0;
   if (!(text = input_driver_keyboard_line_view(&cursor)))
      text = "";
   if (!sm->kb_on)
   {
      const char *label = menu_input_dialog_get_kb_label();
      strlcpy(sm->kb_open, text, sizeof(sm->kb_open));
      /* The row's own name, if it was a setting's */
      if (!sm->kb_label[0])
         simple_upper(sm->kb_label, label ? label : "",
               sizeof(sm->kb_label));
      sm->kb_untouched = true;
   }
   else if (sm->kb_untouched && !string_is_equal(text, sm->kb_open))
      sm->kb_untouched = false;
   /* The system's keyboard starts with all of it selected */
   sm->kb_selected    = *text && (input_driver_keyboard_line_selected()
         || (sm->kb_untouched && input_osk_native_active()));
   sm->kb_lines       = 1;
   sm->kb_cursor_line = 0;
   sm->kb_cursor_x    = 0.0f;

   for (i = 0; text[i]; i += n)
   {
      char glyph[8];
      n = simple_utf8_len((unsigned char)text[i]);
      if (n > strlen(text + i))
         break;
      if (secret)
         strlcpy(glyph, "*", sizeof(glyph));
      else
      {
         memcpy(glyph, text + i, n);
         glyph[n] = '\0';
      }
      if (pos + strlen(glyph) + 2 >= sizeof(sm->kb_text))
         break;
      if (!seen && i >= cursor)
      {
         seen               = true;
         sm->kb_cursor_line = sm->kb_lines - 1;
         sm->kb_cursor_x    = font ? font_driver_get_message_width(font,
               sm->kb_text + line_start, pos - line_start, 1.0f) : 0.0f;
      }
      strlcpy(sm->kb_text + pos, glyph, sizeof(sm->kb_text) - pos);
      if (     font && pos > line_start
            && font_driver_get_message_width(font, sm->kb_text + line_start,
               pos + strlen(glyph) - line_start, 1.0f) > max_w)
      {
         sm->kb_text[pos++] = '\n';
         line_start         = pos;
         sm->kb_lines++;
         strlcpy(sm->kb_text + pos, glyph, sizeof(sm->kb_text) - pos);
      }
      pos += strlen(glyph);
   }
   sm->kb_text[pos] = '\0';
   if (!seen)
   {
      sm->kb_cursor_line = sm->kb_lines - 1;
      sm->kb_cursor_x    = font ? font_driver_get_message_width(font,
            sm->kb_text + line_start, pos - line_start, 1.0f) : 0.0f;
   }
   sm->kb_on = true;
}

#define SIMPLE_DESC_LINE  1.3f
#define SIMPLE_DESC_GAP   12.0f

/* The description above a setting's options */
static void simple_desc_layout(simple_handle_t *sm, unsigned dims)
{
   unsigned lines = 0;
   if (sm->opts && sm->opt_desc[0])
      lines = simple_wrap(sm, SIMPLE_FONT_FULL, sm->opt_desc,
            sm->box_w - 2.0f * SIMPLE_GUTTER * sm->scale,
            sm->desc_text, sizeof(sm->desc_text));
   if (lines > (sm->gamepad ? 2u : 6u))
      lines = sm->gamepad ? 2 : 6;
   sm->desc_lines = lines;
   sm->desc_h     = lines ? ((float)lines * sm->m->font[SIMPLE_FONT_FULL]
         * SIMPLE_DESC_LINE + 2.0f * SIMPLE_DESC_GAP) * sm->scale : 0.0f;
   /* Games has its title and summary there instead */
   if (sm->games || sm->systems)
   {
      sm->desc_lines = 0;
      sm->desc_h     = (sm->games ? SIMPLE_GAMES_TITLE : SIMPLE_SYS_TITLE)
         * (sm->gamepad ? 0.6f : 1.0f) * sm->scale;
   }
   /* A game's page: the rows start under its band */
   if (sm->detail)
   {
      sm->desc_lines = 0;
      sm->desc_h     = (simple_detail_band(sm) - sm->m->list_top) * sm->scale;
      if (sm->desc_h < 0.0f)
         sm->desc_h = 0.0f;
   }
   else if (sm->playing)
   {
      sm->desc_lines = 0;
      sm->desc_h     = (simple_play_h(sm) - sm->m->list_top) * sm->scale;
   }
}

/* RetroArch's prompts ask for a second press; the card asks a question */
static const char *simple_card_question(const simple_handle_t *sm,
      unsigned msg)
{
   size_t i;
   static const enum msg_hash_enums asks[][2] = {
      { MSG_PRESS_AGAIN_TO_QUIT,
         MENU_ENUM_LABEL_VALUE_SIMPLE_QUIT_ASK },
      { MSG_PRESS_AGAIN_TO_CLOSE_CONTENT,
         MENU_ENUM_LABEL_VALUE_SIMPLE_CLOSE_ASK },
      { MSG_PRESS_AGAIN_TO_RESET,
         MENU_ENUM_LABEL_VALUE_SIMPLE_RESTART_ASK },
      { MSG_OVERLAY_GAMEPAD_IMPORT_CONFIRM,
         MENU_ENUM_LABEL_VALUE_SIMPLE_GAMEPAD_IMPORT_ASK },
      { MSG_OVERLAY_LAYOUT_RESET_CONFIRM,
         MENU_ENUM_LABEL_VALUE_SIMPLE_GAMEPAD_RESET_ASK },
      { MSG_OVERLAY_LAYOUT_RESET_SHOWN_CONFIRM,
         MENU_ENUM_LABEL_VALUE_SIMPLE_GAMEPAD_RESET_SHOWN_ASK },
      { MSG_OVERLAY_LAYOUT_PROFILE_DELETE_CONFIRM,
         MENU_ENUM_LABEL_VALUE_SIMPLE_GAMEPAD_DELETE_ASK }
   };
   for (i = 0; i < ARRAY_SIZE(asks); i++)
      if (msg == (unsigned)asks[i][0])
         return msg_hash_to_str(asks[i][1]);
   return sm->msgbox;
}

static void simple_card_layout(simple_handle_t *sm, unsigned dims)
{
   struct menu_state *menu_st = menu_state_get_ptr();
   float s     = sm->scale;
   float w     = sm->box_w;
   float box_b = simple_box_bottom(sm, dims);
   unsigned rows;

   sm->card_on      = sm->msg_seen;
   sm->msg_seen     = false;
   if (!sm->card_on)
      return;
   sm->card_confirm = menu_st->dialog_st.confirm_cmd != 0;
   rows             = sm->card_confirm ? 2 : 1;
   if (sm->card_confirm)
   {
      /* A question is set as a heading, apart from its answers. The
       * wrapping does not know of the room between a note's letters. */
      char ask[256];
      font_data_t *font = sm->fonts[SIMPLE_FONT_NOTE].font;
      float letter      = font
         ? font_driver_get_message_width(font, "M", 1, 1.0f) : 0.0f;
      float track       = sm->m->font[SIMPLE_FONT_NOTE] * s * SIMPLE_TRACKING;
      float max_w       = w - 4.0f * SIMPLE_GUTTER * s;
      if (letter > 0.0f)
         max_w         *= letter / (letter + track);
      simple_upper(ask,
            simple_card_question(sm, menu_st->dialog_st.confirm_msg),
            sizeof(ask));
      sm->card_line     = SIMPLE_CARD_ASK;
      sm->card_lines    = simple_wrap(sm, SIMPLE_FONT_NOTE, ask, max_w,
            sm->card_text, sizeof(sm->card_text));
   }
   else
   {
      sm->card_line     = SIMPLE_CARD_LINE;
      sm->card_lines    = simple_wrap(sm, SIMPLE_FONT_WORD, sm->msgbox,
            w - 4.0f * SIMPLE_GUTTER * s, sm->card_text,
            sizeof(sm->card_text));
   }
   sm->card_h       = (SIMPLE_CARD_PAD + SIMPLE_CARD_GAP + 6.0f
         + (float)sm->card_lines * sm->card_line
         + (float)rows * sm->m->list_row) * s;
   sm->card_y       = (box_b - sm->card_h) * 0.5f;
   if (sm->card_y < 0.0f)
      sm->card_y = 0.0f;
   sm->card_rows_y  = sm->card_y + (SIMPLE_CARD_PAD + SIMPLE_CARD_GAP
         + (float)sm->card_lines * sm->card_line) * s;

   /* A tap confirms only on the first answer; anywhere else cancels */
   if (sm->card_confirm)
   {
      float px = (float)VIDEO_POS_X(sm->pointer.pos) - sm->left;
      float py = (float)VIDEO_POS_Y(sm->pointer.pos);
      menu_st->dialog_st.confirm_hover_ok =
            px >= SIMPLE_GUTTER * s && px < w - SIMPLE_GUTTER * s
         && py >= sm->card_rows_y
         && py <  sm->card_rows_y + sm->m->list_row * s;
   }
}

/* Simple's own lists keep the large type; every other list is one of
 * RetroArch's, drawn smaller. Ids, not titles, so renames don't matter.
 * In the Classic layout every list is RetroArch's, the Main Menu too. */
static void simple_set_page(simple_handle_t *sm, bool simple_layout)
{
   size_t i;
   const char *path  = NULL;
   const char *label = NULL;
   static const enum msg_hash_enums lists[] = {
      MENU_ENUM_LABEL_CONTENT_SETTINGS,    /* the Game menu */
      MENU_ENUM_LABEL_DEFERRED_SIMPLE_GAMES_LIST,
      MENU_ENUM_LABEL_DEFERRED_SIMPLE_GAMES_MORE_LIST,
      MENU_ENUM_LABEL_DEFERRED_SIMPLE_SETTINGS_LIST,
      MENU_ENUM_LABEL_DEFERRED_SIMPLE_HELP_LIST,
      MENU_ENUM_LABEL_DEFERRED_SIMPLE_CONTROLS_LIST,
      MENU_ENUM_LABEL_DEFERRED_SIMPLE_SCREEN_LIST,
      MENU_ENUM_LABEL_DEFERRED_SIMPLE_SOUND_LIST,
      MENU_ENUM_LABEL_DEFERRED_SIMPLE_SAVING_LIST,
      MENU_ENUM_LABEL_DEFERRED_SIMPLE_LIBRARY_LIST,
      MENU_ENUM_LABEL_DEFERRED_SIMPLE_ACCOUNTS_LIST,
      MENU_ENUM_LABEL_DEFERRED_SIMPLE_ACCESSIBILITY_LIST,
      MENU_ENUM_LABEL_DEFERRED_SIMPLE_INTERFACE_LIST,
      MENU_ENUM_LABEL_DEFERRED_SIMPLE_GAME_CONTROLS_LIST,
      MENU_ENUM_LABEL_DEFERRED_SIMPLE_GAME_SCREEN_LIST,
      MENU_ENUM_LABEL_DEFERRED_SIMPLE_DOWNLOADS_LIST,
      MENU_ENUM_LABEL_DEFERRED_SIMPLE_KEEP_LIST,
      MENU_ENUM_LABEL_DEFERRED_SIMPLE_SETUP_LIST
   };

   menu_entries_get_last_stack(&path, &label, NULL, NULL, NULL);
   /* A prompt keeps the page it covers */
   if (string_is_equal(label, MENU_ENUM_LABEL_INFO_SCREEN_STR))
      return;
   sm->opts    = sm->opt_path[0] && string_is_equal(path, sm->opt_path)
      && string_is_equal(label,
            MENU_ENUM_LABEL_DEFERRED_DROPDOWN_BOX_LIST_STR);
   sm->opts_color = sm->opts
      && atoi(sm->opt_path) == (int)MENU_ENUM_LABEL_MENU_SIMPLE_COLOR;
   sm->is_home = simple_layout && string_is_equal(label,
         msg_hash_to_str(MENU_ENUM_LABEL_MAIN_MENU));
   sm->full      = !sm->is_home;
   sm->settings_page = simple_layout && string_is_equal(label,
         msg_hash_to_str(MENU_ENUM_LABEL_DEFERRED_SIMPLE_SETTINGS_LIST));
   sm->downloads = simple_layout && string_is_equal(label, msg_hash_to_str(
            MENU_ENUM_LABEL_DEFERRED_SIMPLE_DOWNLOADS_LIST));
   sm->headed    = sm->downloads || sm->settings_page;
   sm->games     = simple_layout && string_is_equal(label, msg_hash_to_str(
            MENU_ENUM_LABEL_DEFERRED_SIMPLE_GAMES_LIST));
   sm->systems   = simple_layout && string_is_equal(label,
         MENU_ENUM_LABEL_PLAYLISTS_TAB_STR);
   sm->detail    = simple_layout && string_is_equal(label,
         MENU_ENUM_LABEL_DEFERRED_RPL_ENTRY_ACTIONS_STR);
   sm->playing   = simple_layout && string_is_equal(label,
         MENU_ENUM_LABEL_CONTENT_SETTINGS_STR);
   sm->add_page  = simple_layout && string_is_equal(label,
         MENU_ENUM_LABEL_ADD_CONTENT_LIST_STR);
   sm->cores     = simple_layout && string_is_equal(label,
         MENU_ENUM_LABEL_DEFERRED_CORE_UPDATER_LIST_STR);
   sm->touch_page = simple_layout && string_is_equal(label, msg_hash_to_str(
            MENU_ENUM_LABEL_DEFERRED_OVERLAY_TOUCH_LAYOUT_LIST));
   sm->all       = SIMPLE_ALL_NONE;
   if (simple_layout)
   {
      if (string_is_equal(label, msg_hash_to_str(
                  MENU_ENUM_LABEL_DEFERRED_INPUT_SETTINGS_LIST)))
         sm->all = SIMPLE_ALL_CONTROLS;
      else if (string_is_equal(label, msg_hash_to_str(
                  MENU_ENUM_LABEL_DEFERRED_PLAYLIST_SETTINGS_LIST)))
         sm->all = SIMPLE_ALL_LIBRARY;
      else if (string_is_equal(label, msg_hash_to_str(
                  MENU_ENUM_LABEL_DEFERRED_SAVING_SETTINGS_LIST)))
         sm->all = SIMPLE_ALL_SAVING;
      else if (string_is_equal(label, msg_hash_to_str(
                  MENU_ENUM_LABEL_DEFERRED_USER_INTERFACE_SETTINGS_LIST)))
         sm->all = SIMPLE_ALL_INTERFACE;
   }
   sm->setup     = simple_layout && string_is_equal(label,
         MENU_ENUM_LABEL_DEFERRED_SIMPLE_SETUP_LIST_STR);
   if (sm->add_page || sm->cores)
      sm->full   = false;
   if (!simple_layout || sm->is_home)
      return;
   for (i = 0; i < ARRAY_SIZE(lists); i++)
      if (string_is_equal(label, msg_hash_to_str(lists[i])))
      {
         sm->full = false;
         /* Not the Game menu's: they have rows of these, and few */
         if (     lists[i] >= MENU_ENUM_LABEL_DEFERRED_SIMPLE_CONTROLS_LIST
               && lists[i] <= MENU_ENUM_LABEL_DEFERRED_SIMPLE_INTERFACE_LIST)
            sm->headed = true;
         return;
      }
}

/* Test builds: a page line when the page changes, a sel line when the
 * selection moves, the rows again once the list is at rest somewhere new.
 * Rows are in window pixels, as the touch reader sees them. */
static void simple_log_state(simple_handle_t *sm, menu_list_t *menu_list,
      size_t selection, size_t size, unsigned dims)
{
   char title[NAME_MAX_LENGTH];
   size_t depth = menu_list ? MENU_LIST_GET_STACK_SIZE(menu_list, 0) : 0;

   title[0]     = '\0';
   if (sm->is_home)
      strlcpy(title, "Home", sizeof(title));
   else
      menu_entries_get_title(title, sizeof(title));

   if (     !string_is_equal(title, sm->log_title)
         || depth       != sm->log_depth
         || size        != sm->log_size
         || dims        != sm->log_dims
         || sm->gamepad != sm->log_gamepad)
   {
      strlcpy(sm->log_title, title, sizeof(sm->log_title));
      sm->log_depth   = depth;
      sm->log_size    = size;
      sm->log_dims    = dims;
      sm->log_gamepad = sm->gamepad;
      sm->log_sel     = selection;
      sm->log_scroll  = sm->scroll_y;
      sm->log_rows    = true;
      simple_log("page \"%s\" depth=%u mode=%s style=%s dims=%ux%u size=%u "
            "sel=%u", title, (unsigned)depth,
            sm->gamepad ? "gamepad" : "touch",
            sm->is_home ? "home" : (sm->full ? "full" : "list"),
            (unsigned)VIDEO_SCALE_W(dims), (unsigned)VIDEO_SCALE_H(dims),
            (unsigned)size, (unsigned)selection);
   }
   else if (selection != sm->log_sel)
   {
      sm->log_sel = selection;
      simple_log("sel %u", (unsigned)selection);
   }

   if (     !sm->dragging && !sm->bouncing
         && sm->pointer.y_accel > -0.5f && sm->pointer.y_accel < 0.5f
         && (     sm->scroll_y - sm->log_scroll >= 1.0f
               || sm->log_scroll - sm->scroll_y >= 1.0f))
   {
      sm->log_scroll = sm->scroll_y;
      sm->log_rows   = true;
      simple_log("scroll %d", (int)sm->scroll_y);
   }
}

/* Headings in RetroArch's own full lists, whose order stays as it is. A row
 * not named here is in the group of the one above. */
static void simple_find_all_heads(simple_handle_t *sm, const file_list_t *list)
{
   size_t i, j;
   enum msg_hash_enums last = MSG_UNKNOWN;
   static const struct
   {
      enum simple_all page;
      enum msg_hash_enums row;
      enum msg_hash_enums head;
   } rows[] = {
      { SIMPLE_ALL_CONTROLS, MENU_ENUM_LABEL_INPUT_RETROPAD_BINDS,
         MENU_ENUM_LABEL_VALUE_SIMPLE_HEAD_CONTROLLER },
      { SIMPLE_ALL_CONTROLS, MENU_ENUM_LABEL_INPUT_CONTROLLERS,
         MENU_ENUM_LABEL_VALUE_SIMPLE_HEAD_CONTROLLER },
      { SIMPLE_ALL_CONTROLS, MENU_ENUM_LABEL_INPUT_TURBO_FIRE_SETTINGS,
         MENU_ENUM_LABEL_VALUE_SIMPLE_HEAD_CONTROLLER },
      { SIMPLE_ALL_CONTROLS, MENU_ENUM_LABEL_INPUT_HOTKEY_BINDS,
         MENU_ENUM_LABEL_VALUE_SIMPLE_HEAD_CONTROLLER },
      { SIMPLE_ALL_CONTROLS, MENU_ENUM_LABEL_INPUT_MENU_SETTINGS,
         MENU_ENUM_LABEL_VALUE_SIMPLE_HEAD_CONTROLLER },
      { SIMPLE_ALL_CONTROLS, MENU_ENUM_LABEL_INPUT_SENSOR_SETTINGS,
         MENU_ENUM_LABEL_VALUE_SIMPLE_HEAD_CONTROLLER },
      { SIMPLE_ALL_CONTROLS, MENU_ENUM_LABEL_INPUT_HAPTIC_FEEDBACK_SETTINGS,
         MENU_ENUM_LABEL_VALUE_SIMPLE_HEAD_CONTROLLER },
      { SIMPLE_ALL_CONTROLS, MENU_ENUM_LABEL_INPUT_MAX_USERS,
         MENU_ENUM_LABEL_VALUE_SIMPLE_HEAD_CONTROLLER },
      { SIMPLE_ALL_CONTROLS, MENU_ENUM_LABEL_CONFIRM_QUIT,
         MENU_ENUM_LABEL_VALUE_SIMPLE_HEAD_CONFIRMATIONS },
      { SIMPLE_ALL_CONTROLS, MENU_ENUM_LABEL_CONFIRM_CLOSE,
         MENU_ENUM_LABEL_VALUE_SIMPLE_HEAD_CONFIRMATIONS },
      { SIMPLE_ALL_CONTROLS, MENU_ENUM_LABEL_CONFIRM_RESET,
         MENU_ENUM_LABEL_VALUE_SIMPLE_HEAD_CONFIRMATIONS },
      { SIMPLE_ALL_CONTROLS, MENU_ENUM_LABEL_INPUT_AUTO_MOUSE_GRAB,
         MENU_ENUM_LABEL_VALUE_SIMPLE_HEAD_MOUSE },
      { SIMPLE_ALL_CONTROLS, MENU_ENUM_LABEL_INPUT_AUTO_GAME_FOCUS,
         MENU_ENUM_LABEL_VALUE_SIMPLE_HEAD_MOUSE },
      { SIMPLE_ALL_CONTROLS, MENU_ENUM_LABEL_INPUT_AUTODETECT_ENABLE,
         MENU_ENUM_LABEL_VALUE_SIMPLE_HEAD_CONTROLLER_SETUP },
      { SIMPLE_ALL_CONTROLS, MENU_ENUM_LABEL_INPUT_REMAP_BINDS_ENABLE,
         MENU_ENUM_LABEL_VALUE_SIMPLE_HEAD_CONTROLLER_SETUP },
      { SIMPLE_ALL_CONTROLS, MENU_ENUM_LABEL_INPUT_REMAP_SORT_BY_CONTROLLER_ENABLE,
         MENU_ENUM_LABEL_VALUE_SIMPLE_HEAD_CONTROLLER_SETUP },
      { SIMPLE_ALL_CONTROLS, MENU_ENUM_LABEL_PAUSE_ON_DISCONNECT,
         MENU_ENUM_LABEL_VALUE_SIMPLE_HEAD_CONTROLLER_SETUP },
      { SIMPLE_ALL_CONTROLS, MENU_ENUM_LABEL_INPUT_ASSIGN_PORTS_ON_BUTTON_PRESS,
         MENU_ENUM_LABEL_VALUE_SIMPLE_HEAD_CONTROLLER_SETUP },
      { SIMPLE_ALL_CONTROLS, MENU_ENUM_LABEL_INPUT_ASSIGN_PORTS_KEYBOARD,
         MENU_ENUM_LABEL_VALUE_SIMPLE_HEAD_CONTROLLER_SETUP },
      { SIMPLE_ALL_CONTROLS, MENU_ENUM_LABEL_INPUT_ROTATION,
         MENU_ENUM_LABEL_VALUE_SIMPLE_HEAD_DPAD },
      { SIMPLE_ALL_CONTROLS, MENU_ENUM_LABEL_INPUT_SOCD_HORIZONTAL,
         MENU_ENUM_LABEL_VALUE_SIMPLE_HEAD_DPAD },
      { SIMPLE_ALL_CONTROLS, MENU_ENUM_LABEL_INPUT_SOCD_VERTICAL,
         MENU_ENUM_LABEL_VALUE_SIMPLE_HEAD_DPAD },
      { SIMPLE_ALL_CONTROLS, MENU_ENUM_LABEL_INPUT_ICADE_ENABLE,
         MENU_ENUM_LABEL_VALUE_SIMPLE_HEAD_KEYBOARD },
      { SIMPLE_ALL_CONTROLS, MENU_ENUM_LABEL_INPUT_SMALL_KEYBOARD_ENABLE,
         MENU_ENUM_LABEL_VALUE_SIMPLE_HEAD_KEYBOARD },
      { SIMPLE_ALL_CONTROLS, MENU_ENUM_LABEL_INPUT_KEYBOARD_GAMEPAD_MAPPING_TYPE,
         MENU_ENUM_LABEL_VALUE_SIMPLE_HEAD_KEYBOARD },
      { SIMPLE_ALL_CONTROLS, MENU_ENUM_LABEL_INPUT_DESCRIPTOR_LABEL_SHOW,
         MENU_ENUM_LABEL_VALUE_SIMPLE_HEAD_BUTTON_NAMES },
      { SIMPLE_ALL_CONTROLS, MENU_ENUM_LABEL_INPUT_DESCRIPTOR_HIDE_UNBOUND,
         MENU_ENUM_LABEL_VALUE_SIMPLE_HEAD_BUTTON_NAMES },
      { SIMPLE_ALL_CONTROLS, MENU_ENUM_LABEL_INPUT_BUTTON_AXIS_THRESHOLD,
         MENU_ENUM_LABEL_VALUE_SIMPLE_HEAD_STICKS },
      { SIMPLE_ALL_CONTROLS, MENU_ENUM_LABEL_INPUT_TRIGGER_FULL_RANGE,
         MENU_ENUM_LABEL_VALUE_SIMPLE_HEAD_STICKS },
      { SIMPLE_ALL_CONTROLS, MENU_ENUM_LABEL_INPUT_ANALOG_DEADZONE,
         MENU_ENUM_LABEL_VALUE_SIMPLE_HEAD_STICKS },
      { SIMPLE_ALL_CONTROLS, MENU_ENUM_LABEL_INPUT_TOUCH_ENABLE,
         MENU_ENUM_LABEL_VALUE_SIMPLE_HEAD_TOUCH },
      { SIMPLE_ALL_CONTROLS, MENU_ENUM_LABEL_INPUT_PREFER_FRONT_TOUCH,
         MENU_ENUM_LABEL_VALUE_SIMPLE_HEAD_TOUCH },
      { SIMPLE_ALL_CONTROLS, MENU_ENUM_LABEL_INPUT_TOUCH_SCALE,
         MENU_ENUM_LABEL_VALUE_SIMPLE_HEAD_TOUCH },
#if defined(UDEV_TOUCH_SUPPORT)
      { SIMPLE_ALL_CONTROLS, MENU_ENUM_LABEL_INPUT_TOUCH_VMOUSE_POINTER,
         MENU_ENUM_LABEL_VALUE_SIMPLE_HEAD_TOUCH },
#endif
      { SIMPLE_ALL_CONTROLS, MENU_ENUM_LABEL_INPUT_BIND_TIMEOUT,
         MENU_ENUM_LABEL_VALUE_SIMPLE_HEAD_SETTING_BUTTONS },
      { SIMPLE_ALL_CONTROLS, MENU_ENUM_LABEL_INPUT_BIND_HOLD,
         MENU_ENUM_LABEL_VALUE_SIMPLE_HEAD_SETTING_BUTTONS },
#if defined(ANDROID)
      { SIMPLE_ALL_CONTROLS, MENU_ENUM_LABEL_ANDROID_INPUT_DISCONNECT_WORKAROUND,
         MENU_ENUM_LABEL_VALUE_SIMPLE_HEAD_STYLUS },
      { SIMPLE_ALL_CONTROLS, MENU_ENUM_LABEL_INPUT_STYLUS_ENABLE,
         MENU_ENUM_LABEL_VALUE_SIMPLE_HEAD_STYLUS },
#endif
#if defined(HAVE_DINPUT) || defined(HAVE_WINRAWINPUT)
      { SIMPLE_ALL_CONTROLS, MENU_ENUM_LABEL_INPUT_NOWINKEY_ENABLE,
         MENU_ENUM_LABEL_VALUE_SIMPLE_HEAD_INPUT_SYSTEM },
#endif
#if defined(_WIN32) && defined(HAVE_WINRAWINPUT)
      { SIMPLE_ALL_CONTROLS, MENU_ENUM_LABEL_INPUT_WINRAW_XINPUT_ENABLE,
         MENU_ENUM_LABEL_VALUE_SIMPLE_HEAD_INPUT_SYSTEM },
#endif
#if defined(ANDROID)
      { SIMPLE_ALL_CONTROLS, MENU_ENUM_LABEL_INPUT_BLOCK_TIMEOUT,
         MENU_ENUM_LABEL_VALUE_SIMPLE_HEAD_INPUT_SYSTEM },
#endif
      { SIMPLE_ALL_CONTROLS, MENU_ENUM_LABEL_INPUT_JOYPAD_BACKGROUND,
         MENU_ENUM_LABEL_VALUE_SIMPLE_HEAD_INPUT_SYSTEM },
#if defined(_WIN32) && defined(HAVE_WINRAWINPUT)
      { SIMPLE_ALL_CONTROLS, MENU_ENUM_LABEL_INPUT_KEYBOARD_BACKGROUND,
         MENU_ENUM_LABEL_VALUE_SIMPLE_HEAD_INPUT_SYSTEM },
#endif
      { SIMPLE_ALL_CONTROLS, MENU_ENUM_LABEL_INPUT_POLL_TYPE_BEHAVIOR,
         MENU_ENUM_LABEL_VALUE_SIMPLE_HEAD_INPUT_SYSTEM },
      { SIMPLE_ALL_CONTROLS, MENU_ENUM_LABEL_INPUT_DRIVER,
         MENU_ENUM_LABEL_VALUE_SIMPLE_HEAD_INPUT_SYSTEM },
      { SIMPLE_ALL_CONTROLS, MENU_ENUM_LABEL_JOYPAD_DRIVER,
         MENU_ENUM_LABEL_VALUE_SIMPLE_HEAD_INPUT_SYSTEM },
#if defined(ANDROID)
      { SIMPLE_ALL_CONTROLS, MENU_ENUM_LABEL_INPUT_SELECT_PHYSICAL_KEYBOARD,
         MENU_ENUM_LABEL_VALUE_SIMPLE_HEAD_KEYBOARD },
      { SIMPLE_ALL_CONTROLS, MENU_ENUM_LABEL_INPUT_ANDROID_SYSTEM_KEYBOARD,
         MENU_ENUM_LABEL_VALUE_SIMPLE_HEAD_KEYBOARD },
#endif
#if defined(HAVE_SDL3)
      { SIMPLE_ALL_CONTROLS, MENU_ENUM_LABEL_INPUT_SDL3_SYSTEM_KEYBOARD,
         MENU_ENUM_LABEL_VALUE_SIMPLE_HEAD_KEYBOARD },
#endif
      { SIMPLE_ALL_LIBRARY, MENU_ENUM_LABEL_PLAYLIST_MANAGER_LIST,
         MENU_ENUM_LABEL_VALUE_SIMPLE_HEAD_GAME_LISTS },
#if defined(HAVE_NETWORKING)
      { SIMPLE_ALL_LIBRARY, MENU_ENUM_LABEL_NETWORK_ON_DEMAND_THUMBNAILS,
         MENU_ENUM_LABEL_VALUE_SIMPLE_BOX_ART },
#endif
      { SIMPLE_ALL_LIBRARY, MENU_ENUM_LABEL_PLAYLIST_USE_FILENAME,
         MENU_ENUM_LABEL_VALUE_SIMPLE_BOX_ART },
      { SIMPLE_ALL_LIBRARY, MENU_ENUM_LABEL_PLAYLIST_ALLOW_NON_PNG,
         MENU_ENUM_LABEL_VALUE_SIMPLE_BOX_ART },
      { SIMPLE_ALL_LIBRARY, MENU_ENUM_LABEL_MENU_SINGLECLICK_PLAYLISTS,
         MENU_ENUM_LABEL_VALUE_SIMPLE_HEAD_HISTORY },
      { SIMPLE_ALL_LIBRARY, MENU_ENUM_LABEL_HISTORY_LIST_ENABLE,
         MENU_ENUM_LABEL_VALUE_SIMPLE_HEAD_HISTORY },
      { SIMPLE_ALL_LIBRARY, MENU_ENUM_LABEL_CONTENT_HISTORY_SIZE,
         MENU_ENUM_LABEL_VALUE_SIMPLE_HEAD_HISTORY },
      { SIMPLE_ALL_LIBRARY, MENU_ENUM_LABEL_CONTENT_FAVORITES_SIZE,
         MENU_ENUM_LABEL_VALUE_SIMPLE_HEAD_HISTORY },
      { SIMPLE_ALL_LIBRARY, MENU_ENUM_LABEL_OZONE_TRUNCATE_PLAYLIST_NAME,
         MENU_ENUM_LABEL_VALUE_SIMPLE_HEAD_NAMES },
      { SIMPLE_ALL_LIBRARY, MENU_ENUM_LABEL_OZONE_SORT_AFTER_TRUNCATE_PLAYLIST_NAME,
         MENU_ENUM_LABEL_VALUE_SIMPLE_HEAD_NAMES },
      { SIMPLE_ALL_LIBRARY, MENU_ENUM_LABEL_PLAYLIST_SORT_ALPHABETICAL,
         MENU_ENUM_LABEL_VALUE_SIMPLE_HEAD_NAMES },
      { SIMPLE_ALL_LIBRARY, MENU_ENUM_LABEL_PLAYLIST_PORTABLE_PATHS,
         MENU_ENUM_LABEL_VALUE_SIMPLE_HEAD_EDITING },
      { SIMPLE_ALL_LIBRARY, MENU_ENUM_LABEL_PLAYLIST_ENTRY_RENAME,
         MENU_ENUM_LABEL_VALUE_SIMPLE_HEAD_EDITING },
      { SIMPLE_ALL_LIBRARY, MENU_ENUM_LABEL_PLAYLIST_ENTRY_REMOVE,
         MENU_ENUM_LABEL_VALUE_SIMPLE_HEAD_EDITING },
      { SIMPLE_ALL_LIBRARY, MENU_ENUM_LABEL_PLAYLIST_SHOW_INLINE_CORE_NAME,
         MENU_ENUM_LABEL_VALUE_SIMPLE_HEAD_LIST_DETAILS },
      { SIMPLE_ALL_LIBRARY, MENU_ENUM_LABEL_PLAYLIST_SHOW_HISTORY_ICONS,
         MENU_ENUM_LABEL_VALUE_SIMPLE_HEAD_LIST_DETAILS },
      { SIMPLE_ALL_LIBRARY, MENU_ENUM_LABEL_PLAYLIST_SHOW_ENTRY_IDX,
         MENU_ENUM_LABEL_VALUE_SIMPLE_HEAD_LIST_DETAILS },
      { SIMPLE_ALL_LIBRARY, MENU_ENUM_LABEL_PLAYLIST_SHOW_SUBLABELS,
         MENU_ENUM_LABEL_VALUE_SIMPLE_HEAD_LIST_DETAILS },
      { SIMPLE_ALL_LIBRARY, MENU_ENUM_LABEL_PLAYLIST_FUZZY_ARCHIVE_MATCH,
         MENU_ENUM_LABEL_VALUE_SIMPLE_HEAD_SCANNING },
      { SIMPLE_ALL_LIBRARY, MENU_ENUM_LABEL_SCAN_WITHOUT_CORE_MATCH,
         MENU_ENUM_LABEL_VALUE_SIMPLE_HEAD_SCANNING },
      { SIMPLE_ALL_LIBRARY, MENU_ENUM_LABEL_SCAN_SERIAL_AND_CRC,
         MENU_ENUM_LABEL_VALUE_SIMPLE_HEAD_SCANNING },
      { SIMPLE_ALL_LIBRARY, MENU_ENUM_LABEL_CONTENT_RUNTIME_LOG,
         MENU_ENUM_LABEL_VALUE_SIMPLE_HEAD_PLAY_TIME },
      { SIMPLE_ALL_LIBRARY, MENU_ENUM_LABEL_CONTENT_RUNTIME_LOG_AGGREGATE,
         MENU_ENUM_LABEL_VALUE_SIMPLE_HEAD_PLAY_TIME },
      { SIMPLE_ALL_LIBRARY, MENU_ENUM_LABEL_PLAYLIST_USE_OLD_FORMAT,
         MENU_ENUM_LABEL_VALUE_SIMPLE_HEAD_LIST_FILES },
      { SIMPLE_ALL_LIBRARY, MENU_ENUM_LABEL_PLAYLIST_COMPRESSION,
         MENU_ENUM_LABEL_VALUE_SIMPLE_HEAD_LIST_FILES },
#if HAVE_CLOUDSYNC
      { SIMPLE_ALL_SAVING, MENU_ENUM_LABEL_CLOUD_SYNC_SETTINGS,
         MENU_ENUM_LABEL_VALUE_CLOUD_SYNC_SETTINGS },
#endif
      { SIMPLE_ALL_SAVING, MENU_ENUM_LABEL_SORT_SAVEFILES_ENABLE,
         MENU_ENUM_LABEL_VALUE_SIMPLE_HEAD_SAVE_FILES },
      { SIMPLE_ALL_SAVING, MENU_ENUM_LABEL_SORT_SAVEFILES_BY_CONTENT_ENABLE,
         MENU_ENUM_LABEL_VALUE_SIMPLE_HEAD_SAVE_FILES },
      { SIMPLE_ALL_SAVING, MENU_ENUM_LABEL_SAVEFILES_IN_CONTENT_DIR_ENABLE,
         MENU_ENUM_LABEL_VALUE_SIMPLE_HEAD_SAVE_FILES },
#if defined(HAVE_COMPRESSION)
      { SIMPLE_ALL_SAVING, MENU_ENUM_LABEL_SAVE_FILE_COMPRESSION,
         MENU_ENUM_LABEL_VALUE_SIMPLE_HEAD_SAVE_FILES },
#endif
      { SIMPLE_ALL_SAVING, MENU_ENUM_LABEL_AUTOSAVE_INTERVAL,
         MENU_ENUM_LABEL_VALUE_SIMPLE_HEAD_SAVE_FILES },
      { SIMPLE_ALL_SAVING, MENU_ENUM_LABEL_BLOCK_SRAM_OVERWRITE,
         MENU_ENUM_LABEL_VALUE_SIMPLE_HEAD_SAVE_FILES },
      { SIMPLE_ALL_SAVING, MENU_ENUM_LABEL_SORT_SAVESTATES_ENABLE,
         MENU_ENUM_LABEL_VALUE_SIMPLE_HEAD_SAVE_STATES },
      { SIMPLE_ALL_SAVING, MENU_ENUM_LABEL_SORT_SAVESTATES_BY_CONTENT_ENABLE,
         MENU_ENUM_LABEL_VALUE_SIMPLE_HEAD_SAVE_STATES },
      { SIMPLE_ALL_SAVING, MENU_ENUM_LABEL_SAVESTATES_IN_CONTENT_DIR_ENABLE,
         MENU_ENUM_LABEL_VALUE_SIMPLE_HEAD_SAVE_STATES },
      { SIMPLE_ALL_SAVING, MENU_ENUM_LABEL_SAVESTATE_AUTO_SAVE,
         MENU_ENUM_LABEL_VALUE_SIMPLE_HEAD_SAVE_STATES },
      { SIMPLE_ALL_SAVING, MENU_ENUM_LABEL_SAVESTATE_AUTO_LOAD,
         MENU_ENUM_LABEL_VALUE_SIMPLE_HEAD_SAVE_STATES },
      { SIMPLE_ALL_SAVING, MENU_ENUM_LABEL_REPLAY_AUTO_INDEX,
         MENU_ENUM_LABEL_VALUE_SIMPLE_HEAD_REPLAYS },
      { SIMPLE_ALL_SAVING, MENU_ENUM_LABEL_REPLAY_MAX_KEEP,
         MENU_ENUM_LABEL_VALUE_SIMPLE_HEAD_REPLAYS },
      { SIMPLE_ALL_SAVING, MENU_ENUM_LABEL_REPLAY_CHECKPOINT_INTERVAL,
         MENU_ENUM_LABEL_VALUE_SIMPLE_HEAD_REPLAYS },
      { SIMPLE_ALL_SAVING, MENU_ENUM_LABEL_SORT_SCREENSHOTS_BY_CONTENT_ENABLE,
         MENU_ENUM_LABEL_VALUE_SIMPLE_HEAD_SCREENSHOTS },
      { SIMPLE_ALL_SAVING, MENU_ENUM_LABEL_SCREENSHOTS_IN_CONTENT_DIR_ENABLE,
         MENU_ENUM_LABEL_VALUE_SIMPLE_HEAD_SCREENSHOTS },
      { SIMPLE_ALL_SAVING, MENU_ENUM_LABEL_VIDEO_GPU_SCREENSHOT,
         MENU_ENUM_LABEL_VALUE_SIMPLE_HEAD_SCREENSHOTS },
      { SIMPLE_ALL_SAVING, MENU_ENUM_LABEL_CONTENT_RUNTIME_LOG,
         MENU_ENUM_LABEL_VALUE_SIMPLE_HEAD_PLAY_TIME },
      { SIMPLE_ALL_SAVING, MENU_ENUM_LABEL_CONTENT_RUNTIME_LOG_AGGREGATE,
         MENU_ENUM_LABEL_VALUE_SIMPLE_HEAD_PLAY_TIME },
#if defined(HAVE_COMPRESSION) && defined(HAVE_RZSTD)
      { SIMPLE_ALL_SAVING, MENU_ENUM_LABEL_SAVE_COMPRESSION_CODEC,
         MENU_ENUM_LABEL_VALUE_SIMPLE_HEAD_COMPRESSION },
#endif
      { SIMPLE_ALL_INTERFACE, MENU_ENUM_LABEL_MENU_SETTINGS,
         MENU_ENUM_LABEL_VALUE_SIMPLE_HEAD_MENU },
      { SIMPLE_ALL_INTERFACE, MENU_ENUM_LABEL_MENU_VIEWS_SETTINGS,
         MENU_ENUM_LABEL_VALUE_SIMPLE_HEAD_MENU },
      { SIMPLE_ALL_INTERFACE, MENU_ENUM_LABEL_INPUT_MENU_SETTINGS,
         MENU_ENUM_LABEL_VALUE_SIMPLE_HEAD_MENU },
      { SIMPLE_ALL_INTERFACE, MENU_ENUM_LABEL_ONSCREEN_NOTIFICATIONS_SETTINGS,
         MENU_ENUM_LABEL_VALUE_SIMPLE_HEAD_MENU },
#if defined(HAVE_OVERLAY)
      { SIMPLE_ALL_INTERFACE, MENU_ENUM_LABEL_ONSCREEN_OVERLAY_SETTINGS,
         MENU_ENUM_LABEL_VALUE_SIMPLE_HEAD_MENU },
#endif
      { SIMPLE_ALL_INTERFACE, MENU_ENUM_LABEL_MENU_FILE_BROWSER_SETTINGS,
         MENU_ENUM_LABEL_VALUE_SIMPLE_HEAD_MENU },
      { SIMPLE_ALL_INTERFACE, MENU_ENUM_LABEL_PAUSE_LIBRETRO,
         MENU_ENUM_LABEL_VALUE_SIMPLE_HEAD_PAUSING },
      { SIMPLE_ALL_INTERFACE, MENU_ENUM_LABEL_PAUSE_NONACTIVE,
         MENU_ENUM_LABEL_VALUE_SIMPLE_HEAD_PAUSING },
      { SIMPLE_ALL_INTERFACE, MENU_ENUM_LABEL_PAUSE_ON_DISCONNECT,
         MENU_ENUM_LABEL_VALUE_SIMPLE_HEAD_PAUSING },
      { SIMPLE_ALL_INTERFACE, MENU_ENUM_LABEL_MENU_SAVESTATE_RESUME,
         MENU_ENUM_LABEL_VALUE_SIMPLE_HEAD_RESUMING },
      { SIMPLE_ALL_INTERFACE, MENU_ENUM_LABEL_MENU_INSERT_DISK_RESUME,
         MENU_ENUM_LABEL_VALUE_SIMPLE_HEAD_RESUMING },
      { SIMPLE_ALL_INTERFACE, MENU_ENUM_LABEL_QUIT_ON_CLOSE_CONTENT,
         MENU_ENUM_LABEL_VALUE_SIMPLE_HEAD_RESUMING },
      { SIMPLE_ALL_INTERFACE, MENU_ENUM_LABEL_MENU_REMEMBER_SELECTION,
         MENU_ENUM_LABEL_VALUE_SIMPLE_HEAD_OPENING },
      { SIMPLE_ALL_INTERFACE, MENU_ENUM_LABEL_MENU_STARTUP_PAGE,
         MENU_ENUM_LABEL_VALUE_SIMPLE_HEAD_OPENING },
      { SIMPLE_ALL_INTERFACE, MENU_ENUM_LABEL_MENU_SIMPLE_COLOR,
         MENU_ENUM_LABEL_VALUE_SIMPLE_HEAD_APPEARANCE },
      { SIMPLE_ALL_INTERFACE, MENU_ENUM_LABEL_MENU_SIMPLE_LIGHT_MODE,
         MENU_ENUM_LABEL_VALUE_SIMPLE_HEAD_APPEARANCE },
      { SIMPLE_ALL_INTERFACE, MENU_ENUM_LABEL_CONFIRM_QUIT,
         MENU_ENUM_LABEL_VALUE_SIMPLE_HEAD_CONFIRMATIONS },
      { SIMPLE_ALL_INTERFACE, MENU_ENUM_LABEL_CONFIRM_CLOSE,
         MENU_ENUM_LABEL_VALUE_SIMPLE_HEAD_CONFIRMATIONS },
      { SIMPLE_ALL_INTERFACE, MENU_ENUM_LABEL_CONFIRM_RESET,
         MENU_ENUM_LABEL_VALUE_SIMPLE_HEAD_CONFIRMATIONS },
      { SIMPLE_ALL_INTERFACE, MENU_ENUM_LABEL_NAVIGATION_WRAPAROUND,
         MENU_ENUM_LABEL_VALUE_SIMPLE_HEAD_ACCESS },
      { SIMPLE_ALL_INTERFACE, MENU_ENUM_LABEL_SHOW_ADVANCED_SETTINGS,
         MENU_ENUM_LABEL_VALUE_SIMPLE_HEAD_ACCESS },
      { SIMPLE_ALL_INTERFACE, MENU_ENUM_LABEL_MENU_ENABLE_KIOSK_MODE,
         MENU_ENUM_LABEL_VALUE_SIMPLE_HEAD_ACCESS },
      { SIMPLE_ALL_INTERFACE, MENU_ENUM_LABEL_THREADED_DATA_RUNLOOP_ENABLE,
         MENU_ENUM_LABEL_VALUE_SIMPLE_HEAD_PERFORMANCE },
      { SIMPLE_ALL_INTERFACE, MENU_ENUM_LABEL_THREAD_PREFER_FAST_CORES,
         MENU_ENUM_LABEL_VALUE_SIMPLE_HEAD_PERFORMANCE },
      { SIMPLE_ALL_INTERFACE, MENU_ENUM_LABEL_VIDEO_THREAD_PRIORITY,
         MENU_ENUM_LABEL_VALUE_SIMPLE_HEAD_PERFORMANCE },
      { SIMPLE_ALL_INTERFACE, MENU_ENUM_LABEL_MAIN_THREAD_PRIORITY,
         MENU_ENUM_LABEL_VALUE_SIMPLE_HEAD_PERFORMANCE },
      { SIMPLE_ALL_INTERFACE, MENU_ENUM_LABEL_MENU_SCREENSAVER_TIMEOUT,
         MENU_ENUM_LABEL_VALUE_SIMPLE_HEAD_SCREENSAVER },
      { SIMPLE_ALL_INTERFACE, MENU_ENUM_LABEL_MENU_SCREENSAVER_ANIMATION,
         MENU_ENUM_LABEL_VALUE_SIMPLE_HEAD_SCREENSAVER },
#if !TARGET_OS_OSX
      { SIMPLE_ALL_INTERFACE, MENU_ENUM_LABEL_VIDEO_DISABLE_COMPOSITION,
         MENU_ENUM_LABEL_VALUE_SIMPLE_HEAD_DESKTOP },
#endif
#if defined(HAVE_COMPANION_WIMP)
      { SIMPLE_ALL_INTERFACE, MENU_ENUM_LABEL_UI_COMPANION_ENABLE,
         MENU_ENUM_LABEL_VALUE_SIMPLE_HEAD_DESKTOP },
      { SIMPLE_ALL_INTERFACE, MENU_ENUM_LABEL_UI_COMPANION_START_ON_BOOT,
         MENU_ENUM_LABEL_VALUE_SIMPLE_HEAD_DESKTOP },
      { SIMPLE_ALL_INTERFACE, MENU_ENUM_LABEL_DESKTOP_MENU_ENABLE,
         MENU_ENUM_LABEL_VALUE_SIMPLE_HEAD_DESKTOP },
#endif
      { SIMPLE_ALL_INTERFACE, MENU_ENUM_LABEL_APPICON_SETTINGS,
         MENU_ENUM_LABEL_VALUE_SIMPLE_HEAD_GENERAL },
      { SIMPLE_ALL_INTERFACE, MENU_ENUM_LABEL_USER_LANGUAGE,
         MENU_ENUM_LABEL_VALUE_SIMPLE_HEAD_GENERAL },
      { SIMPLE_ALL_INTERFACE, MENU_ENUM_LABEL_MENU_DRIVER,
         MENU_ENUM_LABEL_VALUE_SIMPLE_HEAD_GENERAL },
      { SIMPLE_ALL_INTERFACE, MENU_ENUM_LABEL_MENU_LAYOUT,
         MENU_ENUM_LABEL_VALUE_SIMPLE_HEAD_FORMAT },
      { SIMPLE_ALL_INTERFACE, MENU_ENUM_LABEL_MENU_SIMPLE_GAMEPAD_MODE,
         MENU_ENUM_LABEL_VALUE_SIMPLE_HEAD_FORMAT }
   };

   for (i = 0; i < list->size && sm->heads < SIMPLE_HEADS; i++)
      for (j = 0; j < ARRAY_SIZE(rows); j++)
      {
         if (     rows[j].page != sm->all || rows[j].head == last
               || !string_is_equal(list->list[i].label,
                  msg_hash_to_str(rows[j].row)))
            continue;
         last                        = rows[j].head;
         sm->head_row[sm->heads]     = i;
         sm->head_name[sm->heads++]  = last;
         break;
      }
}

/* Headings for groups of rows, on Downloads and the Settings pages. A row
 * named here starts its group, if it is not in it already. */
static void simple_find_heads(simple_handle_t *sm, const file_list_t *list)
{
   size_t i, j;
   enum msg_hash_enums last = MSG_UNKNOWN;
   static const enum msg_hash_enums rows[][2] = {
      { MENU_ENUM_LABEL_UPDATE_INSTALLED_CORES,
         MENU_ENUM_LABEL_VALUE_SIMPLE_NAME_CORES },
      { MENU_ENUM_LABEL_CORE_UPDATER_LIST,
         MENU_ENUM_LABEL_VALUE_SIMPLE_NAME_CORES },
      { MENU_ENUM_LABEL_UPDATE_CHEATS,
         MENU_ENUM_LABEL_VALUE_SIMPLE_HEAD_OTHER_DOWNLOADS },
      { MENU_ENUM_LABEL_UPDATE_DATABASES,
         MENU_ENUM_LABEL_VALUE_SIMPLE_HEAD_OTHER_DOWNLOADS },
      { MENU_ENUM_LABEL_UPDATE_OVERLAYS,
         MENU_ENUM_LABEL_VALUE_SIMPLE_HEAD_OTHER_DOWNLOADS },
      { MENU_ENUM_LABEL_UPDATE_CG_SHADERS,
         MENU_ENUM_LABEL_VALUE_SIMPLE_HEAD_OTHER_DOWNLOADS },
      { MENU_ENUM_LABEL_UPDATE_GLSL_SHADERS,
         MENU_ENUM_LABEL_VALUE_SIMPLE_HEAD_OTHER_DOWNLOADS },
      { MENU_ENUM_LABEL_UPDATE_SLANG_SHADERS,
         MENU_ENUM_LABEL_VALUE_SIMPLE_HEAD_OTHER_DOWNLOADS },
      { MENU_ENUM_LABEL_UPDATE_CORE_INFO_FILES,
         MENU_ENUM_LABEL_VALUE_SIMPLE_HEAD_UPDATE_FILES },
      { MENU_ENUM_LABEL_UPDATE_ASSETS,
         MENU_ENUM_LABEL_VALUE_SIMPLE_HEAD_UPDATE_FILES },
      { MENU_ENUM_LABEL_UPDATE_AUTOCONFIG_PROFILES,
         MENU_ENUM_LABEL_VALUE_SIMPLE_HEAD_UPDATE_FILES },
      { MENU_ENUM_LABEL_UPDATER_SETTINGS,
         MENU_ENUM_LABEL_VALUE_SIMPLE_SETTINGS },
      { MENU_ENUM_LABEL_SIMPLE_CONTROLS,
         MENU_ENUM_LABEL_VALUE_SIMPLE_HEAD_PLAYING },
      { MENU_ENUM_LABEL_SIMPLE_SCREEN,
         MENU_ENUM_LABEL_VALUE_SIMPLE_HEAD_PLAYING },
      { MENU_ENUM_LABEL_SIMPLE_SOUND,
         MENU_ENUM_LABEL_VALUE_SIMPLE_HEAD_PLAYING },
      { MENU_ENUM_LABEL_SIMPLE_SAVING,
         MENU_ENUM_LABEL_VALUE_SIMPLE_HEAD_PLAYING },
      { MENU_ENUM_LABEL_SIMPLE_LIBRARY,
         MENU_ENUM_LABEL_VALUE_SIMPLE_HEAD_GAMES_ACCOUNTS },
      { MENU_ENUM_LABEL_SIMPLE_ACCOUNTS,
         MENU_ENUM_LABEL_VALUE_SIMPLE_HEAD_GAMES_ACCOUNTS },
      { MENU_ENUM_LABEL_SIMPLE_ACCESSIBILITY,
         MENU_ENUM_LABEL_VALUE_SIMPLE_HEAD_MENU },
      { MENU_ENUM_LABEL_SIMPLE_INTERFACE,
         MENU_ENUM_LABEL_VALUE_SIMPLE_HEAD_MENU },
      { MENU_ENUM_LABEL_INPUT_OVERLAY_ENABLE,
         MENU_ENUM_LABEL_VALUE_SIMPLE_HEAD_TOUCH },
      { MENU_ENUM_LABEL_OVERLAY_TOUCH_LAYOUT,
         MENU_ENUM_LABEL_VALUE_SIMPLE_HEAD_TOUCH },
      { MENU_ENUM_LABEL_ENABLE_DEVICE_VIBRATION,
         MENU_ENUM_LABEL_VALUE_SIMPLE_HEAD_TOUCH },
      { MENU_ENUM_LABEL_INPUT_RETROPAD_BINDS,
         MENU_ENUM_LABEL_VALUE_SIMPLE_HEAD_CONTROLLER },
      { MENU_ENUM_LABEL_INPUT_MENU_ENUM_TOGGLE_GAMEPAD_COMBO,
         MENU_ENUM_LABEL_VALUE_SIMPLE_HEAD_CONTROLLER },
      { MENU_ENUM_LABEL_MENU_INPUT_SWAP_OK_CANCEL,
         MENU_ENUM_LABEL_VALUE_SIMPLE_HEAD_CONTROLLER },
      { MENU_ENUM_LABEL_INPUT_HOTKEY_BINDS,
         MENU_ENUM_LABEL_VALUE_SIMPLE_HEAD_CONTROLLER },
      { MENU_ENUM_LABEL_VIDEO_SMOOTH,
         MENU_ENUM_LABEL_VALUE_SIMPLE_HEAD_PICTURE },
      { MENU_ENUM_LABEL_VIDEO_ASPECT_RATIO_INDEX,
         MENU_ENUM_LABEL_VALUE_SIMPLE_HEAD_PICTURE },
      { MENU_ENUM_LABEL_ORIENTATION_LOCK,
         MENU_ENUM_LABEL_VALUE_SIMPLE_HEAD_DISPLAY },
      { MENU_ENUM_LABEL_VIDEO_NOTCH_WRITE_OVER,
         MENU_ENUM_LABEL_VALUE_SIMPLE_HEAD_DISPLAY },
      { MENU_ENUM_LABEL_FPS_SHOW,
         MENU_ENUM_LABEL_VALUE_SIMPLE_HEAD_DISPLAY },
      { MENU_ENUM_LABEL_SAVESTATE_AUTO_LOAD,
         MENU_ENUM_LABEL_VALUE_SIMPLE_HEAD_SAVE_STATES },
      { MENU_ENUM_LABEL_SAVESTATE_AUTO_SAVE,
         MENU_ENUM_LABEL_VALUE_SIMPLE_HEAD_SAVE_STATES },
      { MENU_ENUM_LABEL_SAVESTATE_AUTO_INDEX,
         MENU_ENUM_LABEL_VALUE_SIMPLE_HEAD_SAVE_STATES },
      { MENU_ENUM_LABEL_SAVESTATE_MAX_KEEP,
         MENU_ENUM_LABEL_VALUE_SIMPLE_HEAD_SAVE_STATES },
      { MENU_ENUM_LABEL_AUTOSAVE_INTERVAL,
         MENU_ENUM_LABEL_VALUE_SIMPLE_HEAD_SAVES_SYNC },
      { MENU_ENUM_LABEL_CLOUD_SYNC_SETTINGS,
         MENU_ENUM_LABEL_VALUE_SIMPLE_HEAD_SAVES_SYNC },
      { MENU_ENUM_LABEL_USER_LANGUAGE,
         MENU_ENUM_LABEL_VALUE_SIMPLE_HEAD_GENERAL },
      { MENU_ENUM_LABEL_ONSCREEN_NOTIFICATIONS_SETTINGS,
         MENU_ENUM_LABEL_VALUE_SIMPLE_HEAD_GENERAL },
      { MENU_ENUM_LABEL_MENU_ENABLE_KIOSK_MODE,
         MENU_ENUM_LABEL_VALUE_SIMPLE_HEAD_GENERAL },
      { MENU_ENUM_LABEL_MENU_LAYOUT,
         MENU_ENUM_LABEL_VALUE_SIMPLE_HEAD_FORMAT },
      { MENU_ENUM_LABEL_MENU_SIMPLE_COLOR,
         MENU_ENUM_LABEL_VALUE_SIMPLE_HEAD_APPEARANCE },
      { MENU_ENUM_LABEL_MENU_SIMPLE_GAMEPAD_MODE,
         MENU_ENUM_LABEL_VALUE_SIMPLE_HEAD_FORMAT }
   };

   sm->heads    = 0;
   sm->head_h   = sm->m->list_row * 0.72f * sm->scale;
   sm->head_gap = SIMPLE_HEAD_GAP * sm->scale * (sm->gamepad ? 0.5f : 1.0f);
   if (sm->playing)
      return;
   if (sm->add_page && list && list->size > 1)
   {
      sm->heads        = 1;
      sm->head_row[0]  = 1;
      sm->head_name[0] = MENU_ENUM_LABEL_VALUE_SIMPLE_HEAD_OTHER_OPTIONS;
      return;
   }
   /* All systems' box art, then room, then each one's */
   if (list && list->size > 1 && string_is_equal(list->list[0].label,
            MENU_ENUM_LABEL_SIMPLE_BOX_ART_ALL_STR))
   {
      sm->heads        = 1;
      sm->head_row[0]  = 1;
      sm->head_name[0] = MSG_UNKNOWN;
      sm->head_h       = 0.0f;
      return;
   }
   if (sm->all != SIMPLE_ALL_NONE && list)
   {
      simple_find_all_heads(sm, list);
      return;
   }
   if (!sm->headed || !list)
      return;
   for (i = 0; i < list->size && sm->heads < SIMPLE_HEADS; i++)
      for (j = 0; j < ARRAY_SIZE(rows); j++)
      {
         if (     rows[j][1] == last
               || !string_is_equal(list->list[i].label,
                  msg_hash_to_str(rows[j][0])))
            continue;
         last                        = rows[j][1];
         sm->head_row[sm->heads]     = i;
         sm->head_name[sm->heads++]  = last;
         break;
      }
}

/* The heading above row @i, or NULL */
static const char *simple_heading(const simple_handle_t *sm, size_t i)
{
   unsigned k;
   for (k = 0; k < sm->heads; k++)
      if (sm->head_row[k] == i)
         return sm->head_name[k] == MSG_UNKNOWN ? ""
            : msg_hash_to_str(sm->head_name[k]);
   return NULL;
}

/* Closes an open slider when its page is left (pages share one list) or
 * its value stops being a number */
static void simple_check_open(simple_handle_t *sm, menu_list_t *menu_list,
      const file_list_t *list)
{
   size_t depth = simple_page_depth(menu_list);

   if (depth != sm->open_depth)
   {
      sm->open_depth = depth;
      sm->open_idx   = (size_t)-1;
   }
   if (     sm->open_idx == (size_t)-1
         || (sm->pointer.flags & MENU_INP_PTR_FLG_PRESSED))
      return;
   if (!list || sm->open_idx >= list->size)
   {
      sm->open_idx = (size_t)-1;
      return;
   }
   MENU_ENTRY_INITIALIZE(sm->hit_entry);
   sm->hit_entry.flags |= MENU_ENTRY_FLAG_VALUE_ENABLED;
   menu_entry_get(&sm->hit_entry, 0, sm->open_idx, NULL, true);
   if (!simple_is_number(simple_row_setting(list, sm->open_idx),
            sm->hit_entry.value))
      sm->open_idx = (size_t)-1;
}

/* Which of @count names row @row shows, @ms after names began to change,
 * and how faded it is. Without @fade a name changes at once. */
static unsigned simple_cycle_item(double ms, unsigned row, unsigned count,
      bool fade, float *alpha)
{
   double k, p;
   *alpha = 1.0f;
   ms    -= row * SIMPLE_CYCLE_WAVE;
   if (count < 2 || ms <= 0.0)
      return 0;
   if (!fade)
      return (unsigned)((ms / SIMPLE_CYCLE_HOLD) + 1.0) % count;
   /* Fades out until the first change, at SIMPLE_CYCLE_FADE */
   ms -= SIMPLE_CYCLE_FADE;
   if (ms <= 0.0)
   {
      *alpha = (float)(-ms / SIMPLE_CYCLE_FADE);
      return 0;
   }
   k = floor(ms / SIMPLE_CYCLE_HOLD);
   p = ms - k * SIMPLE_CYCLE_HOLD;
   if (p < SIMPLE_CYCLE_FADE)
      *alpha = (float)(p / SIMPLE_CYCLE_FADE);
   else if (p > SIMPLE_CYCLE_HOLD - SIMPLE_CYCLE_FADE)
      *alpha = (float)((SIMPLE_CYCLE_HOLD - p) / SIMPLE_CYCLE_FADE);
   return (unsigned)(k + 1.0) % count;
}

/* On the Settings page: a touch or a button holds the names still */
static void simple_cycle(simple_handle_t *sm, bool opened)
{
   unsigned i, j;
   float frame_ms = anim_get_ptr()->delta_time;

   if (!sm->settings_page)
      return;
   if (opened)
   {
      sm->cycle_ms   = 0.0;
      sm->cycle_wait = SIMPLE_CYCLE_START;
#ifdef ANDROID
      sm->cycle_still = android_animations_removed();
#endif
      /* Looking settings up is slow: once, as the page opens */
      for (i = 0; i < SIMPLE_CYCLE_ROWS; i++)
      {
         sm->cycle_count[i] = menu_displaylist_simple_names(
               simple_cycled[i], sm->cycle_name[i][0],
               sizeof(sm->cycle_name[i][0]), SIMPLE_CYCLE_NAMES);
         /* "Volume (dB)" is for the row, with its value */
         for (j = 0; j < sm->cycle_count[i]; j++)
         {
            char *unit = strstr(sm->cycle_name[i][j], " (");
            if (unit)
               *unit = '\0';
         }
      }
   }
   if (frame_ms < 1.0f || frame_ms > 33.3f)
      frame_ms = 16.667f;
   if (sm->was_pressed || sm->bouncing)
      sm->cycle_wait = SIMPLE_CYCLE_START;
   else if (sm->cycle_wait > 0.0f)
      sm->cycle_wait -= frame_ms;
   else
      sm->cycle_ms   += frame_ms;
   for (i = 0; i < SIMPLE_CYCLE_ROWS; i++)
   {
      sm->cycle_at[i] = simple_cycle_item(sm->cycle_ms, i,
            sm->cycle_count[i], !sm->cycle_still, &sm->cycle_alpha[i]);
      /* Held still, a name is drawn in full */
      if (sm->cycle_wait > 0.0f)
         sm->cycle_alpha[i] = 1.0f;
   }
}

/* Lays out Quick Setup's page: what is over its rows starts at the top,
 * the rows are at the bottom of the window, or after it if it is long.
 * The page opens at its top. */
static void simple_setup_layout(simple_handle_t *sm, const file_list_t *list,
      size_t selection, float bottom, bool opened)
{
   unsigned c;
   float end;
   char text[640];
   char part[320];
   const char *p;
   unsigned lines;
   float s                         = sm->scale;
   float g                         = simple_shelf_k(sm) * s;
   float w                         = sm->box_w - 2.0f * SIMPLE_GUTTER * s;
   float view                      = bottom - sm->m->list_top * s;
   float card_h                    = SIMPLE_SETUP_CARD_H
      * simple_setup_k(sm) * s;
   settings_t *settings            = config_get_ptr();
   const menu_simple_setup_t *page = menu_cbs_simple_setup_get();
   static const char *const art[]  = { "card_touch.png",
      "card_controller.png" };

   opened         = opened || page->step != sm->setup_page.step
      || !string_is_equal(page->title, sm->setup_page.title);
   sm->setup_page = *page;
   sm->card_from  = 0;
   sm->card_end   = page->cards ? MIN(list->size, 2) : 0;

   lines = simple_wrap(sm, SIMPLE_FONT_TITLE, page->title, w,
         sm->setup_title, sizeof(sm->setup_title));
   end   = SIMPLE_SETUP_TOP * s + (float)lines
      * sm->m->font[SIMPLE_FONT_TITLE] * SIMPLE_SETUP_LINE * s;

   sm->setup_copy[0] = '\0';
   sm->setup_copy_y  = end + SIMPLE_SETUP_GAP * g;
   for (p = page->copy; *p; )
   {
      size_t n = strcspn(p, "\n");
      strlcpy(part, p, MIN(n + 1, sizeof(part)));
      end  += SIMPLE_SETUP_GAP * g;
      if (p != page->copy)
         strlcat(sm->setup_copy, "\n\n", sizeof(sm->setup_copy));
      lines = simple_wrap(sm, SIMPLE_FONT_BODY, part, w, text,
            sizeof(text));
      strlcat(sm->setup_copy, text, sizeof(sm->setup_copy));
      end  += (float)lines * SIMPLE_SETUP_COPY * s;
      p    += n;
      if (*p)
         p++;
   }

   sm->setup_info_y = end + SIMPLE_SETUP_ABOVE * g;
   if (page->lines)
      end = sm->setup_info_y + (float)page->lines
         * sm->m->font[SIMPLE_FONT_FULL] * SIMPLE_SETUP_INFO * s;

   {
      float rows_h = (float)(list->size - sm->card_end) * sm->m->list_row
         * s;
      float below  = sm->gamepad ? 0.0f : SIMPLE_SETUP_BELOW * s;
      float gap    = SIMPLE_SETUP_ABOVE * g;
      float need   = gap + (sm->card_end ? card_h + gap : 0.0f);
      sm->setup_rows_y = view - rows_h - below;
      if (sm->setup_rows_y < end + need)
         sm->setup_rows_y = end + need;
      /* Midway between the copy and the rows */
      sm->setup_cards_y = end + (sm->setup_rows_y - end - card_h) * 0.5f;
      sm->setup_end     = sm->setup_rows_y + rows_h + below;
   }

   if (opened)
   {
      sm->last_list      = list;
      sm->last_selection = selection;
      sm->scroll_y       = 0.0f;
      sm->open_idx       = (size_t)-1;
      sm->dragging       = false;
      sm->bouncing       = false;
   }

   for (c = 0; page->cards && c < ARRAY_SIZE(art); c++)
   {
      char dir[DIR_MAX_LENGTH];
      char path[PATH_MAX_LENGTH];
      gfx_thumbnail_reset_if_orphaned(&sm->setup_art[c]);
      if (retro_atomic_load_acquire_int(&sm->setup_art[c].status)
            != GFX_THUMBNAIL_STATUS_UNKNOWN)
         continue;
      fill_pathname_join_special(dir, settings->paths.directory_assets,
            "simple", sizeof(dir));
      fill_pathname_join_special(path, dir, art[c], sizeof(path));
      gfx_thumbnail_request_file(path, &sm->setup_art[c],
            settings->uints.gfx_thumbnail_upscale_threshold);
   }
}

static void simple_render(void *data, unsigned dims, bool is_idle)
{
   size_t i;
   float bottom;
   simple_handle_t *sm        = (simple_handle_t*)data;
   struct menu_state *menu_st = menu_state_get_ptr();
   menu_list_t *menu_list     = menu_st->entries.list;
   file_list_t *list          = menu_list ? MENU_LIST_GET_SELECTION(menu_list, 0) : NULL;
   size_t selection           = menu_st->selection_ptr;
   size_t size                = list ? list->size : 0;
   gfx_display_t *p_disp      = disp_get_ptr();
   settings_t *settings       = config_get_ptr();
   bool gamepad               = settings->bools.menu_simple_gamepad_mode;
   bool was_home;
   bool was_settings;
   bool was_games;
   bool was_systems;
   bool was_detail;
   bool was_playing;
   bool was_cores;
   bool was_setup;
   bool was_touch;
   bool paused;
   size_t depth;

   if (!sm)
      return;

   /* The other layout has other pages: on to its first */
   if (sm->layout != settings->uints.menu_layout + 1)
   {
      if (sm->layout && menu_list
            && MENU_LIST_GET_STACK_SIZE(menu_list, 0) > 1)
      {
         menu_entries_flush_stack(MENU_ENUM_LABEL_MAIN_MENU_STR, 0);
         menu_st->selection_ptr = 0;
         menu_st->flags        |= MENU_ST_FLAG_PREVENT_POPULATE
                                | MENU_ST_FLAG_ENTRIES_NEED_REFRESH;
      }
      sm->layout = settings->uints.menu_layout + 1;
   }

   /* Quick Setup opens by itself once, the first time the layout is
    * Simple at Home with no game; then it is in Help. A message, as on
    * a first start, is let go first: closing it closes a page too. */
   menu_cbs_simple_setup_poll();
   if (     settings->uints.menu_layout != MENU_LAYOUT_SIMPLE
         || sm->card_on || sm->msg_seen || menu_st->dialog_st.confirm_cmd
         || menu_st->dialog_st.pending_push)
      sm->setup_wait = 10;
   else if (sm->setup_wait)
      sm->setup_wait--;
   if (settings->uints.menu_layout != MENU_LAYOUT_SIMPLE)
      sm->setup_seen = false;
   else if (!sm->setup_seen && !sm->setup_wait && menu_list)
   {
      sm->setup_seen = true;
      if (     !settings->bools.menu_simple_setup_done
            && !(runloop_get_flags() & RUNLOOP_FLAG_CORE_RUNNING)
            && MENU_LIST_GET_STACK_SIZE(menu_list, 0) == 1)
      {
         menu_cbs_simple_setup_open();
         menu_cbs_simple_setup_seen();
      }
   }

   if (dims != sm->dims || gamepad != sm->gamepad)
   {
      if (gamepad != sm->gamepad)
      {
         sm->gamepad = gamepad;
#ifdef HAVE_OVERLAY
         command_event(CMD_EVENT_OVERLAY_UNLOAD, NULL);
         if (!menu_driver_overlay_hidden(settings))
            command_event(CMD_EVENT_OVERLAY_INIT, NULL);
#endif
      }
      simple_set_box(sm, dims);
      simple_set_metrics(sm);
      simple_fonts_load(sm, video_driver_is_threaded());
   }

   simple_pal   = settings->bools.menu_simple_light_mode
      ? &simple_light : &simple_dark;
   sm->accent   = simple_accent[simple_pal == &simple_light][
      MIN(settings->uints.menu_simple_color, MENU_SIMPLE_COLOR_LAST - 1)];
   was_home     = sm->is_home;
   was_settings = sm->settings_page;
   was_games    = sm->games;
   was_systems  = sm->systems;
   was_detail   = sm->detail;
   was_playing  = sm->playing;
   was_cores    = sm->cores;
   was_setup    = sm->setup;
   was_touch    = sm->touch_page;
   simple_set_page(sm, settings->uints.menu_layout == MENU_LAYOUT_SIMPLE);
   /* Systems' cards; the first takes focus when the page is opened, not
    * when it is come back to */
   depth         = simple_page_depth(menu_list);
   sm->card_from = size;
   sm->card_end  = size;
   for (i = 0; sm->systems && i < size; i++)
      if (list->list[i].type == FILE_TYPE_PLAYLIST_COLLECTION)
      {
         if (sm->card_from == size)
            sm->card_from = i;
         sm->card_end = i + 1;
      }
      else if (sm->card_from < size)
         break;
   if (sm->systems && !was_systems)
      sm->sys_focus = depth > sm->last_depth;
   else if (!sm->systems)
      sm->sys_focus = false;
   if (sm->sys_focus && sm->card_from < size)
   {
      sm->sys_focus          = false;
      menu_st->selection_ptr = sm->card_from;
      selection              = sm->card_from;
   }
   /* Shelves start at their first cover when Games is opened, and keep
    * their place when it is come back to */
   if (sm->games && !was_games && depth > sm->last_depth)
      for (i = 0; i < SIMPLE_SHELVES; i++)
      {
         sm->shelf_x[i]     = 0.0f;
         sm->shelf_v[i]     = 0.0f;
         sm->shelf_keyed[i] = false;
         sm->cover_row      = (size_t)-1;
      }
   sm->last_depth = depth;
   if (sm->games && !was_games)
      simple_games_find(sm);
   if (sm->games)
      simple_games_count_step(sm);
#ifdef HAVE_OVERLAY
   if (sm->touch_page)
   {
      /* The gamepad loads in the background */
      input_overlay_layout_profile_current(sm->pad_name,
            sizeof(sm->pad_name));
      sm->pads   = input_overlay_layout_profile_count(!was_touch);
   }
#endif
   sm->art_off   = !settings->uints.gfx_thumbnails;
   /* A list of games, of any playlist: rows with covers, in large type */
   sm->game_list = settings->uints.menu_layout == MENU_LAYOUT_SIMPLE
      && !sm->is_home && size && list->list[0].type == FILE_TYPE_RPL_ENTRY;
   if (sm->game_list)
      sm->full = false;
   /* A game's page has Play first; with the game running it is the
    * Game menu's, which is left alone */
   sm->detail = sm->detail && size && string_is_equal(list->list[0].label,
         MENU_ENUM_LABEL_RUN_STR);
   if (sm->detail)
   {
      sm->full = false;
      if (!was_detail)
         simple_detail_find(sm);
      gfx_thumbnail_reset_if_orphaned(&sm->detail_art);
      if (     sm->detail_art_path[0]
            && retro_atomic_load_acquire_int(&sm->detail_art.status)
               == GFX_THUMBNAIL_STATUS_UNKNOWN)
         gfx_thumbnail_request_file(sm->detail_art_path, &sm->detail_art,
               settings->uints.gfx_thumbnail_upscale_threshold);
   }
   sm->playing = sm->playing && size && string_is_equal(
         list->list[0].label, MENU_ENUM_LABEL_RESUME_CONTENT_STR);
   if (sm->playing)
   {
      if (!was_playing || sm->run_stale)
         simple_run_find(sm);
      if (!was_playing || sm->run_stale || !sm->run_check)
      {
         sm->run_behind = simple_run_behind(sm);
         sm->run_check  = 30;
      }
      sm->run_check--;
      sm->run_stale = false;
   }
   simple_cycle(sm, !was_settings);
   simple_check_open(sm, menu_list, list);
   simple_desc_layout(sm, dims);
   /* A game that runs is in Continue's place, and opens its Game menu */
   paused = sm->is_home && size > 0 && simple_is_running()
      && string_is_equal(list->list[0].label,
            MENU_ENUM_LABEL_SIMPLE_GAME_MENU_STR);
   if (sm->is_home && (!was_home || paused != sm->paused
            || (paused && sm->run_stale)))
   {
      sm->paused    = paused;
      sm->run_stale = false;
      simple_home_counts(sm);
      if (!was_home)
         menu_displaylist_simple_close_all();
   }

   sm->has_continue = sm->is_home && size > 0
      && (paused || string_is_equal(list->list[0].label,
            MENU_ENUM_LABEL_SIMPLE_CONTINUE_STR));
   if (sm->has_continue && *sm->art_path)
   {
      gfx_thumbnail_reset_if_orphaned(&sm->art);
      if (retro_atomic_load_acquire_int(&sm->art.status)
            == GFX_THUMBNAIL_STATUS_UNKNOWN)
         gfx_thumbnail_request_file(sm->art_path, &sm->art,
               settings->uints.gfx_thumbnail_upscale_threshold);
   }
   sm->more_idx = size;
   for (i = 0; i < size; i++)
      if (simple_is_more(list->list[i].label))
      {
         menu_file_list_cbs_t *cbs = (menu_file_list_cbs_t*)
            list->list[i].actiondata;
         enum msg_hash_enums more  = cbs
            ? (enum msg_hash_enums)cbs->enum_idx : MSG_UNKNOWN;
         sm->more_idx   = i;
         sm->more_opens = menu_displaylist_simple_opens(more);
         sm->more_open  = menu_displaylist_simple_is_open(more);
         break;
      }

   sm->sub_from = (sm->more_idx < size && sm->more_opens)
      ? sm->more_idx + 1 : size;
   simple_find_heads(sm, list);
   simple_find_shelves(sm, list);
   /* The covers' focus goes with the row's */
   if (sm->games && sm->cover_row != (size_t)-1)
   {
      if (     sm->cover_row != selection
            || !simple_is_shelf(sm, sm->cover_row))
         sm->cover_row = (size_t)-1;
      else if (sm->cover_at >= sm->n_covers[sm->row_shelf[selection]])
         sm->cover_at = sm->n_covers[sm->row_shelf[selection]] - 1;
   }
   sm->games_empty = sm->games && size && (
            string_is_equal(list->list[0].label,
               MENU_ENUM_LABEL_SCAN_DIRECTORY_STR)
         || string_is_equal(list->list[0].label,
               MENU_ENUM_LABEL_SIMPLE_ADD_GAMES_STR));
   sm->add_page    = sm->add_page && size && string_is_equal(
         list->list[0].label, MENU_ENUM_LABEL_SCAN_DIRECTORY_STR);
   if (sm->games_empty || sm->add_page)
   {
      char text[512];
      sm->start_lines = simple_wrap(sm, SIMPLE_FONT_FULL,
            msg_hash_to_str(MENU_ENUM_LABEL_VALUE_SIMPLE_AUTO_SCAN_COPY),
            sm->box_w - 2.0f * SIMPLE_GUTTER * sm->scale,
            text, sizeof(text));
      if (sm->start_lines > (sm->gamepad ? 2u : 3u))
         sm->start_lines = sm->gamepad ? 2 : 3;
   }
   /* A download that is done shows on the rows */
   if (sm->cores)
   {
      size_t n_cores = core_info_count();
      if (was_cores && n_cores != sm->cores_seen)
         menu_st->flags |= MENU_ST_FLAG_ENTRIES_NEED_REFRESH;
      sm->cores_seen = n_cores;
   }
   for (i = 0; i < SIMPLE_SHELVES; i++)
   {
      unsigned c;
      int k = sm->row_shelf[i];
      for (c = 0; k >= 0 && c < sm->n_covers[k]; c++)
      {
         simple_cover_t *cv = &sm->covers[k][c];
         float cx           = SIMPLE_GUTTER * sm->scale
            + (float)c * simple_shelf_step(sm) - sm->shelf_x[k];
         /* Those in view, and one either side */
         if (     !cv->path[0] || cx > sm->box_w + simple_shelf_step(sm)
               || cx < -2.0f * simple_shelf_step(sm))
            continue;
         gfx_thumbnail_reset_if_orphaned(&cv->thumb);
         if (retro_atomic_load_acquire_int(&cv->thumb.status)
               == GFX_THUMBNAIL_STATUS_UNKNOWN)
            gfx_thumbnail_request_file(cv->path, &cv->thumb,
                  settings->uints.gfx_thumbnail_upscale_threshold);
      }
   }

   bottom = simple_rows_bottom(sm, dims);
   if (     settings->bools.menu_mouse_enable
         || settings->bools.menu_pointer_enable)
      menu_input_get_pointer_state(&sm->pointer);
   else
      memset(&sm->pointer, 0, sizeof(sm->pointer));
   simple_shelf_touch(sm);
   {
      bool pressed = (sm->pointer.flags & MENU_INP_PTR_FLG_PRESSED) ? true : false;
      float st, x0, x1;
      if (pressed)
         sm->keys = false;
      if (!pressed)
         sm->sliding = false;
      else if (!sm->was_pressed
            && simple_slider_rect(sm, dims, &st, &x0, &x1))
      {
         float px = (float)VIDEO_POS_X(sm->pointer.pos) - sm->left;
         float py = (float)VIDEO_POS_Y(sm->pointer.pos);
         sm->sliding = py >= st && py < st + sm->m->list_row * sm->scale
            && px >= x0 - 12.0f * sm->scale && px <= x1 + 12.0f * sm->scale;
      }
      if (     sm->sliding && list && sm->open_idx < size
            && simple_slider_rect(sm, dims, &st, &x0, &x1))
         simple_number_set(simple_row_setting(list, sm->open_idx),
               list->list[sm->open_idx].type,
               ((float)VIDEO_POS_X(sm->pointer.pos) - sm->left - x0)
               / (x1 - x0));
      sm->was_pressed = pressed;
   }
   if (sm->setup && size)
      simple_setup_layout(sm, list, selection, bottom, !was_setup);
   if (sm->is_home)
   {
      sm->first     = 0;
      sm->scroll_y  = 0.0f;
      sm->last_list = NULL;
   }
   else
      simple_scroll(sm, list, selection, bottom);
   if (sm->game_list)
      simple_rows_find(sm, list, bottom);
   if (sm->systems)
      simple_cards_find(sm, list, bottom);
   menu_st->entries.begin = sm->first;
   p_disp->header_height  = (unsigned)simple_view_top(sm);
   /* The touch reader scales touches by this; unset, every tap is 0,0 */
   p_disp->framebuf_dims  = dims;
   simple_card_layout(sm, dims);
   simple_kb_layout(sm, dims);
   if (SIMPLE_DEBUG)
      simple_log_state(sm, menu_list, selection, size, dims);

   if (     (sm->pointer.type != MENU_POINTER_DISABLED)
         && (sm->pointer.flags & MENU_INP_PTR_FLG_ACTIVE))
   {
      float px = (float)VIDEO_POS_X(sm->pointer.pos) - sm->left;
      float y  = (float)VIDEO_POS_Y(sm->pointer.pos);
      menu_st->input_state.ptr = (unsigned)size;
      if (     px >= 0.0f && px < sm->box_w
            && y >= simple_view_top(sm) && y < bottom)
         for (i = sm->first; i < size; i++)
         {
            float top, h;
            simple_entry_rect(sm, i, &top, &h);
            if (y >= top && y < top + h)
            {
               /* A shelf's covers are not its row, nor START HERE */
               float head = simple_is_start(sm, i)
                  ? simple_start_head(sm)
                  : SIMPLE_SHELF_HEAD * simple_shelf_k(sm) * sm->scale;
               if (     simple_is_shelf(sm, i) ? y < top + head
                     : (!simple_is_start(sm, i) || y >= top + head))
                  menu_st->input_state.ptr = (unsigned)i;
               /* Two cards side by side share a top */
               if (simple_is_card(sm, i))
               {
                  float cx, cw;
                  simple_card_x(sm, i, &cx, &cw);
                  if (px >= cx + cw)
                  {
                     menu_st->input_state.ptr = (unsigned)size;
                     continue;
                  }
                  if (px < cx)
                     menu_st->input_state.ptr = (unsigned)size;
               }
               break;
            }
         }
   }
   simple_pend_game(sm, menu_list, list);
}

/* Titles of the open levels, root first, upper case. A deep stack keeps
 * the root and the last levels; *gap says some were left out. */
static size_t simple_crumb_parts(simple_handle_t *sm, bool *gap)
{
   size_t i, first, size;
   size_t n                   = 0;
   char title[NAME_MAX_LENGTH];
   struct menu_state *menu_st = menu_state_get_ptr();
   const file_list_t *stack   = menu_st->entries.list
      ? MENU_LIST_GET(menu_st->entries.list, 0) : NULL;
   bool simple_layout         = config_get_ptr()->uints.menu_layout
      == MENU_LAYOUT_SIMPLE;

   *gap = false;
   if (!stack || !stack->size)
      return 0;
   size  = stack->size;
   if (     size > 1
         && string_is_equal(stack->list[size - 1].label,
            MENU_ENUM_LABEL_INFO_SCREEN_STR))
      size--;
   first = (size > SIMPLE_CRUMB_PARTS)
      ? size - (SIMPLE_CRUMB_PARTS - 1) : 1;
   *gap  = first > 1;

   for (i = 0; i < size; i++)
   {
      const struct item_file *item = &stack->list[i];
      menu_file_list_cbs_t *cbs    = (menu_file_list_cbs_t*)item->actiondata;

      if (i > 0 && i < first)
         continue;
      if (sm->detail && i + 1 == size && size > 1)
         continue;
      /* Quick Setup's steps are one place */
      if (     i + 1 < size
            && string_is_equal(item->label,
               MENU_ENUM_LABEL_DEFERRED_SIMPLE_SETUP_LIST_STR)
            && string_is_equal(stack->list[i + 1].label, item->label))
         continue;
      title[0] = '\0';
      if (i == 0 && simple_layout)
         strlcpy(title, "Home", sizeof(title));
      else if (i == stack->size - 1 && sm->opts)
         strlcpy(title, sm->opt_title, sizeof(title));
      /* The Game menu has its game's name below, large. The Quick Menu
       * goes by it, also under a page or prompt. */
      else if (   string_is_equal(item->label,
                     MENU_ENUM_LABEL_CONTENT_SETTINGS_STR)
               && simple_layout)
         strlcpy(title, msg_hash_to_str(
                  MENU_ENUM_LABEL_VALUE_SIMPLE_GAME_MENU), sizeof(title));
      else if (   string_is_equal(item->label,
                     MENU_ENUM_LABEL_CONTENT_SETTINGS_STR)
               && !path_is_empty(RARCH_PATH_CONTENT))
      {
         strlcpy(title, path_basename(path_get(RARCH_PATH_CONTENT)),
               sizeof(title));
         path_remove_extension(title);
      }
      else if (simple_layout && string_is_equal(item->label,
               MENU_ENUM_LABEL_ADD_CONTENT_LIST_STR))
         strlcpy(title, msg_hash_to_str(
                  MENU_ENUM_LABEL_VALUE_SIMPLE_ADD_GAMES), sizeof(title));
      else if (simple_layout && string_is_equal(item->label,
               MENU_ENUM_LABEL_DEFERRED_CORE_UPDATER_LIST_STR))
      {
         if (!item->path || !*item->path)
            strlcpy(title, msg_hash_to_str(
                     MENU_ENUM_LABEL_VALUE_SIMPLE_NAME_CORES),
                  sizeof(title));
         else if (string_is_equal(item->path, MENU_SIMPLE_CORES_OTHER))
            strlcpy(title, msg_hash_to_str(
                     MENU_ENUM_LABEL_VALUE_SIMPLE_CORES_OTHER),
                  sizeof(title));
         else
            menu_cbs_simple_system_name(item->path, title, sizeof(title));
         if (i == stack->size - 1)
            menu_entries_search_append_terms_string(title, sizeof(title));
      }
      else if (i == stack->size - 1)
      {
         menu_entries_get_title(title, sizeof(title));
         /* A system's list by its short name ("SNES") */
         if (sm->game_list && strstr(title, " - "))
         {
            char full[NAME_MAX_LENGTH];
            strlcpy(full, title, sizeof(full));
            simple_sys_short(full, 12, true, title, sizeof(title));
         }
      }
      else if (cbs && cbs->action_get_title)
         cbs->action_get_title(item->path, item->label, item->type,
               title, sizeof(title));
      simple_saf_name(title);
      simple_upper(sm->crumb[n++], title, SIMPLE_CRUMB_PART);
   }
   return n;
}

/* "<- A / B / C", or with the middle levels as an ellipsis */
static void simple_crumb_join(simple_handle_t *sm, char *s, size_t len,
      size_t n, size_t keep_from, bool gap)
{
   size_t i;
   strlcpy(s, n > 1 ? "\xE2\x86\x90 " : "", len);
   strlcat(s, sm->crumb[0], len);
   if (gap || keep_from > 1)
      strlcat(s, " / \xE2\x80\xA6", len);
   for (i = keep_from; i < n; i++)
   {
      strlcat(s, " / ", len);
      strlcat(s, sm->crumb[i], len);
   }
}

static void simple_crumb(simple_handle_t *sm, char *s, size_t len,
      float max_w)
{
   size_t keep_from;
   bool gap;
   size_t n = simple_crumb_parts(sm, &gap);

   s[0] = '\0';
   if (!n)
      return;
   simple_crumb_join(sm, s, len, n, 1, gap);
   if (simple_note_width(sm, s) <= max_w)
      return;
   /* Long names, such as a game's, are shortened first */
   for (keep_from = 1; keep_from < n; keep_from++)
   {
      char part[SIMPLE_CRUMB_PART];
      strlcpy(part, sm->crumb[keep_from], sizeof(part));
      simple_fit_note(sm, part, max_w * SIMPLE_CRUMB_SHARE,
            sm->crumb[keep_from], SIMPLE_CRUMB_PART);
   }
   for (keep_from = 1; keep_from < n; keep_from++)
   {
      simple_crumb_join(sm, s, len, n, keep_from, gap);
      if (simple_note_width(sm, s) <= max_w)
         return;
   }
   /* Home and the current level, shortened to fit */
   if (n > 1)
   {
      char head[SIMPLE_CRUMB_PART + 16];
      float room;
      strlcpy(head, "\xE2\x86\x90 ", sizeof(head));
      strlcat(head, sm->crumb[0], sizeof(head));
      strlcat(head, (n > 2 || gap) ? " / \xE2\x80\xA6 / " : " / ",
            sizeof(head));
      room = max_w - simple_note_width(sm, head);
      if (room >= max_w * SIMPLE_CRUMB_SHARE * 0.5f)
      {
         char last[SIMPLE_CRUMB_PART];
         simple_fit_note(sm, sm->crumb[n - 1], room, last, sizeof(last));
         strlcpy(s, head, len);
         strlcat(s, last, len);
         return;
      }
   }
   /* Only the current level fits, if that */
   {
      char full[SIMPLE_CRUMB_PART + 16];
      strlcpy(full, "\xE2\x86\x90 \xE2\x80\xA6 / ", sizeof(full));
      strlcat(full, sm->crumb[n - 1], sizeof(full));
      simple_fit_note(sm, full, max_w, s, len);
   }
}

/* Bytes of the levels @a and @b begin with alike, each ending at a " / " */
static size_t simple_crumb_common(const char *a, const char *b)
{
   size_t i    = 0;
   size_t same = 0;
   for (;;)
   {
      const char *ea = strstr(a + i, " / ");
      const char *eb = strstr(b + i, " / ");
      size_t la      = ea ? (size_t)(ea - a) : strlen(a);
      size_t lb      = eb ? (size_t)(eb - b) : strlen(b);
      if (la != lb || memcmp(a + i, b + i, la - i))
         return same;
      same = la;
      if (!ea || !eb)
         return same;
      i = la + 3;
   }
}

/* While a page moves: the levels both breadcrumbs have stay, the ones
 * going fade out and the new ones come in after them. HOME moves over
 * as the arrow comes. */
static void simple_draw_crumb_moving(simple_handle_t *sm, unsigned dims,
      const char *was, const char *now, float x, float y, uint32_t color)
{
   static const char arrow[] = "\xE2\x86\x90 ";
   char part[SIMPLE_CRUMB_LEN];
   float s     = sm->scale;
   float track = sm->m->font[SIMPLE_FONT_NOTE] * s * SIMPLE_TRACKING;
   float t     = sm->slide_t;
   float e     = 1.0f - (1.0f - t) * (1.0f - t) * (1.0f - t);
   float f     = (t - 0.25f) / 0.75f;
   float d     = (float)sm->slide_dir;
   bool ao     = !strncmp(was, arrow, 4);
   bool an     = !strncmp(now, arrow, 4);
   float shift = simple_note_width(sm, arrow) + track;
   float xr    = x + (ao ? shift : 0.0f) * (1.0f - e)
      + (an ? shift : 0.0f) * e;
   size_t same;
   float pw;

   f = f < 0.0f ? 0.0f : f;
   f = 1.0f - (1.0f - f) * (1.0f - f) * (1.0f - f);
   if (ao || an)
      simple_note(sm, arrow, x, y, dims, simple_fade(color,
            (ao && an) ? 1.0f : (an ? e : 1.0f - e)), TEXT_ALIGN_LEFT);
   was += ao ? 4 : 0;
   now += an ? 4 : 0;
   same = simple_crumb_common(was, now);
   strlcpy(part, now, MIN(same + 1, sizeof(part)));
   simple_note(sm, part, xr, y, dims, color, TEXT_ALIGN_LEFT);
   pw   = same ? simple_note_width(sm, part) + track : 0.0f;
   if (was[same])
      simple_note(sm, was + same, xr + pw + 8.0f * s * d * -e, y, dims,
            simple_fade(color, e > 0.5f ? 0.0f : 1.0f - 2.0f * e),
            TEXT_ALIGN_LEFT);
   if (now[same])
      simple_note(sm, now + same, xr + pw + 12.0f * s * d * (1.0f - f),
            y, dims, simple_fade(color, f), TEXT_ALIGN_LEFT);
}

/* Lines of @text from @y, each @line_h; an empty one is @gap */
static void simple_draw_lines(simple_handle_t *sm, enum simple_font fi,
      const char *p, float y, float line_h, float gap, unsigned dims,
      uint32_t color)
{
   char line[256];
   while (*p)
   {
      size_t n = strcspn(p, "\n");
      if (n)
      {
         strlcpy(line, p, MIN(n + 1, sizeof(line)));
         simple_text(sm, fi, line, SIMPLE_GUTTER * sm->scale,
               y + line_h * 0.5f, dims, color, TEXT_ALIGN_LEFT);
      }
      y += n ? line_h : gap;
      p += n;
      if (*p)
         p++;
   }
}

/* Quick Setup's page, but for its rows and cards */
static void simple_draw_setup(simple_handle_t *sm, unsigned dims)
{
   unsigned i;
   float s      = sm->scale;
   float x      = SIMPLE_GUTTER * s;
   float room   = sm->box_w - 2.0f * x;
   float y0     = sm->m->list_top * s - sm->scroll_y;
   float line_h = sm->m->font[SIMPLE_FONT_FULL] * SIMPLE_SETUP_INFO * s;

   simple_draw_lines(sm, SIMPLE_FONT_TITLE, sm->setup_title,
         y0 + SIMPLE_SETUP_TOP * s, sm->m->font[SIMPLE_FONT_TITLE]
         * SIMPLE_SETUP_LINE * s, 0.0f, dims, SIMPLE_COL_FG);
   simple_draw_lines(sm, SIMPLE_FONT_BODY, sm->setup_copy,
         y0 + sm->setup_copy_y, SIMPLE_SETUP_COPY * s,
         SIMPLE_SETUP_GAP * simple_shelf_k(sm) * s, dims,
         SIMPLE_COL_MUTED);
   for (i = 0; i < sm->setup_page.lines; i++)
   {
      char note[64];
      char fitted[64];
      float y = y0 + sm->setup_info_y + ((float)i + 0.5f) * line_h;
      if (y < 0.0f || y > (float)VIDEO_SCALE_H(dims))
         continue;
      simple_upper(note, sm->setup_page.line[i][1], sizeof(note));
      simple_note(sm, note, x + room, y, dims, SIMPLE_COL_MUTED,
            TEXT_ALIGN_RIGHT);
      simple_fit(sm, SIMPLE_FONT_FULL, sm->setup_page.line[i][0],
            room - simple_note_width(sm, note) - 16.0f * s, fitted,
            sizeof(fitted));
      simple_text(sm, SIMPLE_FONT_FULL, fitted, x, y, dims, SIMPLE_COL_FG,
            TEXT_ALIGN_LEFT);
   }
}

static void simple_draw_header(simple_handle_t *sm, unsigned dims)
{
   char crumb[SIMPLE_CRUMB_LEN];
   float s        = sm->scale;
   float w        = sm->box_w;
   float x        = SIMPLE_GUTTER * s;
   float y        = sm->m->header_y * s;
   bool art       = (sm->is_home && sm->has_continue) || sm->detail
      || sm->playing;
   uint32_t color = art ? SIMPLE_COL_FG : SIMPLE_COL_MUTED;

   if (sm->is_home)
      strlcpy(crumb, "HOME", sizeof(crumb));
   else
      /* Room left of RETROARCH, with a gap */
      simple_crumb(sm, crumb, sizeof(crumb),
            w - 2.0f * x - simple_note_width(sm, "RETROARCH") - 16.0f * s);
   if (sm->slide_on)
      simple_draw_crumb_moving(sm, dims, sm->crumb_old, crumb, x, y, color);
   else
      simple_note(sm, crumb, x, y, dims, color, TEXT_ALIGN_LEFT);
   strlcpy(sm->crumb_now, crumb, sizeof(sm->crumb_now));
   /* A game's page has its name below, large */
   if (sm->detail || sm->playing)
      return;
   if (sm->games || sm->game_list || sm->systems)
   {
      char count[32];
      unsigned n = sm->games ? sm->n_games : (unsigned)sm->rows_size;
      if (sm->games && !sm->games_counted)
         return;
      if (sm->systems)
      {
         n = (unsigned)(sm->card_end - sm->card_from);
         snprintf(count, sizeof(count), "%u SYSTEM%s", n, n == 1 ? "" : "S");
      }
      else
         snprintf(count, sizeof(count), "%u GAME%s", n, n == 1 ? "" : "S");
      simple_note(sm, count, w - x, y, dims, SIMPLE_COL_DIM,
            TEXT_ALIGN_RIGHT);
      return;
   }
   if (sm->setup)
   {
      char step[16];
      snprintf(step, sizeof(step), "%u OF 5", sm->setup_page.step);
      simple_note(sm, step, w - x, y, dims, SIMPLE_COL_DIM,
            TEXT_ALIGN_RIGHT);
      return;
   }
   simple_note(sm, "RETROARCH", w - x, y, dims,
         art ? SIMPLE_COL_FG : SIMPLE_COL_DIM, TEXT_ALIGN_RIGHT);
}

/* Games' and Systems' titles */
static void simple_draw_games_title(simple_handle_t *sm, unsigned dims)
{
   float s = sm->scale;
   simple_text(sm, SIMPLE_FONT_TITLE, sm->systems ? msg_hash_to_str(
            MENU_ENUM_LABEL_VALUE_SIMPLE_SYSTEMS) : "Games",
         SIMPLE_GUTTER * s, sm->m->list_top * s + sm->desc_h * 0.5f, dims,
         SIMPLE_COL_FG, TEXT_ALIGN_LEFT);
}

static void simple_draw_desc(simple_handle_t *sm, unsigned dims)
{
   char line[256];
   unsigned r;
   const char *p = sm->desc_text;
   float line_h  = sm->m->font[SIMPLE_FONT_FULL] * SIMPLE_DESC_LINE
      * sm->scale;
   float y       = (sm->m->list_top + SIMPLE_DESC_GAP) * sm->scale;

   for (r = 0; r < sm->desc_lines && *p; r++)
   {
      size_t n = strcspn(p, "\n");
      if (n < sizeof(line))
      {
         memcpy(line, p, n);
         line[n] = '\0';
         simple_text(sm, SIMPLE_FONT_FULL, line, SIMPLE_GUTTER * sm->scale,
               y + ((float)r + 0.5f) * line_h, dims, SIMPLE_COL_MUTED,
               TEXT_ALIGN_LEFT);
      }
      p += n;
      if (*p)
         p++;
   }
}

/* A Home row's note on the right, and whether it needs the player */
static void simple_home_note(const simple_handle_t *sm, const char *label,
      char *s, size_t len)
{
   s[0] = '\0';
   if (string_is_equal(label, MENU_ENUM_LABEL_SIMPLE_GAMES_STR))
   {
      if (sm->n_lists)
         snprintf(s, len, "%u SYSTEM%s", sm->n_lists,
               sm->n_lists == 1 ? "" : "S");
      else
         strlcpy(s, "ADD GAMES", len);
   }
   else if (string_is_equal(label, MENU_ENUM_LABEL_SIMPLE_DOWNLOADS_STR))
   {
      if (sm->n_cores)
         snprintf(s, len, "%u CORE%s", sm->n_cores,
               sm->n_cores == 1 ? "" : "S");
      else
         strlcpy(s, "GET CORES", len);
   }
   else if (string_is_equal(label, MENU_ENUM_LABEL_SIMPLE_SETTINGS_STR))
      strlcpy(s, "CONTROLS \xC2\xB7 SCREEN", len);
   else if (string_is_equal(label, MENU_ENUM_LABEL_SIMPLE_HELP_STR))
      strlcpy(s, "ABOUT \xC2\xB7 QUIT", len);
}

/* A Settings category's note: the name its turn has come to, and how
 * faded it is */
static void simple_settings_note(const simple_handle_t *sm,
      const char *label, char *s, size_t len, float *alpha)
{
   size_t i;
   s[0]   = '\0';
   *alpha = 1.0f;
   /* The Game menu's, as Home's */
   if (sm->playing)
   {
      if (string_is_equal(label, MENU_ENUM_LABEL_SIMPLE_GAME_CONTROLS_STR))
         strlcpy(s, "LOAD GAMEPAD", len);
      else if (string_is_equal(label,
               MENU_ENUM_LABEL_SIMPLE_GAME_SCREEN_STR))
         strlcpy(s, "SCREEN SHAPE", len);
   }
   if (!sm->settings_page)
      return;
   for (i = 0; i < SIMPLE_CYCLE_ROWS; i++)
      if (string_is_equal(label, msg_hash_to_str(simple_cycled[i])))
      {
         simple_upper(s, sm->cycle_name[i][sm->cycle_at[i]], len);
         *alpha = sm->cycle_alpha[i];
         return;
      }
}

static void simple_draw_continue(simple_handle_t *sm, unsigned dims,
      const char *word, bool selected)
{
   char title[NAME_MAX_LENGTH];
   char fitted[NAME_MAX_LENGTH];
   char note[sizeof(sm->core_note)];
   char *tags;
   const char *split = sm->paused ? NULL : strstr(word, ": ");
   const char *label = sm->paused ? "PAUSED" : "CONTINUE";
   font_data_t *font = sm->fonts[SIMPLE_FONT_TITLE].font;
   float s           = sm->scale;
   float w           = sm->box_w;
   float x           = SIMPLE_GUTTER * s;
   float room        = w - 2.0f * x;
   uint32_t label_c  = (!sm->gamepad || selected)
      ? sm->accent : SIMPLE_COL_MUTED;

   strlcpy(title, sm->paused ? sm->run_title : split ? split + 2 : word,
         sizeof(title));
   simple_note(sm, label, x, sm->m->cont_label_y * s, dims,
         label_c, TEXT_ALIGN_LEFT);
   if (sm->core_note[0])
   {
      simple_fit_note(sm, sm->core_note,
            room - simple_note_width(sm, label) - 16.0f * s,
            note, sizeof(note));
      simple_note(sm, note, w - x, sm->m->cont_label_y * s,
            dims, simple_art_on(sm) ? SIMPLE_COL_FG : SIMPLE_COL_MUTED,
            TEXT_ALIGN_RIGHT);
   }
   /* Too long: the "(USA)" tags go before any of the name does */
   if (     font && (tags = strstr(title, " (")) && tags != title
         && font_driver_get_message_width(font, title, strlen(title), 1.0f)
            > (int)room)
      *tags = '\0';
   simple_fit(sm, SIMPLE_FONT_TITLE, title, room, fitted, sizeof(fitted));
   simple_text(sm, SIMPLE_FONT_TITLE, fitted, x, sm->m->cont_title_y * s,
         dims, SIMPLE_COL_FG, TEXT_ALIGN_LEFT);
}

/* A row's word. One too wide takes the smaller type, then a second
 * line where the row is tall enough, then an ellipsis. */
static void simple_draw_word(simple_handle_t *sm, enum simple_font fi,
      const char *word, float x, float centre, float h, float max_w,
      unsigned dims, uint32_t color)
{
   char fitted[NAME_MAX_LENGTH];
   float line_h      = sm->m->font[SIMPLE_FONT_FULL] * 1.2f * sm->scale;
   font_data_t *font = sm->fonts[fi].font;

   if (     fi == SIMPLE_FONT_WORD && font
         && font_driver_get_message_width(font, word, strlen(word), 1.0f)
            > max_w)
   {
      fi   = SIMPLE_FONT_FULL;
      font = sm->fonts[fi].font;
   }
   if (     fi == SIMPLE_FONT_FULL && font && 2.0f * line_h <= h
         && font_driver_get_message_width(font, word, strlen(word), 1.0f)
            > max_w)
   {
      /* After a space or, for a path, a slash; else anywhere */
      size_t i;
      size_t n   = 0;
      size_t any = 0;
      for (i = 1; word[i]; i++)
      {
         size_t to = i + (word[i] == '/' ? 1 : 0);
         if (((unsigned char)word[i] & 0xC0) == 0x80)
            continue;
         if (font_driver_get_message_width(font, word, to, 1.0f) > max_w)
            break;
         any = i;
         if (word[i] == ' ' || word[i] == '/')
            n = to;
      }
      if (!n)
         n = any;
      if (n > 0 && n < sizeof(fitted))
      {
         memcpy(fitted, word, n);
         fitted[n] = '\0';
         simple_text(sm, fi, fitted, x, centre - line_h * 0.5f, dims,
               color, TEXT_ALIGN_LEFT);
         word   += n + (word[n] == ' ' ? 1 : 0);
         centre += line_h * 0.5f;
      }
   }
   simple_fit(sm, fi, word, max_w, fitted, sizeof(fitted));
   simple_text(sm, fi, fitted, x, centre, dims, color, TEXT_ALIGN_LEFT);
}

/* A game's page's row notes */
static void simple_detail_note(const simple_handle_t *sm, const char *label,
      char *s, size_t len)
{
   s[0] = '\0';
   if (string_is_equal(label, MENU_ENUM_LABEL_RUN_STR) && !sm->gamepad)
      strlcpy(s, "TAP TO PLAY", len);
   else if (string_is_equal(label,
            MENU_ENUM_LABEL_ADD_TO_FAVORITES_PLAYLIST_STR))
      strlcpy(s, sm->detail_fav ? "ON" : "OFF", len);
   else if (string_is_equal(label, MENU_ENUM_LABEL_SET_CORE_ASSOCIATION_STR))
      strlcpy(s, sm->detail_core, len);
}

/* A game's band: its art, or colours, fading into the page; then its
 * name and what is known of it */
static void simple_draw_detail_band(simple_handle_t *sm,
      gfx_display_t *p_disp, void *userdata, unsigned dims)
{
   float s        = sm->scale;
   float x        = SIMPLE_GUTTER * s;
   float band     = simple_detail_band(sm) * s;
   float h1       = (float)(int)(band * 0.3f);
   float h2       = (float)(int)(band * 0.62f);
   /* As Home's Continue: the note above, the name under it */
   float title_y  = band - (sm->gamepad ? 18.0f : 40.0f) * s;
   float above    = (sm->m->font[SIMPLE_FONT_TITLE] * 0.55f
         + 16.0f) * s;
   float sub_y    = title_y - above;
   uint32_t clear = SIMPLE_COL_BG & 0xFFFFFF00;
   bool art       = !sm->art_off && sm->detail_art_path[0]
      && retro_atomic_load_acquire_int(&sm->detail_art.status)
         == GFX_THUMBNAIL_STATUS_AVAILABLE;
   char fitted[NAME_MAX_LENGTH];

   simple_band_back(sm, p_disp, userdata, dims, band,
         simple_band[sm->detail_pick][0], simple_band[sm->detail_pick][1]);
   if (art)
   {
      simple_tex_draw(sm, p_disp, userdata, dims, &sm->detail_art, 0.0f,
            0.0f, sm->box_w, band - 2.0f, 0.3f);
      simple_grad_quad(sm, p_disp, userdata, dims, 0.0f,
            sm->m->header_y * 3.0f * s, clear | 0xCC, clear | 0xCC,
            clear, clear);
   }
   /* Dark enough by the name for it to read on a bright cover */
   simple_grad_quad(sm, p_disp, userdata, dims, h1, h2 - h1, clear,
         clear, clear | 0xCC, clear | 0xCC);
   simple_grad_quad(sm, p_disp, userdata, dims, h2, band - h2,
         clear | 0xCC, clear | 0xCC, SIMPLE_COL_BG, SIMPLE_COL_BG);

   /* A long name takes a second line, above, then is cut short */
   {
      char text[NAME_MAX_LENGTH * 2];
      float line_h = sm->m->font[SIMPLE_FONT_TITLE] * 1.05f * s;
      unsigned n   = simple_wrap(sm, SIMPLE_FONT_TITLE, sm->detail_title,
            sm->box_w - 2.0f * x, text, sizeof(text));
      char *nl     = strchr(text, '\n');
      if (n > 1 && nl)
      {
         char *q;
         *nl = '\0';
         simple_text(sm, SIMPLE_FONT_TITLE, text, x, title_y - line_h,
               dims, SIMPLE_COL_FG, TEXT_ALIGN_LEFT);
         sub_y -= line_h;
         for (q = nl + 1; *q; q++)
            if (*q == '\n')
               *q = ' ';
         simple_fit(sm, SIMPLE_FONT_TITLE, nl + 1, sm->box_w - 2.0f * x,
               fitted, sizeof(fitted));
      }
      else
         simple_fit(sm, SIMPLE_FONT_TITLE, sm->detail_title,
               sm->box_w - 2.0f * x, fitted, sizeof(fitted));
      simple_text(sm, SIMPLE_FONT_TITLE, fitted, x, title_y, dims,
            SIMPLE_COL_FG, TEXT_ALIGN_LEFT);
   }
   simple_note(sm, sm->detail_sub, x, sub_y, dims, sm->accent,
         TEXT_ALIGN_LEFT);
}

/* Which of the bands' colours a game with no art has: the same as its
 * Continue row's, "Continue: Name" */
static size_t simple_band_pick(const char *before, const char *name)
{
   unsigned hash = 0;
   while (before && *before)
      hash = hash * 31 + (unsigned char)*before++;
   while (name && *name)
      hash = hash * 31 + (unsigned char)*name++;
   return hash % (sizeof(simple_band) / sizeof(simple_band[0]));
}

/* The Game menu's header: the paused game's own picture, which goes into
 * the page's grey a little at a time, and at the top line less so. Where
 * no picture is behind it, a game's colours. */
#define SIMPLE_PLAY_STEPS 24
static float simple_ease(float t)
{
   if (t <= 0.0f)
      return 0.0f;
   return t >= 1.0f ? 1.0f : t * t * (3.0f - 2.0f * t);
}

static uint32_t simple_play_shade(float t)
{
   float top  = 0.6f * (1.0f - simple_ease(t / 0.55f));
   float page = simple_ease((t - 0.2f) / 0.8f);
   return (SIMPLE_COL_BG & 0xFFFFFF00)
      | (uint32_t)((1.0f - (1.0f - top) * (1.0f - page)) * 255.0f + 0.5f);
}

static void simple_draw_playing(simple_handle_t *sm,
      gfx_display_t *p_disp, void *userdata, unsigned dims)
{
   char title[NAME_MAX_LENGTH];
   char fitted[NAME_MAX_LENGTH];
   char note[sizeof(sm->core_note)];
   char *tags;
   unsigned i;
   float s        = sm->scale;
   float x        = SIMPLE_GUTTER * s;
   float room     = sm->box_w - 2.0f * x;
   float h        = simple_play_h(sm) * s;
   bool small     = simple_play_small(sm);
   float low      = small ? 0.0f : h - SIMPLE_PLAY_H * s;
   float label_y  = small ? sm->m->cont_label_y * s
      : SIMPLE_PLAY_LABEL * s + low;
   float title_y  = small ? sm->m->cont_title_y * s
      : SIMPLE_PLAY_TITLE * s + low;
   float line     = s < 1.0f ? 1.0f : s;

   strlcpy(title, sm->run_title, sizeof(title));
   if ((tags = strstr(title, " (")) && tags != title)
      *tags = '\0';

   if (!sm->run_behind)
   {
      char before[32];
      size_t pick;
      snprintf(before, sizeof(before), "%s: ",
            msg_hash_to_str(MENU_ENUM_LABEL_VALUE_SIMPLE_CONTINUE));
      pick = simple_band_pick(before, sm->run_title);
      simple_band_back(sm, p_disp, userdata, dims, h + 2.0f,
            simple_band[pick][0], simple_band[pick][1]);
   }
   /* The page coming in: its ground goes as it does */
   else if (sm->slide_on)
   {
      float t = 1.0f - sm->slide_t;
      simple_quad(sm, p_disp, userdata, dims, 0.0f, 0.0f, sm->box_w, h,
            simple_fade(SIMPLE_COL_BG, t * t));
   }
   for (i = 0; i < SIMPLE_PLAY_STEPS; i++)
   {
      float y0    = (float)(int)(h * i / SIMPLE_PLAY_STEPS);
      float y1    = (float)(int)(h * (i + 1) / SIMPLE_PLAY_STEPS);
      uint32_t c0 = simple_play_shade((float)i / SIMPLE_PLAY_STEPS);
      uint32_t c1 = simple_play_shade((float)(i + 1) / SIMPLE_PLAY_STEPS);
      simple_grad_quad(sm, p_disp, userdata, dims, y0, y1 - y0,
            c0, c0, c1, c1);
   }

   simple_note(sm, "NOW PLAYING", x, label_y, dims, sm->accent,
         TEXT_ALIGN_LEFT);
   if (sm->core_note[0])
   {
      simple_fit_note(sm, sm->core_note,
            room - simple_note_width(sm, "NOW PLAYING") - 16.0f * s,
            note, sizeof(note));
      simple_note(sm, note, sm->box_w - x, label_y, dims, SIMPLE_COL_FG,
            TEXT_ALIGN_RIGHT);
   }
   /* One line, cut short, as on Home */
   simple_fit(sm, SIMPLE_FONT_TITLE, title, room, fitted, sizeof(fitted));
   simple_text(sm, SIMPLE_FONT_TITLE, fitted, x, title_y, dims,
         SIMPLE_COL_FG, TEXT_ALIGN_LEFT);
   simple_quad(sm, p_disp, userdata, dims, x, h, room, line,
         SIMPLE_COL_LINE);
}

/* A Games row's note on the right */
static void simple_games_note(const simple_handle_t *sm, const char *label,
      char *s, size_t len)
{
   s[0] = '\0';
   if (string_is_equal(label, MENU_ENUM_LABEL_PLAYLISTS_TAB_STR))
      snprintf(s, len, "%u SYSTEM%s", sm->n_systems,
            sm->n_systems == 1 ? "" : "S");
   else if (string_is_equal(label, MENU_ENUM_LABEL_SIMPLE_ADD_GAMES_STR))
      strlcpy(s, sm->scan_note, len);
}

/* The gamepad's place: a bar in the highlight left of a row, about @y */
static void simple_bar(simple_handle_t *sm, gfx_display_t *p_disp,
      void *userdata, unsigned dims, float y, float h)
{
   simple_quad(sm, p_disp, userdata, dims,
         (SIMPLE_GUTTER - 12.0f) * sm->scale, y - h * 0.5f,
         3.0f * sm->scale, h, sm->accent);
}

/* A focus ring @line dp wide in the highlight, just inside @x, @y, @w,
 * @h, and rounded @r dp as what it is around is. It is filled with
 * @inside: what it goes around is drawn after it. */
static void simple_ring(simple_handle_t *sm, gfx_display_t *p_disp,
      void *userdata, unsigned dims, float x, float y, float w, float h,
      float r, float line, uint32_t inside)
{
   float s  = sm->scale;
   /* Whole pixels, so that quads and corners meet */
   float x0 = (float)(int)(x + 0.5f);
   float y0 = (float)(int)(y + (y < 0.0f ? -0.5f : 0.5f));
   float l  = (float)(int)(line * s + 0.5f);
   w        = (float)(int)(w + 0.5f);
   h        = (float)(int)(h + 0.5f);
   if (l < 1.0f)
      l = 1.0f;
   simple_quad(sm, p_disp, userdata, dims, x0, y0, w, h, sm->accent);
   simple_quad(sm, p_disp, userdata, dims, x0 + l, y0 + l,
         w - 2.0f * l, h - 2.0f * l, inside);
   simple_round(sm, p_disp, userdata, dims, x0 + l, y0 + l,
         w - 2.0f * l, h - 2.0f * l, r - line, sm->accent);
   /* Last, as the inner corners reach past it */
   simple_round(sm, p_disp, userdata, dims, x0, y0, w, h, r, SIMPLE_COL_BG);
}

/* A card's or a start's: Gamepad Mode's, or a quiet one for a controller
 * in touch mode */
/* A cover without art: its name, wrapped, and its system under it */
static void simple_draw_tile(simple_handle_t *sm, unsigned dims,
      const simple_cover_t *cv, float x, float y, float w, float h)
{
   char text[NAME_MAX_LENGTH * 2];
   char line[NAME_MAX_LENGTH];
   char fitted[NAME_MAX_LENGTH];
   unsigned r;
   float s         = sm->scale;
   float k         = simple_shelf_k(sm);
   float pad       = 6.0f * k * s;
   float line_h    = sm->m->font[SIMPLE_FONT_TILE] * 1.25f * s;
   unsigned max    = sm->gamepad ? 3 : SIMPLE_TILE_LINES;
   unsigned lines  = simple_wrap(sm, SIMPLE_FONT_TILE, cv->title,
         w - 2.0f * pad, text, sizeof(text));
   const char *p   = text;

   for (r = 0; r < lines && r < max && *p; r++)
   {
      size_t n = strcspn(p, "\n");
      /* The last that fits takes the rest, cut short */
      if (r + 1 == max && r + 1 < lines)
      {
         char *q;
         strlcpy(line, p, sizeof(line));
         for (q = line; *q; q++)
            if (*q == '\n')
               *q = ' ';
      }
      else
         strlcpy(line, p, MIN(n + 1, sizeof(line)));
      simple_fit(sm, SIMPLE_FONT_TILE, line, w - 2.0f * pad, fitted,
            sizeof(fitted));
      simple_text(sm, SIMPLE_FONT_TILE, fitted, x + pad,
            y + 8.0f * k * s + ((float)r + 0.5f) * line_h, dims,
            SIMPLE_COL_FG, TEXT_ALIGN_LEFT);
      p += n;
      if (*p)
         p++;
   }
   if (cv->sys[0])
   {
      simple_fit_note(sm, cv->sys, w - 2.0f * pad - 4.0f * s, fitted,
            sizeof(fitted));
      simple_note(sm, fitted, x + pad + 2.0f * s, y + h - 15.0f * k * s,
            dims, SIMPLE_COL_DIM, TEXT_ALIGN_LEFT);
   }
}

/* Auto-scan folder and its copy, which together are the row's tap target
 * and focus: first on Add Folder's page, and on Games with no games, there
 * under START HERE. */
static void simple_draw_start(simple_handle_t *sm, gfx_display_t *p_disp,
      void *userdata, unsigned dims, float top, const char *word,
      bool selected)
{
   char text[512];
   char line[256];
   unsigned r;
   const char *p;
   float s      = sm->scale;
   float k      = simple_shelf_k(sm);
   float x      = SIMPLE_GUTTER * s;
   float w      = sm->box_w;
   float head   = simple_start_head(sm);
   float y0     = top + head;
   float line_h = simple_start_line(sm) * s;

   if (sm->games_empty)
      simple_note(sm, "START HERE", x, top + head * 0.65f, dims,
            sm->accent, TEXT_ALIGN_LEFT);
   if (selected && (sm->gamepad || sm->keys))
   {
      float h = simple_start_h(sm) - 2.0f * SIMPLE_START_BELOW * k * s
         + 8.0f * k * s;
      simple_bar(sm, p_disp, userdata, dims,
            y0 + (SIMPLE_START_BELOW - 4.0f) * k * s + h * 0.5f, h);
   }
   simple_text(sm, SIMPLE_FONT_WORD, word, x,
         y0 + SIMPLE_START_TITLE * k * s, dims, SIMPLE_COL_FG,
         TEXT_ALIGN_LEFT);
   simple_wrap(sm, SIMPLE_FONT_FULL, msg_hash_to_str(
               MENU_ENUM_LABEL_VALUE_SIMPLE_AUTO_SCAN_COPY),
         w - 2.0f * x, text, sizeof(text));
   p = text;
   for (r = 0; r < sm->start_lines && *p; r++)
   {
      size_t n = strcspn(p, "\n");
      strlcpy(line, p, MIN(n + 1, sizeof(line)));
      simple_text(sm, SIMPLE_FONT_FULL, line, x,
            y0 + SIMPLE_START_COPY * k * s + ((float)r + 0.5f) * line_h,
            dims,
            SIMPLE_COL_MUTED, TEXT_ALIGN_LEFT);
      p += n;
      if (*p)
         p++;
   }
}

/* A shelf: its header line, the row's tap target and focus, and covers
 * under it to the box's edge */
static void simple_draw_shelf(simple_handle_t *sm, gfx_display_t *p_disp,
      void *userdata, unsigned dims, size_t i, float top, bool selected)
{
   unsigned c;
   int k_shelf = sm->row_shelf[i];
   float s     = sm->scale;
   float k     = simple_shelf_k(sm);
   float w     = sm->box_w;
   float x     = SIMPLE_GUTTER * s;
   float head  = SIMPLE_SHELF_HEAD * k * s;
   float cw    = SIMPLE_COVER_W * k * s;
   float ch    = SIMPLE_COVER_H * k * s;
   float y0    = top + head + SIMPLE_SHELF_ABOVE * k * s;
   float mid   = top + head * 0.65f;
   bool focus  = selected && (sm->gamepad || sm->keys);
   bool covers = focus && sm->cover_row == i;

   if (focus && !covers)
      simple_bar(sm, p_disp, userdata, dims, mid,
            sm->m->list_row * 0.5f * s);
   simple_note(sm, k_shelf ? "FAVORITES" : "RECENT", x, mid, dims,
         sm->accent, TEXT_ALIGN_LEFT);
   simple_note(sm, "ALL \xE2\x86\x92", w - x, mid, dims, SIMPLE_COL_DIM,
         TEXT_ALIGN_RIGHT);

   for (c = 0; c < sm->n_covers[k_shelf]; c++)
   {
      simple_cover_t *cv = &sm->covers[k_shelf][c];
      float cx           = x + (float)c * simple_shelf_step(sm)
         - sm->shelf_x[k_shelf];
      int status         = retro_atomic_load_acquire_int(&cv->thumb.status);
      if (cx >= w)
         break;
      if (cx + cw <= -sm->left)
         continue;
      /* Clear of the cover */
      if (covers && c == sm->cover_at)
         simple_ring(sm, p_disp, userdata, dims, cx - 4.0f * s,
               y0 - 4.0f * s, cw + 8.0f * s, ch + 8.0f * s,
               SIMPLE_R_COVER * k + 4.0f, 2.0f, SIMPLE_COL_BG);
      if (cv->path[0] && status == GFX_THUMBNAIL_STATUS_AVAILABLE)
         simple_cover_draw(sm, p_disp, userdata, dims, (unsigned)k_shelf, c,
               cx, y0, cw, ch);
      else
      {
         simple_quad(sm, p_disp, userdata, dims, cx, y0, cw, ch,
               SIMPLE_COL_TILE);
         /* While its art is on its way, the tile stays empty */
         if (!cv->path[0] || status == GFX_THUMBNAIL_STATUS_MISSING)
            simple_draw_tile(sm, dims, cv, cx, y0, cw, ch);
      }
      simple_round(sm, p_disp, userdata, dims, cx, y0, cw, ch,
            SIMPLE_R_COVER * k, SIMPLE_COL_BG);
   }
}

/* A game list's row: its cover, or its initial on a tile, its name and
 * when it was last played */
static void simple_draw_game_row(simple_handle_t *sm, gfx_display_t *p_disp,
      void *userdata, unsigned dims, size_t i, float top, float h,
      const char *word)
{
   float s                = sm->scale;
   float k                = sm->gamepad ? 0.7f : 1.0f;
   float x                = SIMPLE_GUTTER * s;
   float w                = sm->box_w;
   float cw               = SIMPLE_ROW_COVER_W * k * s;
   float ch               = SIMPLE_ROW_COVER_H * k * s;
   float cy               = top + (h - ch) * 0.5f;
   float tx               = sm->art_off ? x : x + SIMPLE_ROW_TEXT_X * k * s;
   float note_w           = 0.0f;
   simple_row_art_t *ra   = &sm->row_art[i % SIMPLE_ROW_ARTS];
   bool mine              = ra->row == i;
   int status             = mine
      ? retro_atomic_load_acquire_int(&ra->thumb.status)
      : GFX_THUMBNAIL_STATUS_UNKNOWN;

   /* Without box art, the rows are plain */
   if (     !sm->art_off && mine && ra->path[0]
         && status == GFX_THUMBNAIL_STATUS_AVAILABLE)
      simple_cover_draw(sm, p_disp, userdata, dims, SIMPLE_SHELVES,
            (unsigned)(i % SIMPLE_ROW_ARTS), x, cy, cw, ch);
   else if (!sm->art_off)
   {
      simple_quad(sm, p_disp, userdata, dims, x, cy, cw, ch,
            SIMPLE_COL_TILE);
      if (mine && (!ra->path[0] || status == GFX_THUMBNAIL_STATUS_MISSING))
         simple_text(sm, SIMPLE_FONT_FULL, ra->initial, x + cw * 0.5f,
               cy + ch * 0.5f, dims, SIMPLE_COL_MUTED, TEXT_ALIGN_CENTER);
   }
   if (!sm->art_off)
      simple_round(sm, p_disp, userdata, dims, x, cy, cw, ch,
            SIMPLE_R_ROW * k, SIMPLE_COL_BG);
   if (mine && ra->note[0])
   {
      note_w = simple_note_width(sm, ra->note);
      simple_note(sm, ra->note, w - x, top + h * 0.5f, dims, SIMPLE_COL_DIM,
            TEXT_ALIGN_RIGHT);
   }
   {
      /* One line in RetroArch's lists' smaller type, cut short: the list
       * is read by its names' starts, without "(USA)" */
      char fitted[NAME_MAX_LENGTH];
      char name[NAME_MAX_LENGTH];
      char *tags;
      strlcpy(name, word, sizeof(name));
      if (     ((tags = strstr(name, " (")) && tags != name)
            || ((tags = strstr(name, " [")) && tags != name))
         *tags = '\0';
      simple_fit(sm, SIMPLE_FONT_FULL, name,
            w - x - tx - (note_w > 0.0f ? note_w + 16.0f * s : 0.0f),
            fitted, sizeof(fitted));
      simple_text(sm, SIMPLE_FONT_FULL, fitted, tx, top + h * 0.5f, dims,
            SIMPLE_COL_FG, TEXT_ALIGN_LEFT);
   }
}

/* A system's card: a fan of its first games' covers, its name on up to
 * two lines and its number of games */
static void simple_draw_card_sys(simple_handle_t *sm, gfx_display_t *p_disp,
      void *userdata, unsigned dims, size_t i, float top, float h,
      const char *word, bool selected)
{
   char text[NAME_MAX_LENGTH * 2];
   char line[NAME_MAX_LENGTH];
   char fitted[NAME_MAX_LENGTH];
   unsigned f, r, lines;
   unsigned fan[SIMPLE_FAN];
   unsigned n_fan         = 0;
   float cx, cw;
   float s                = sm->scale;
   float k                = simple_sys_k(sm);
   float pad              = SIMPLE_SYS_PAD * k * s;
   float line_h           = sm->m->font[SIMPLE_FONT_FULL] * 1.2f * s;
   simple_sys_card_t *sc  = &sm->sys_cards[i % SIMPLE_SYS_CARDS];
   bool mine              = sc->row == i;
   const char *name       = (mine && sc->name[0]) ? sc->name : word;
   const char *p;

   simple_card_x(sm, i, &cx, &cw);
   if (selected && (sm->gamepad || sm->keys))
      simple_ring(sm, p_disp, userdata, dims, cx, top, cw, h,
            SIMPLE_R_CARD * k, 1.5f, SIMPLE_COL_TILE);
   else
   {
      simple_quad(sm, p_disp, userdata, dims, cx, top, cw, h,
            SIMPLE_COL_TILE);
      simple_round(sm, p_disp, userdata, dims, cx, top, cw, h,
            SIMPLE_R_CARD * k, SIMPLE_COL_BG);
   }

   /* Only covers with art, once they are there, each over the one to its
    * right: an image that would not load is left out. Without any, the
    * space stays empty. */
   for (f = 0; mine && f < sc->n_art; f++)
      if (retro_atomic_load_acquire_int(&sc->thumb[f].status)
            != GFX_THUMBNAIL_STATUS_MISSING)
         fan[n_fan++] = f;
   for (f = n_fan; f-- > 0 && !sm->art_off; )
   {
      /* Whole pixels, so that covers and corners meet */
      float fx = (float)(int)(cx + pad
            + (float)f * SIMPLE_FAN_STEP * k * s + 0.5f);
      float fw = (float)(int)(SIMPLE_FAN_W * k * s + 0.5f);
      float fh = (float)(int)(SIMPLE_FAN_H * k * s + 0.5f);
      float fy = (float)(int)(top + pad + (top + pad < 0.0f ? -0.5f : 0.5f));
      if (retro_atomic_load_acquire_int(&sc->thumb[fan[f]].status)
            != GFX_THUMBNAIL_STATUS_AVAILABLE)
         continue;
      simple_cover_draw(sm, p_disp, userdata, dims,
            SIMPLE_SHELVES + 1 + fan[f],
            (unsigned)(i % SIMPLE_SYS_CARDS), fx, fy, fw, fh);
      simple_round(sm, p_disp, userdata, dims, fx, fy, fw, fh,
            SIMPLE_R_ROW * k, SIMPLE_COL_TILE);
      /* A line of the card's grey sets it off the cover under it, whose
       * part still to be seen is rounded as a whole one is */
      if (f + 1 < n_fan)
      {
         float gap = (float)(int)(2.0f * s + 0.5f);
         float r   = (float)(int)(SIMPLE_R_ROW * k * s + 0.5f);
         simple_quad(sm, p_disp, userdata, dims, fx + fw, fy, gap, fh,
               SIMPLE_COL_TILE);
         simple_corner(sm, p_disp, userdata, dims, 0, fx + fw + gap, fy, r,
               SIMPLE_COL_TILE);
         simple_corner(sm, p_disp, userdata, dims, 2, fx + fw + gap,
               fy + fh - r, r, SIMPLE_COL_TILE);
      }
   }

   lines = simple_wrap(sm, SIMPLE_FONT_FULL, name, cw - 2.0f * pad, text,
         sizeof(text));
   p     = text;
   for (r = 0; r < lines && r < 2 && *p; r++)
   {
      size_t n = strcspn(p, "\n");
      if (r == 1 && lines > 2)
      {
         char *q;
         strlcpy(line, p, sizeof(line));
         for (q = line; *q; q++)
            if (*q == '\n')
               *q = ' ';
      }
      else
         strlcpy(line, p, MIN(n + 1, sizeof(line)));
      simple_fit(sm, SIMPLE_FONT_FULL, line, cw - 2.0f * pad, fitted,
            sizeof(fitted));
      simple_text(sm, SIMPLE_FONT_FULL, fitted, cx + pad,
            top + (90.0f * k) * s + ((float)r + 0.5f) * line_h, dims,
            SIMPLE_COL_FG, TEXT_ALIGN_LEFT);
      p += n;
      if (*p)
         p++;
   }
   if (mine && sc->loaded)
   {
      char count[32];
      snprintf(count, sizeof(count), "%u GAME%s", sc->n_games,
            sc->n_games == 1 ? "" : "S");
      simple_note(sm, count, cx + pad, top + h - 18.5f * k * s, dims,
            SIMPLE_COL_DIM, TEXT_ALIGN_LEFT);
   }
}

/* A menu layout to choose in Quick Setup, with its Home */
static void simple_draw_card_setup(simple_handle_t *sm,
      gfx_display_t *p_disp, void *userdata, unsigned dims, size_t i,
      float top, float h, const char *word, bool selected)
{
   char fitted[NAME_MAX_LENGTH];
   float cx, cw, pw, ph;
   float s    = sm->scale;
   float k    = simple_setup_k(sm);
   float pad  = SIMPLE_SETUP_PAD * k * s;
   float art  = SIMPLE_SETUP_ART_H * k * s;
   float r    = SIMPLE_R_CARD * k;
   float ring = (float)(int)(2.0f * s + 0.5f);

   /* Whole pixels, so that quads and corners meet */
   simple_card_x(sm, i, &cx, &cw);
   cx  = (float)(int)(cx + 0.5f);
   cw  = (float)(int)(cw + 0.5f);
   top = (float)(int)(top + (top < 0.0f ? -0.5f : 0.5f));
   h   = (float)(int)(h + 0.5f);
   if (selected)
      simple_quad(sm, p_disp, userdata, dims, cx - ring, top - ring,
            cw + 2.0f * ring, h + 2.0f * ring, sm->accent);
   simple_quad(sm, p_disp, userdata, dims, cx, top, cw, h, SIMPLE_COL_TILE);
   simple_round(sm, p_disp, userdata, dims, cx, top, cw, h, r,
         selected ? sm->accent : SIMPLE_COL_BG);
   /* The highlight, rounded as the card is */
   if (selected)
      simple_round(sm, p_disp, userdata, dims, cx - ring, top - ring,
            cw + 2.0f * ring, h + 2.0f * ring, r + 2.0f, SIMPLE_COL_BG);

   simple_quad(sm, p_disp, userdata, dims, cx + pad, top + pad,
         cw - 2.0f * pad, art, SIMPLE_COL_PHONE);
   pw = SIMPLE_SETUP_PHONE_W * k * s;
   ph = pw * 1000.0f / 552.0f;
   if (ph > art)
      ph = art;
   simple_cover_draw(sm, p_disp, userdata, dims,
         SIMPLE_SHELVES + 1 + SIMPLE_FAN, (unsigned)i,
         cx + (cw - pw) * 0.5f, top + pad, pw, ph);
   simple_round(sm, p_disp, userdata, dims, cx + pad, top + pad,
         cw - 2.0f * pad, art, SIMPLE_R_COVER * k, SIMPLE_COL_TILE);
   simple_fit(sm, SIMPLE_FONT_FULL, word, cw - 2.0f * pad, fitted,
         sizeof(fitted));
   simple_text(sm, SIMPLE_FONT_FULL, fitted, cx + pad,
         top + SIMPLE_SETUP_NAME * k * s, dims, SIMPLE_COL_FG,
         TEXT_ALIGN_LEFT);
}

/* The shelf cover under a tap, as its shelf's row and its game */
static bool simple_cover_at(const simple_handle_t *sm, float px, float py,
      size_t *row, unsigned *cover)
{
   size_t i;
   float s  = sm->scale;
   float k  = simple_shelf_k(sm);
   float cw = SIMPLE_COVER_W * k * s;
   float gp = SIMPLE_COVER_GAP * k * s;
   float x  = SIMPLE_GUTTER * s;

   for (i = 0; i < SIMPLE_SHELVES; i++)
   {
      float top, h, y0, c;
      if (!simple_is_shelf(sm, i))
         continue;
      simple_entry_rect(sm, i, &top, &h);
      y0 = top + (SIMPLE_SHELF_HEAD + SIMPLE_SHELF_ABOVE) * k * s;
      {
         float ox = px - x + sm->shelf_x[sm->row_shelf[i]];
         if (py < y0 || py >= top + h || ox < 0.0f)
            continue;
         c = ox / (cw + gp);
         if (     ox - (float)(int)c * (cw + gp) > cw
               || (unsigned)c >= sm->n_covers[sm->row_shelf[i]])
            return false;
      }
      *row   = i;
      *cover = (unsigned)c;
      return true;
   }
   return false;
}

/* RetroArch's ON and OFF, as other options are written, and Boxart as
 * the rows about it are. Other languages have them as they want them. */
static const char *simple_option_word(const char *word)
{
   if (string_is_equal(word, "ON"))
      return "On";
   if (string_is_equal(word, "OFF"))
      return "Off";
   if (string_is_equal(word, "Boxart"))
      return "Box Art";
   return word;
}

/* A Cores row's note; true to have it in the highlight. A system's is in
 * its label (menu_displaylist.c). */
static bool simple_cores_note(const file_list_t *list, size_t i,
      const char *value, char *s, size_t len)
{
   const struct item_file *item = &list->list[i];
   s[0] = '\0';
   if (item->type != FILE_TYPE_DOWNLOAD_CORE)
   {
      if (item->alt && item->label)
         simple_upper(s, item->label, len);
      return item->entry_idx != 0;
   }
   /* RetroArch's mark for an installed core */
   if (value[0])
      strlcpy(s, "DOWNLOADED", len);
   else if (item->entry_idx)
      strlcpy(s, "RECOMMENDED", len);
   return true;
}

/* A Touch Layout row's note: the gamepad shown, in the highlight (true),
 * and how many there are */
static bool simple_touch_note(const simple_handle_t *sm, const char *label,
      char *s, size_t len)
{
   s[0] = '\0';
   if (string_is_equal(label, MENU_ENUM_LABEL_OVERLAY_EDIT_LAYOUT_STR))
   {
      simple_upper(s, sm->pad_name, len);
      return true;
   }
   if (     sm->pads && string_is_equal(label,
            MENU_ENUM_LABEL_OVERLAY_LAYOUT_PROFILE_LOAD_STR))
      snprintf(s, len, "%u GAMEPAD%s", sm->pads, sm->pads == 1 ? "" : "S");
   return false;
}

static void simple_draw_rows(simple_handle_t *sm, gfx_display_t *p_disp,
      void *userdata, unsigned dims, file_list_t *list, size_t selection)
{
   size_t i;
   char note[NAME_MAX_LENGTH];
   float s      = sm->scale;
   float w      = sm->box_w;
   float x      = SIMPLE_GUTTER * s;
   float line   = s < 1.0f ? 1.0f : s;
   float bottom = simple_rows_bottom(sm, dims);
   float view_t = simple_view_top(sm);
   enum simple_font word_font = sm->is_home
      ? SIMPLE_FONT_HOME
      : (sm->full ? SIMPLE_FONT_FULL : SIMPLE_FONT_WORD);

   if (sm->setup)
      simple_draw_setup(sm, dims);

   for (i = sm->first; i < list->size; i++)
   {
      const char *word;
      const char *head;
      float note_alpha = 1.0f;
      float top, h, centre, above;
      menu_entry_t *entry = &sm->entry;
      bool selected       = (i == selection);
      bool more           = !sm->is_home && i == sm->more_idx;
      bool strong         = false;

      simple_entry_rect(sm, i, &top, &h);
      head  = simple_heading(sm, i);
      above = head ? sm->head_h + (i ? sm->head_gap : 0.0f) : 0.0f;
      if (top + h <= view_t)
         continue;
      if (     top - above >= bottom
            || (sm->is_home && top + h > bottom))
         break;
      centre = more ? top + h - sm->head_h * 0.35f : top + h * 0.5f;

      MENU_ENTRY_INITIALIZE((*entry));
      entry->flags |= MENU_ENTRY_FLAG_RICH_LABEL_ENABLED
                    | MENU_ENTRY_FLAG_VALUE_ENABLED;
      menu_entry_get(entry, 0, i, NULL, true);
      /* (the drawing thread's own) */
      if (entry->rich_label[0])
         simple_saf_name(entry->rich_label);
      else
         simple_saf_name(entry->path);
      word = entry->rich_label[0] ? entry->rich_label : entry->path;
      if (sm->cores && list->list[i].alt)
         word = list->list[i].alt;
      if (sm->opts)
         word = simple_option_word(word);
      /* Whole rows only: a part row's centre can be under the header */
      if (sm->log_rows && top >= view_t - 0.5f && top + h <= bottom + 0.5f)
         simple_log("row %u y=%d-%d \"%s\"", (unsigned)i, (int)top,
               (int)(top + h), word);

      if (simple_is_shelf(sm, i))
      {
         simple_draw_shelf(sm, p_disp, userdata, dims, i, top, selected);
         continue;
      }
      if (simple_is_start(sm, i))
      {
         simple_draw_start(sm, p_disp, userdata, dims, top, word, selected);
         continue;
      }
      if (simple_is_card(sm, i) && sm->setup)
      {
         simple_draw_card_setup(sm, p_disp, userdata, dims, i, top, h,
               word, selected);
         continue;
      }
      if (simple_is_card(sm, i))
      {
         simple_draw_card_sys(sm, p_disp, userdata, dims, i, top, h, word,
               selected);
         continue;
      }

      /* Touch has no selection, but a controller in touch mode has */
      if (selected && (sm->gamepad || sm->keys))
      {
         float mark_h = sm->has_continue && i == 0
            ? (sm->m->cont_title_y - sm->m->cont_label_y + 24.0f) * s
            : h * 0.5f;
         float mark_y = sm->has_continue && i == 0
            ? (sm->m->cont_label_y - 8.0f) * s
            : centre - mark_h * 0.5f;
         /* No sliver of it for a setup row still to be scrolled to */
         if (!sm->setup || centre < simple_rows_bottom(sm, dims))
            simple_bar(sm, p_disp, userdata, dims, mark_y + mark_h * 0.5f,
                  mark_h);
      }

      if (sm->has_continue && i == 0)
      {
         simple_draw_continue(sm, dims, word, selected);
         continue;
      }

      /* Lines go between two rows of the same list or section. One that
       * stops too near the header's, which stays, would look double. */
      if (     !more && i > 0 && !head && i != sm->sub_from
            && !simple_is_block(sm, i)
            /* The first row after a grid or shelves starts a list */
            && !((sm->systems || sm->setup) && i == sm->card_end)
            && !simple_is_block(sm, i - 1)
            && (sm->is_home || top > view_t + 4.0f * s))
         simple_quad(sm, p_disp, userdata, dims, x, top, w - 2.0f * x, line,
               SIMPLE_COL_LINE);
      if (head)
      {
         simple_upper(note, head, sizeof(note));
         simple_note(sm, note, x, top - sm->head_h * 0.35f, dims,
               sm->accent, TEXT_ALIGN_LEFT);
      }
      if (sm->game_list)
      {
         simple_draw_game_row(sm, p_disp, userdata, dims, i, top, h, word);
         continue;
      }

      if (sm->is_home)
         simple_home_note(sm, list->list[i].label, note, sizeof(note));
      else if (sm->games)
         simple_games_note(sm, list->list[i].label, note, sizeof(note));
      else if (sm->detail)
         simple_detail_note(sm, list->list[i].label, note, sizeof(note));
      else if (sm->cores)
         strong = simple_cores_note(list, i, entry->value, note,
               sizeof(note));
      else if (entry->value[0] && !string_is_equal(entry->value, "..."))
         simple_upper(note, simple_option_word(entry->value), sizeof(note));
      else if (sm->touch_page)
         strong = simple_touch_note(sm, list->list[i].label, note,
               sizeof(note));
      else
         simple_settings_note(sm, list->list[i].label, note,
               sizeof(note), &note_alpha);

      {
         char fitted[NAME_MAX_LENGTH];
         rarch_setting_t *setting = sm->is_home ? NULL
            : simple_row_setting(list, i);
         float max_note = (w - 2.0f * x)
            * ((sm->settings_page || sm->games) ? 0.6f : 0.5f);
         float note_w;
         bool choice    = note[0] && simple_is_choice(setting, entry->value);
         bool text      = setting && setting->type == ST_STRING;

         if (more)
            strlcpy(note, !sm->more_opens ? "\xE2\x80\xBA"
                  : sm->more_open ? "\xE2\x88\x92" : "+", sizeof(note));
         else if (sm->opts && (entry->flags & MENU_ENTRY_FLAG_CHECKED))
            strlcpy(note, "CURRENT", sizeof(note));
         else if (text && !entry->value[0])
            strlcpy(note, "NOT SET", sizeof(note));
         /* A password is not put on screen */
         else if (text && setting->ui_type == ST_UI_TYPE_PASSWORD_LINE_EDIT)
            strlcpy(note, "SET", sizeof(note));
         note_w = simple_note_width(sm, note);
         if (!sm->is_home && note_w > max_note)
         {
            if (text)
               strlcpy(note, "SET", sizeof(note));
            else
            {
               simple_fit_note(sm, note, max_note, fitted, sizeof(fitted));
               strlcpy(note, fitted, sizeof(note));
            }
            note_w = simple_note_width(sm, note);
         }

         /* Values a tap changes are bright; open-ended ones have arrows */
         if (     (choice && simple_options(setting))
               || (note[0] && setting && setting->type == ST_BOOL))
         {
            simple_note(sm, note, w - x, centre, dims,
                  setting->enum_idx == MENU_ENUM_LABEL_MENU_SIMPLE_COLOR
                  ? sm->accent : SIMPLE_COL_FG, TEXT_ALIGN_RIGHT);
            note[0] = '\0';
         }
         else if (choice)
         {
            float lc, rc, vr;
            simple_arrows(sm, dims, note_w, &lc, &rc, &vr);
            simple_mark(sm, "\xE2\x80\xB9", lc, centre, dims,
                  SIMPLE_COL_MUTED);
            simple_mark(sm, "\xE2\x80\xBA", rc, centre, dims,
                  SIMPLE_COL_MUTED);
            simple_note(sm, note, vr, centre, dims, SIMPLE_COL_FG,
                  TEXT_ALIGN_RIGHT);
            note_w = (w - x) - (lc - 24.0f * s);
            note[0] = '\0';
         }
         if (more)
         {
            simple_mark(sm, note, w - x - simple_mark_size(sm) * 0.5f
                  * (sm->more_opens ? SIMPLE_MARK_SIGN : SIMPLE_MARK_ARROW),
                  centre, dims, sm->accent);
            simple_upper(note, word, sizeof(note));
            simple_note(sm, note, x, centre, dims, sm->accent,
                  TEXT_ALIGN_LEFT);
            continue;
         }
         simple_draw_word(sm, (i >= sm->sub_from && !sm->is_home)
               ? SIMPLE_FONT_FULL : word_font, word,
               x, centre, sm->cores ? 0.0f : h,
               w - 2.0f * x - (note_w > 0.0f ? note_w + 16.0f * s : 0.0f),
               dims, (sm->opts_color && i < MENU_SIMPLE_COLOR_LAST)
               ? simple_accent[simple_pal == &simple_light][i]
               : (((sm->games && sm->games_empty && i < sm->more_idx)
                  || (sm->detail && string_is_equal(list->list[i].label,
                     MENU_ENUM_LABEL_DELETE_ENTRY_STR)))
                  ? SIMPLE_COL_MUTED : SIMPLE_COL_FG));

         if (i == sm->open_idx && simple_is_number(setting, entry->value))
         {
            float st, x0, x1, frac;
            if (simple_slider_rect(sm, dims, &st, &x0, &x1))
            {
               float sc = st + h * 0.5f;
               frac = (simple_number_get(setting) - setting->min)
                  / (setting->max - setting->min);
               if (frac < 0.0f)
                  frac = 0.0f;
               if (frac > 1.0f)
                  frac = 1.0f;
               simple_mark(sm, "\xE2\x88\x92", x + 8.0f * s, sc, dims,
                     SIMPLE_COL_MUTED);
               simple_mark(sm, "+", w - x - 8.0f * s, sc, dims,
                     SIMPLE_COL_MUTED);
               simple_quad(sm, p_disp, userdata, dims, x0, sc - s, x1 - x0,
                     2.0f * s, SIMPLE_COL_LINE);
               simple_quad(sm, p_disp, userdata, dims, x0, sc - s,
                     (x1 - x0) * frac, 2.0f * s, SIMPLE_COL_FG);
               simple_quad(sm, p_disp, userdata, dims,
                     x0 + (x1 - x0) * frac - 1.5f * s, sc - 9.0f * s,
                     3.0f * s, 18.0f * s, SIMPLE_COL_FG);
            }
         }
      }
      /* A game's Play says so in the highlight */
      simple_note(sm, note, w - x, centre, dims,
            (strong || (sm->detail && string_is_equal(list->list[i].label,
               MENU_ENUM_LABEL_RUN_STR))) ? sm->accent
            : ((SIMPLE_COL_DIM & ~0xFFu)
               | (uint32_t)(note_alpha * 255.0f + 0.5f)), TEXT_ALIGN_RIGHT);
   }
   sm->log_rows = false;
}

static void simple_draw_hints(simple_handle_t *sm, gfx_display_t *p_disp,
      void *userdata, unsigned dims)
{
   float s      = sm->scale;
   float w      = sm->box_w;
   float box_b  = simple_box_bottom(sm, dims);
   float y      = box_b - 14.0f * s;

   simple_quad(sm, p_disp, userdata, dims, 0.0f, box_b, w,
         s < 1.0f ? 1.0f : s, SIMPLE_COL_LINE);
   /* OK and Cancel can be swapped (the default here): name them so */
   simple_note(sm, config_get_ptr()->bools.input_menu_swap_ok_cancel_buttons
         ? "B OPEN   A BACK   \xE2\x86\x95 MOVE"
         : "A OPEN   B BACK   \xE2\x86\x95 MOVE",
         SIMPLE_GUTTER * s, y, dims, SIMPLE_COL_MUTED, TEXT_ALIGN_LEFT);
}

/* The text being typed, at the top: a keyboard covers the bottom */
static void simple_draw_kb(simple_handle_t *sm, gfx_display_t *p_disp,
      void *userdata, unsigned dims)
{
   char line[sizeof(sm->kb_text)];
   unsigned r;
   const char *p  = sm->kb_text;
   float s        = sm->scale;
   float w        = sm->box_w;
   float x        = SIMPLE_GUTTER * s;
   float tx       = 2.0f * x;
   float line_h   = sm->m->font[SIMPLE_FONT_FULL] * SIMPLE_KB_LINE * s;
   float note_h   = sm->m->font[SIMPLE_FONT_NOTE] * 2.0f * s;
   float pad      = SIMPLE_KB_PAD * s * (sm->gamepad ? 0.5f : 1.0f);
   float top      = sm->m->list_top * s;
   float y        = top + pad + note_h + pad * 0.5f;
   unsigned max   = sm->gamepad ? 3 : SIMPLE_KB_LINES;
   unsigned shown = sm->kb_lines > max ? max : sm->kb_lines;
   /* The lines around the cursor */
   unsigned first = sm->kb_cursor_line >= max
      ? sm->kb_cursor_line - max + 1 : 0;

   simple_quad(sm, p_disp, userdata, dims, 0.0f, 0.0f, w,
         simple_box_bottom(sm, dims), 0x000000A6);
   simple_quad(sm, p_disp, userdata, dims, x, top, w - 2.0f * x,
         y - top + (float)shown * line_h + pad * 0.5f + note_h + pad,
         SIMPLE_COL_SHEET);
   simple_note(sm, sm->kb_label, tx, top + pad + note_h * 0.5f, dims,
         SIMPLE_COL_MUTED, TEXT_ALIGN_LEFT);

   for (r = 0; r < first + shown; r++)
   {
      size_t n = strcspn(p, "\n");
      if (r >= first)
      {
         float ly = y + (float)(r - first) * line_h;
         memcpy(line, p, n);
         line[n] = '\0';
         if (sm->kb_selected && n)
            simple_quad(sm, p_disp, userdata, dims, tx, ly,
                  (float)font_driver_get_message_width(
                     sm->fonts[SIMPLE_FONT_FULL].font, line, n, 1.0f),
                  line_h, SIMPLE_COL_SELECT);
         simple_text(sm, SIMPLE_FONT_FULL, line, tx, ly + line_h * 0.5f,
               dims, SIMPLE_COL_FG, TEXT_ALIGN_LEFT);
         if (     r == sm->kb_cursor_line && !sm->kb_selected
               && ((menu_driver_get_current_time() / 500000) & 1))
            simple_quad(sm, p_disp, userdata, dims, tx + sm->kb_cursor_x,
                  ly + line_h * 0.15f, 2.0f * s, line_h * 0.7f,
                  sm->accent);
      }
      p += n;
      if (*p)
         p++;
   }
   simple_note(sm, "DONE SAVES \xC2\xB7 BACK CANCELS", tx,
         y + (float)shown * line_h + pad * 0.5f + note_h * 0.5f, dims,
         SIMPLE_COL_MUTED, TEXT_ALIGN_LEFT);

   /* Without the system's keyboard, RetroArch's own */
   gfx_display_draw_keyboard(p_disp, userdata, dims, 0,
         sm->fonts[SIMPLE_FONT_FULL].font, menu_state_get_ptr()->osk_grid,
         input_driver_keyboard_textbox_focus()
         ? 44 : menu_state_get_ptr()->osk_ptr, SIMPLE_COL_FG);
}

static void simple_draw_card(simple_handle_t *sm, gfx_display_t *p_disp,
      void *userdata, unsigned dims)
{
   char line[256];
   unsigned r;
   const char *p = sm->card_text;
   float s       = sm->scale;
   float w       = sm->box_w;
   float x       = SIMPLE_GUTTER * s;
   float tx      = 2.0f * SIMPLE_GUTTER * s;
   float row_h   = sm->m->list_row * s;
   float y       = sm->card_y + (SIMPLE_CARD_PAD + sm->card_line * 0.5f) * s;
   unsigned rows = sm->card_confirm ? 2 : 1;
   static const enum msg_hash_enums answers[2][2] = {
      { MENU_ENUM_LABEL_VALUE_BASIC_MENU_CONTROLS_OK, MSG_UNKNOWN },
      { MENU_ENUM_LABEL_VALUE_YES, MENU_ENUM_LABEL_VALUE_NO }
   };

   simple_quad(sm, p_disp, userdata, dims, 0.0f, 0.0f, w,
         simple_box_bottom(sm, dims), 0x000000A6);
   simple_round_quad(sm, p_disp, userdata, dims, x, sm->card_y,
         w - 2.0f * x, sm->card_h, SIMPLE_R_CARD, SIMPLE_COL_SHEET);

   for (r = 0; r < sm->card_lines && *p; r++)
   {
      size_t n = strcspn(p, "\n");
      strlcpy(line, p, n + 1 < sizeof(line) ? n + 1 : sizeof(line));
      if (sm->card_confirm)
         simple_note(sm, line, tx, y, dims, sm->accent, TEXT_ALIGN_LEFT);
      else
         simple_text(sm, SIMPLE_FONT_WORD, line, tx, y, dims,
               SIMPLE_COL_FG, TEXT_ALIGN_LEFT);
      y += sm->card_line * s;
      p += n;
      if (*p == '\n')
         p++;
   }

   for (r = 0; r < rows; r++)
   {
      float ry = sm->card_rows_y + (float)r * row_h;
      simple_quad(sm, p_disp, userdata, dims, tx, ry, w - 2.0f * tx,
            s < 1.0f ? 1.0f : s, SIMPLE_COL_LINE);
      simple_text(sm, SIMPLE_FONT_WORD,
            msg_hash_to_str(answers[sm->card_confirm ? 1 : 0][r]),
            tx, ry + row_h * 0.5f, dims,
            r == 0 ? SIMPLE_COL_FG : SIMPLE_COL_MUTED, TEXT_ALIGN_LEFT);
   }
}

static void simple_clip_end(gfx_display_t *p_disp, void *userdata,
      unsigned dims)
{
   gfx_display_flush_batch(p_disp);
   if (p_disp->dispctx && p_disp->dispctx->scissor_end)
      p_disp->dispctx->scissor_end(userdata, dims);
}

static void simple_frame(void *data, video_frame_info_t *video_info)
{
   int i;
   simple_handle_t *sm            = (simple_handle_t*)data;
   gfx_display_t *p_disp          = disp_get_ptr();
   video_driver_state_t *video_st = video_state_get_ptr();
   struct menu_state *menu_st     = menu_state_get_ptr();
   menu_list_t *menu_list         = menu_st->entries.list;
   file_list_t *list              = menu_list ? MENU_LIST_GET_SELECTION(menu_list, 0) : NULL;
   void *userdata                 = video_info->userdata;
   unsigned dims                  = video_info->dims;
   float w;
   float h                        = (float)VIDEO_SCALE_H(dims);
   float box_b;
   float slide_in                 = 0.0f;
   float ground;
   unsigned rec_cur;

   if (!sm || !sm->fonts[SIMPLE_FONT_WORD].font)
      return;

   w     = sm->box_w;
   box_b = simple_box_bottom(sm, dims);

   if (video_st->current_video && video_st->current_video->set_viewport)
      video_st->current_video->set_viewport(video_st->data, dims, true, false);

   for (i = 0; i < SIMPLE_FONT_LAST; i++)
   {
      font_driver_bind_block(sm->fonts[i].font, &sm->fonts[i].raster_block);
      sm->fonts[i].raster_block.carr.coords.vertices = 0;
   }

   /* The Game menu's header has the game behind it */
   ground = sm->playing
      ? (float)(int)(simple_play_h(sm) * sm->scale) : 0.0f;
   simple_quad(sm, p_disp, userdata, dims, 0.0f, ground, w, box_b - ground,
         SIMPLE_COL_BG);
   if (box_b < h)
      simple_quad(sm, p_disp, userdata, dims, 0.0f, box_b, w, h - box_b,
            SIMPLE_COL_BELOW);
   if (sm->left > 0.0f)
   {
      simple_quad(sm, p_disp, userdata, dims, -sm->left, 0.0f, sm->left, h,
            SIMPLE_COL_BELOW);
      simple_quad(sm, p_disp, userdata, dims, w, 0.0f,
            (float)VIDEO_SCALE_W(dims) - sm->left - w, h, SIMPLE_COL_BELOW);
   }

   /* A deeper or shallower page: the last frame's moves away, faded,
    * and this one comes in over it */
   {
      size_t depth     = simple_page_depth(menu_list);
      retro_time_t now = cpu_features_get_time_usec();
      if (     sm->rec_have && sm->slide_depth && depth
            && depth != sm->slide_depth && !sm->cycle_still
            && now - sm->last_frame < 250000)
      {
         simple_log("slide %u to %u", (unsigned)sm->slide_depth,
               (unsigned)depth);
         sm->slide_on    = true;
         sm->slide_dir   = depth > sm->slide_depth ? 1 : -1;
         sm->slide_start = now;
         sm->rec_out     = sm->rec_last;
         strlcpy(sm->crumb_old, sm->crumb_now, sizeof(sm->crumb_old));
      }
      sm->slide_depth = depth;
      sm->last_frame  = now;
      if (sm->slide_on)
      {
         sm->slide_t = (float)(now - sm->slide_start)
            / (SIMPLE_SLIDE_MS * 1000.0f);
         if (sm->slide_t >= 1.0f)
            sm->slide_on = false;
      }
   }
   rec_cur = 1 - (sm->slide_on ? sm->rec_out : sm->rec_last);
   sm->recs[rec_cur].n     = 0;
   sm->recs[rec_cur].str_n = 0;
   sm->recs[rec_cur].clip  = ground;
   if (sm->slide_on)
   {
      float t     = sm->slide_t;
      float e     = 1.0f - (1.0f - t) * (1.0f - t) * (1.0f - t);
      float d     = (float)sm->slide_dir;
      float clip  = sm->recs[sm->rec_out].clip;
      slide_in    = d * w * (1.0f - e);
      if (clip > 0.0f)
         gfx_display_scissor_begin(p_disp, userdata, dims, 0, (int)clip,
               VIDEO_SCALE_PACK(VIDEO_SCALE_W(dims), (int)(h - clip)));
      simple_replay(sm, p_disp, userdata, dims, &sm->recs[sm->rec_out],
            -d * w * SIMPLE_SLIDE_BEHIND * e, 1.0f - e);
      for (i = 0; i < SIMPLE_FONT_LAST; i++)
         font_flush(dims, &sm->fonts[i]);
      if (clip > 0.0f)
         simple_clip_end(p_disp, userdata, dims);
      /* The page coming in has its own ground */
      if (slide_in > 0.0f)
         simple_quad(sm, p_disp, userdata, dims, slide_in, ground,
               w - slide_in, box_b - ground, SIMPLE_COL_BG);
      else
         simple_quad(sm, p_disp, userdata, dims, 0.0f, ground,
               w + slide_in, box_b - ground, SIMPLE_COL_BG);
      sm->left += slide_in;
   }
   sm->rec = &sm->recs[rec_cur];

   if (sm->has_continue && list && list->size)
   {
      char before[32];
      size_t pick;
      before[0] = '\0';
      if (sm->paused)
         snprintf(before, sizeof(before), "%s: ",
               msg_hash_to_str(MENU_ENUM_LABEL_VALUE_SIMPLE_CONTINUE));
      pick = simple_band_pick(before, sm->paused ? sm->run_title
            : list->list[0].path);
      /* Art to one side has the page's grey beside it */
      if (!simple_art_on(sm) || simple_art_left(sm) < 1.0f)
         simple_band_back(sm, p_disp, userdata, dims,
               sm->m->band_h * sm->scale,
               simple_band[pick][0], simple_band[pick][1]);
      simple_art_draw(sm, p_disp, userdata, dims, simple_art_left(sm),
            sm->m->band_h * sm->scale - 2.0f);
      simple_band_fade(sm, p_disp, userdata, dims, sm->m->band_h * sm->scale);
   }

   /* No header hides rows scrolled up there: they end at its edge */
   if (ground > 0.0f)
      gfx_display_scissor_begin(p_disp, userdata, dims, 0, (int)ground,
            VIDEO_SCALE_PACK(VIDEO_SCALE_W(dims), (int)(h - ground)));
   if (list && list->size)
      simple_draw_rows(sm, p_disp, userdata, dims, list,
            menu_st->selection_ptr);
   for (i = 0; i < SIMPLE_FONT_LAST; i++)
      font_flush(dims, &sm->fonts[i]);
   if (ground > 0.0f)
      simple_clip_end(p_disp, userdata, dims);
   sm->rec      = NULL;
   sm->rec_last = rec_cur;
   sm->rec_have = true;
   if (sm->slide_on)
      sm->left -= slide_in;
   /* Beside a narrow box, what moved or reached out of it (a shelf's
    * last cover) is covered again */
   if (sm->left > 0.0f && (sm->slide_on || sm->games || sm->systems))
   {
      simple_quad(sm, p_disp, userdata, dims, -sm->left, 0.0f, sm->left,
            h, SIMPLE_COL_BELOW);
      simple_quad(sm, p_disp, userdata, dims, w, 0.0f,
            (float)VIDEO_SCALE_W(dims) - sm->left - w, h,
            SIMPLE_COL_BELOW);
   }

   /* As is the gamepad's area, which a cover or a row can reach past
    * the box's bottom */
   if (box_b < h)
      simple_quad(sm, p_disp, userdata, dims, 0.0f, box_b, w, h - box_b,
            SIMPLE_COL_BELOW);

   /* Rows scrolled out of view go under the header and the hints */
   if (!sm->is_home)
   {
      float view_t = simple_view_top(sm);
      float line   = sm->scale < 1.0f ? 1.0f : sm->scale;
      float x      = SIMPLE_GUTTER * sm->scale;
      float rows_b = simple_rows_bottom(sm, dims);
      if (sm->detail)
         simple_draw_detail_band(sm, p_disp, userdata, dims);
      else if (sm->playing)
         simple_draw_playing(sm, p_disp, userdata, dims);
      else
         simple_quad(sm, p_disp, userdata, dims, 0.0f, 0.0f, w, view_t,
               SIMPLE_COL_BG);
      /* Games' and Systems' titles stand on their own, with no lines */
      if (     !sm->games && !sm->systems && !sm->detail && !sm->playing
            && !sm->setup)
         simple_quad(sm, p_disp, userdata, dims, x,
               sm->m->list_top * sm->scale, w - 2.0f * x, line,
               SIMPLE_COL_LINE);
      if (     sm->desc_h > 0.0f && !sm->games && !sm->systems
            && !sm->detail && !sm->playing)
         simple_quad(sm, p_disp, userdata, dims, x, view_t, w - 2.0f * x, line,
               SIMPLE_COL_LINE);
      if (rows_b < box_b)
         simple_quad(sm, p_disp, userdata, dims, 0.0f, rows_b, w,
               box_b - rows_b, SIMPLE_COL_BG);
   }
   simple_draw_header(sm, dims);
   simple_draw_desc(sm, dims);
   if (sm->games || sm->systems)
      simple_draw_games_title(sm, dims);
   if (sm->gamepad)
      simple_draw_hints(sm, p_disp, userdata, dims);
   for (i = 0; i < SIMPLE_FONT_LAST; i++)
      font_flush(dims, &sm->fonts[i]);

   if (sm->kb_on)
   {
      int f;
      simple_draw_kb(sm, p_disp, userdata, dims);
      for (f = 0; f < SIMPLE_FONT_LAST; f++)
         font_flush(dims, &sm->fonts[f]);
   }

   if (sm->card_on)
   {
      int f;
      simple_draw_card(sm, p_disp, userdata, dims);
      for (f = 0; f < SIMPLE_FONT_LAST; f++)
         font_flush(dims, &sm->fonts[f]);
   }

   for (i = 0; i < SIMPLE_FONT_LAST; i++)
      font_driver_bind_block(sm->fonts[i].font, NULL);

   if (video_st->current_video && video_st->current_video->set_viewport)
      video_st->current_video->set_viewport(video_st->data, dims, false, true);
}

/* Left edge of the part of a row that changes its value */
static float simple_value_left(const simple_handle_t *sm)
{
   return sm->box_w * 0.6f;
}

/* Opens the list of the shelf at @row, and game @cover's page on that */
static int simple_open_cover(simple_handle_t *sm, size_t row,
      unsigned cover)
{
   int ret;
   size_t focus               = sm->cover_row;
   struct menu_state *menu_st = menu_state_get_ptr();
   menu_list_t *menu_list     = menu_st->entries.list;

   if (!menu_list)
      return 0;
   menu_st->selection_ptr = row;
   MENU_ENTRY_INITIALIZE(sm->hit_entry);
   menu_entry_get(&sm->hit_entry, 0, row, NULL, true);
   sm->pend_game   = cover;
   sm->pend_depth  = MENU_LIST_GET_STACK_SIZE(menu_list, 0) + 1;
   sm->pend_frames = 120;
   simple_log("cover %u of row %u", cover, (unsigned)row);
   /* The row itself opens the list; the focus is there to come back to */
   sm->cover_row   = (size_t)-1;
   ret             = simple_entry_action(sm, &sm->hit_entry, row,
         MENU_ACTION_SELECT);
   sm->cover_row   = focus;
   return ret;
}

static int simple_pointer_up(void *data,
      unsigned x, unsigned y, unsigned ptr,
      enum menu_input_pointer_gesture gesture,
      menu_file_list_cbs_t *cbs,
      menu_entry_t *entry, unsigned action)
{
   float st, x0, x1;
   rarch_setting_t *setting;
   simple_handle_t *sm        = (simple_handle_t*)data;
   struct menu_state *menu_st = menu_state_get_ptr();
   menu_list_t *menu_list     = menu_st->entries.list;
   file_list_t *list          = menu_list ? MENU_LIST_GET_SELECTION(menu_list, 0) : NULL;
   size_t size                = list ? list->size : 0;
   float s;
   float fx                   = (float)x;
   float fy                   = (float)y;

   if (!sm)
      return -1;
   s   = sm->scale;
   fx -= sm->left;
   simple_log("tap %u,%u gesture=%d ptr=%u", x, y, (int)gesture, ptr);
   if (     gesture != MENU_INPUT_GESTURE_TAP
         && gesture != MENU_INPUT_GESTURE_SHORT_PRESS)
      return 0;
   if (     fx < 0.0f || fx >= sm->box_w
         || fy >= simple_box_bottom(sm, sm->dims))
      return 0;

   /* The breadcrumb line is the back button */
   if (!sm->is_home && fy < simple_view_top(sm) - sm->desc_h)
      return simple_entry_action(sm, entry, menu_st->selection_ptr,
            MENU_ACTION_CANCEL);
   if (!sm->is_home && fy < simple_view_top(sm))
   {
      /* The game's name, over its picture, is Resume's too */
      if (!sm->playing || !size)
         return 0;
      menu_st->selection_ptr = 0;
      MENU_ENTRY_INITIALIZE(sm->hit_entry);
      menu_entry_get(&sm->hit_entry, 0, 0, NULL, true);
      return simple_entry_action(sm, &sm->hit_entry, 0,
            MENU_ACTION_SELECT);
   }

   /* The open number's slider row: - and + step, the track sets */
   if (     simple_slider_rect(sm, sm->dims, &st, &x0, &x1)
         && sm->open_idx < size
         && fy >= st && fy < st + sm->m->list_row * s)
   {
      setting = simple_row_setting(list, sm->open_idx);
      if (fx < x0 - 12.0f * s)
         menu_action_handle_setting(setting, list->list[sm->open_idx].type,
               MENU_ACTION_LEFT, false);
      else if (fx > x1 + 12.0f * s)
         menu_action_handle_setting(setting, list->list[sm->open_idx].type,
               MENU_ACTION_RIGHT, false);
      else
         simple_number_set(setting, list->list[sm->open_idx].type,
               (fx - x0) / (x1 - x0));
      return 0;
   }

   /* A cover opens its shelf's list, and its game's page on that */
   if (ptr >= size && sm->games && menu_list)
   {
      size_t row;
      unsigned cover;
      if (!simple_cover_at(sm, fx, fy, &row, &cover))
         return 0;
      return simple_open_cover(sm, row, cover);
   }
   if (ptr >= size)
      return 0;
   /* A tap on a shelf's header is not for its covers */
   sm->cover_row = (size_t)-1;

   menu_st->selection_ptr = ptr;
   MENU_ENTRY_INITIALIZE(sm->hit_entry);
   sm->hit_entry.flags |= MENU_ENTRY_FLAG_RICH_LABEL_ENABLED
                       | MENU_ENTRY_FLAG_VALUE_ENABLED;
   menu_entry_get(&sm->hit_entry, 0, ptr, NULL, true);
   setting = sm->is_home ? NULL : simple_row_setting(list, ptr);

   /* A number's row opens and closes its slider */
   if (simple_is_number(setting, sm->hit_entry.value))
   {
      sm->open_idx = (sm->open_idx == ptr) ? (size_t)-1 : ptr;
      return 0;
   }

   /* An on/off row or a choice: the right side changes it, or opens the
    * list of a long one; the word opens its options */
   if (setting && setting->type == ST_BOOL)
   {
      if (     fx >= simple_value_left(sm)
            || menu_setting_find_enum(setting->enum_idx) != setting)
         return simple_entry_action(sm, &sm->hit_entry, ptr,
               MENU_ACTION_SELECT);
      simple_keep_options(sm, ptr);
      return generic_action_ok_displaylist_push(sm->opt_path, NULL, NULL,
            0, ptr, 0, ACTION_OK_DL_DROPDOWN_BOX_LIST);
   }
   if (simple_is_choice(setting, sm->hit_entry.value) && sm->hit_entry.value[0])
   {
      char note[NAME_MAX_LENGTH];
      float lc, rc, vr;
      unsigned options = simple_options(setting);
      if (options)
         return simple_entry_action(sm, &sm->hit_entry, ptr,
               (options <= SIMPLE_OPTIONS_STEP
                && fx >= simple_value_left(sm))
               ? MENU_ACTION_RIGHT : MENU_ACTION_SELECT);
      simple_upper(note, sm->hit_entry.value, sizeof(note));
      simple_arrows(sm, sm->dims, simple_note_width(sm, note),
            &lc, &rc, &vr);
      if (fx >= rc - 24.0f * s)
         return simple_entry_action(sm, &sm->hit_entry, ptr,
               MENU_ACTION_RIGHT);
      if (fx >= lc - 24.0f * s && fx <= lc + 24.0f * s)
         return simple_entry_action(sm, &sm->hit_entry, ptr,
               MENU_ACTION_LEFT);
      return 0;
   }
   return simple_entry_action(sm, &sm->hit_entry, ptr,
         MENU_ACTION_SELECT);
}

static void simple_navigation_clear(void *data, bool pending_push)
{
   simple_handle_t *sm = (simple_handle_t*)data;
   if (sm)
   {
      sm->first     = 0;
      sm->last_list = NULL;
      sm->open_idx  = (size_t)-1;
   }
}

static int simple_list_bind_init(menu_file_list_cbs_t *cbs,
      const char *path, const char *label, unsigned type, size_t idx)
{
   return 0;
}

menu_ctx_driver_t menu_ctx_simple = {
   NULL,                         /* set_texture */
   simple_render_messagebox,
   simple_render,
   simple_frame,
   simple_init,
   simple_free,
   simple_context_reset,
   simple_context_destroy,
   NULL,                         /* populate_entries */
   simple_toggle,
   simple_navigation_clear,
   NULL,                         /* navigation_decrement */
   NULL,                         /* navigation_increment */
   NULL,                         /* navigation_set */
   NULL,                         /* navigation_set_last */
   NULL,                         /* navigation_descend_alphabet */
   NULL,                         /* navigation_ascend_alphabet */
   NULL,                         /* lists_init */
   NULL,                         /* list_insert */
   NULL,                         /* list_prepend */
   NULL,                         /* list_delete */
   NULL,                         /* list_clear */
   NULL,                         /* list_cache */
   NULL,                         /* list_push */
   NULL,                         /* list_get_selection */
   NULL,                         /* list_get_size */
   NULL,                         /* list_get_entry */
   NULL,                         /* list_set_selection */
   simple_list_bind_init,
   NULL,                         /* load_image */
   "simple",
   NULL,                         /* environ */
   NULL,                         /* update_thumbnail_path */
   NULL,                         /* update_thumbnail_image */
   NULL,                         /* refresh_thumbnail_image */
   NULL,                         /* set_thumbnail_content */
   gfx_display_osk_ptr_at_pos,
   NULL,                         /* osk_pointer_over_textbox */
   NULL,                         /* update_savestate_thumbnail_path */
   NULL,                         /* update_savestate_thumbnail_image */
   NULL,                         /* pointer_down */
   simple_pointer_up,
   simple_entry_action,
   NULL                          /* wheel_scroll */
};
