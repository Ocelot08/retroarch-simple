/* Draws the pictures images.txt lists as the app draws the buttons
 * (input_overlay_draw.c), for loaders that show pictures instead.
 * Built and run by make_images.py, to which it writes, for each, a line
 * of its name and size and then its ARGB pixels. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "input/input_overlay_draw.h"
#include "gfx/font_driver.h"

/* A font renderer over stb's rasterizer: ASCII, one glyph to a cell */
static void *face;
static struct font_atlas atlas;
static struct font_glyph glyphs[128];

static struct font_atlas *font_atlas_get(void *data) { return &atlas; }
static void font_free(void *data) { }
static const struct font_glyph *font_glyph_get(void *data, uint32_t code)
{
   return (code >= 32 && code < 127) ? &glyphs[code] : NULL;
}

static font_renderer_driver_t font_drv;

int font_renderer_create_default(const font_renderer_driver_t **drv,
      void **handle, const char *font_path, unsigned font_size,
      enum font_atlas_format format)
{
   static uint8_t data[4 << 20];
   unsigned c, cell, w, h;
   size_t len;
   FILE *f = fopen(font_path, "rb");
   if (!f)
      return 0;
   len = fread(data, 1, sizeof(data), f);
   fclose(f);
   if (!(face = stb_font_rasterizer.init(data, len, 0, (float)font_size)))
      return 0;
   cell         = stb_font_rasterizer.cell_dims(face);
   w            = VIDEO_SCALE_W(cell);
   h            = VIDEO_SCALE_H(cell);
   atlas.width  = w;
   atlas.height = h * 128;
   atlas.buffer = (uint8_t*)calloc(w * h, 128);
   for (c = 32; c < 127; c++)
   {
      stb_font_rasterizer.render_glyph(face, c,
            stb_font_rasterizer.glyph_index(face, c),
            atlas.buffer + c * w * h, w, cell, FONT_ATLAS_FORMAT_A8,
            &glyphs[c]);
      glyphs[c].atlas_pos = VIDEO_SCALE_PACK(0, c * h);
   }
   font_drv.get_atlas = font_atlas_get;
   font_drv.get_glyph = font_glyph_get;
   font_drv.free      = font_free;
   *drv               = &font_drv;
   *handle            = &atlas;
   return 1;
}

/* @argv: the font and images.txt */
int main(int argc, char **argv)
{
   char line[128], name[64], shape[16], label[16];
   overlay_draw_font_t *font;
   FILE *list;

   if (     argc < 3
         || !(font = input_overlay_draw_font_new(argv[1]))
         || !(list = fopen(argv[2], "r")))
      return 1;
   while (fgets(line, sizeof(line), list))
   {
      struct texture_image img;
      overlay_draw_t draw;
      if (sscanf(line, "%63s %15s %15s", name, shape, label) != 3)
         continue;
      memset(&img, 0, sizeof(img));
      if (!input_overlay_draw_classify("a", false, false, shape, label, &draw))
         return 1;
      draw.width  = draw.pack_width  = strcmp(shape, "rect") ? 128 : 112;
      draw.height = draw.pack_height = strcmp(shape, "rect") ? 128 : 96;
      draw.stroke = -1.0f;
      draw.fill   = 1.0f;
      if (!input_overlay_draw_render(&img, &draw, font))
         return 1;
      printf("%s %u %u\n", name, img.width, img.height);
      fwrite(img.pixels, 4, img.width * img.height, stdout);
      free(img.pixels);
   }
   fclose(list);
   input_overlay_draw_font_free(font);
   return 0;
}
