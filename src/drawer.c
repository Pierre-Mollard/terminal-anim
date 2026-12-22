#include "escape-sequences.h"
#include "terminal-anim-internal.h"
#include "terminal-anim.h"

#include <math.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

void tau_clear(tau_ctx *ctx) {
  if (!ctx)
    return;

  for (size_t i = 0; i < ctx->nb_cells; i++) {
    ctx->back_buffer[i].symbol = ' ';
    ctx->back_buffer[i].style.fg.r = 255;
    ctx->back_buffer[i].style.fg.g = 255;
    ctx->back_buffer[i].style.fg.b = 255;
    ctx->back_buffer[i].style.has_fg = false;
    ctx->back_buffer[i].style.bg.r = 0;
    ctx->back_buffer[i].style.bg.g = 0;
    ctx->back_buffer[i].style.bg.b = 0;
    ctx->back_buffer[i].style.has_bg = false;
    ctx->back_buffer[i].style.attrs = 0;
  }
}

void tau_put_char(tau_ctx *ctx, uint32_t symbol, int x, int y,
                  tau_style style) {
  if (!ctx)
    return;
  if (x < 0 || y < 0)
    return;
  if (x >= (int)ctx->nb_cols || y >= (int)ctx->nb_rows)
    return;

  size_t pos = (size_t)y * ctx->nb_cols + (size_t)x;
  ctx->back_buffer[pos].symbol = symbol;
  ctx->back_buffer[pos].style = style;
}

void tau_put_filled_rectangle(tau_ctx *ctx, int x, int y, int width, int height,
                              uint32_t symbol, tau_style style) {
  if (!ctx)
    return;

  int screen_width, screen_height;
  screen_height = ctx->nb_rows;
  screen_width = ctx->nb_cols;

  if (x >= screen_width || y >= screen_height)
    return;
  int start_x = (x < 0) ? 0 : x;
  int start_y = (y < 0) ? 0 : y;

  if (width <= 0 || height <= 0)
    return;

  // compare with the space left: start + size could overflow
  int end_x =
      (width > screen_width - start_x) ? screen_width : start_x + width;
  int end_y =
      (height > screen_height - start_y) ? screen_height : start_y + height;

  for (int i = start_x; i < end_x; i++) {
    for (int j = start_y; j < end_y; j++) {
      tau_put_char(ctx, symbol, i, j, style);
    }
  }
}

void tau_put_rectangle(tau_ctx *ctx, int x, int y, int width, int height,
                       uint32_t symbol, tau_style style) {
  if (!ctx)
    return;

  int screen_width, screen_height;
  screen_height = ctx->nb_rows;
  screen_width = ctx->nb_cols;

  if (x >= screen_width || y >= screen_height)
    return;
  int start_x = (x < 0) ? 0 : x;
  int start_y = (y < 0) ? 0 : y;

  if (width <= 0 || height <= 0)
    return;

  // compare with the space left: start + size could overflow
  int end_x =
      (width > screen_width - start_x) ? screen_width : start_x + width;
  int end_y =
      (height > screen_height - start_y) ? screen_height : start_y + height;

  for (int i = start_x; i < end_x; i++) {
    for (int j = start_y; j < end_y; j++) {
      if (i == start_x || i == end_x - 1 || j == start_y || j == end_y - 1) {
        tau_put_char(ctx, symbol, i, j, style);
      }
    }
  }
}

static void plot_ellipse_4(tau_ctx *ctx, int cx, int cy, int x, int y,
                           uint32_t symbol, tau_style style) {
  tau_put_char(ctx, symbol, cx + x, cy + y, style);
  tau_put_char(ctx, symbol, cx - x, cy + y, style);
  tau_put_char(ctx, symbol, cx + x, cy - y, style);
  tau_put_char(ctx, symbol, cx - x, cy - y, style);
}

static void fill_ellipse_4(tau_ctx *ctx, int cx, int cy, int x, int y,
                           uint32_t symbol, tau_style style) {
  tau_put_hline(ctx, cy + y, cx - x, cx + x, symbol, style);
  tau_put_hline(ctx, cy - y, cx - x, cx + x, symbol, style);
}

void tau_put_ellipse(tau_ctx *ctx, int cx, int cy, int rx, int ry,
                     uint32_t symbol, tau_style style) {
  if (!ctx || rx < 0 || ry < 0)
    return;

  long long rx2 = (long long)rx * rx;
  long long ry2 = (long long)ry * ry;
  long long two_rx2 = 2 * rx2;
  long long two_ry2 = 2 * ry2;

  long long x = 0;
  long long y = ry;

  long long px = 0;
  long long py = two_rx2 * y;

  long long p1 = ry2 - rx2 * ry + rx2 / 4;

  while (px < py) {
    plot_ellipse_4(ctx, cx, cy, (int)x, (int)y, symbol, style);

    x++;
    px += two_ry2;

    if (p1 < 0) {
      p1 += ry2 + px;
    } else {
      y--;
      py -= two_rx2;
      p1 += ry2 + px - py;
    }
  }

  double p2 = (double)ry2 * (x + 0.5) * (x + 0.5) +
              (double)rx2 * (y - 1) * (y - 1) - (double)rx2 * ry2;

  while (y >= 0) {
    plot_ellipse_4(ctx, cx, cy, (int)x, (int)y, symbol, style);

    y--;
    py -= two_rx2;

    if (p2 > 0) {
      p2 += rx2 - py;
    } else {
      x++;
      px += two_ry2;
      p2 += rx2 - py + px;
    }
  }
}

void tau_put_filled_ellipse(tau_ctx *ctx, int cx, int cy, int rx, int ry,
                            uint32_t symbol, tau_style style) {
  if (!ctx || rx < 0 || ry < 0)
    return;

  long long rx2 = (long long)rx * rx;
  long long ry2 = (long long)ry * ry;
  long long two_rx2 = 2 * rx2;
  long long two_ry2 = 2 * ry2;

  long long x = 0;
  long long y = ry;

  long long px = 0;
  long long py = two_rx2 * y;

  long long p1 = ry2 - rx2 * ry + rx2 / 4;

  while (px < py) {
    fill_ellipse_4(ctx, cx, cy, (int)x, (int)y, symbol, style);

    x++;
    px += two_ry2;

    if (p1 < 0) {
      p1 += ry2 + px;
    } else {
      y--;
      py -= two_rx2;
      p1 += ry2 + px - py;
    }
  }

  double p2 = (double)ry2 * (x + 0.5) * (x + 0.5) +
              (double)rx2 * (y - 1) * (y - 1) - (double)rx2 * ry2;

  while (y >= 0) {
    fill_ellipse_4(ctx, cx, cy, (int)x, (int)y, symbol, style);

    y--;
    py -= two_rx2;

    if (p2 > 0) {
      p2 += rx2 - py;
    } else {
      x++;
      px += two_ry2;
      p2 += rx2 - py + px;
    }
  }
}

void tau_put_circle(tau_ctx *ctx, int c_x, int c_y, int radius, uint32_t symbol,
                    tau_style style) {
  if (!ctx)
    return;

  tau_put_ellipse(ctx, c_x, c_y, 2 * radius, radius, symbol, style);
}

void tau_put_filled_circle(tau_ctx *ctx, int c_x, int c_y, int radius,
                           uint32_t symbol, tau_style style) {
  if (!ctx)
    return;

  tau_put_filled_ellipse(ctx, c_x, c_y, (int)((TERM_ASPECT_RATIO)*radius),
                         radius, symbol, style);
}

void tau_put_triangle(tau_ctx *ctx, int x0, int y0, int x1, int y1, int x2,
                      int y2, u_int32_t symbol, tau_style style) {
  if (!ctx)
    return;

  tau_put_line_aspect(ctx, x0, y0, x1, y1, symbol, style);
  tau_put_line_aspect(ctx, x0, y0, x2, y2, symbol, style);
  tau_put_line_aspect(ctx, x1, y1, x2, y2, symbol, style);
}

static void fill_flat_bottom_triangle(tau_ctx *ctx, int x0, int y0, int x1,
                                      int y1, int x2, int y2, uint32_t symbol,
                                      tau_style style) {
  double invslope1 = (double)(x1 - x0) / (double)(y1 - y0);
  double invslope2 = (double)(x2 - x0) / (double)(y2 - y0);

  double curx1 = x0;
  double curx2 = x0;

  for (int y = y0; y <= y1; y++) {
    tau_put_hline(ctx, y, (int)curx1, (int)curx2, symbol, style);
    curx1 += invslope1;
    curx2 += invslope2;
  }
}

static void fill_flat_top_triangle(tau_ctx *ctx, int x0, int y0, int x1, int y1,
                                   int x2, int y2, uint32_t symbol,
                                   tau_style style) {
  double invslope1 = (double)(x2 - x0) / (double)(y2 - y0);
  double invslope2 = (double)(x2 - x1) / (double)(y2 - y1);

  double curx1 = x2;
  double curx2 = x2;

  for (int y = y2; y >= y0; y--) {
    tau_put_hline(ctx, y, (int)curx1, (int)curx2, symbol, style);
    curx1 -= invslope1;
    curx2 -= invslope2;
  }
}

void tau_put_filled_triangle(tau_ctx *ctx, int x0, int y0, int x1, int y1,
                             int x2, int y2, u_int32_t symbol,
                             tau_style style) {
  if (!ctx)
    return;

  // sorted coords by y
  int sx0, sx1, sx2, sy0, sy1, sy2;
  sx0 = x0;
  sy0 = y0;
  sx1 = x1;
  sy1 = y1;
  sx2 = x2;
  sy2 = y2;

  if (sy0 > sy1) {
    int tmp = sy0;
    sy0 = sy1;
    sy1 = tmp;
    tmp = sx0;
    sx0 = sx1;
    sx1 = tmp;
  }
  if (sy1 > sy2) {
    int tmp = sy1;
    sy1 = sy2;
    sy2 = tmp;
    tmp = sx1;
    sx1 = sx2;
    sx2 = tmp;
  }

  if (sy0 > sy1) {
    int tmp = sy0;
    sy0 = sy1;
    sy1 = tmp;
    tmp = sx0;
    sx0 = sx1;
    sx1 = tmp;
  }

  if (sy1 == sy2) {
    fill_flat_bottom_triangle(ctx, sx0, sy0, sx1, sy1, sx2, sy2, symbol, style);
  } else if (sy0 == sy1) {
    fill_flat_top_triangle(ctx, sx0, sy0, sx1, sy1, sx2, sy2, symbol, style);
  } else {
    int sx3 =
        sx0 + (int)((double)(sy1 - sy0) / (double)(sy2 - sy0) * (sx2 - sx0));
    int sy3 = sy1;

    fill_flat_bottom_triangle(ctx, sx0, sy0, sx1, sy1, sx3, sy3, symbol, style);
    fill_flat_top_triangle(ctx, sx1, sy1, sx3, sy3, sx2, sy2, symbol, style);
  }
}

void tau_put_str(tau_ctx *ctx, char *str, size_t size, int x, int y,
                 tau_style style) {
  if (!ctx || !str)
    return;

  int screen_width = (int)ctx->nb_cols;
  int screen_height = (int)ctx->nb_rows;

  if (y < 0 || y >= screen_height)
    return;

  if (x >= screen_width)
    return;

  int start_x = (x < 0) ? 0 : x;
  if (x < 0)
    start_x = 0;

  for (size_t i = 0; i < size; i++) {
    if (start_x + (int)i >= screen_width)
      break;
    if (str[i] == '\0')
      break;
    size_t pos = (ctx->nb_cols * (size_t)y) + (size_t)start_x + i;
    ctx->back_buffer[pos].style = style;
    ctx->back_buffer[pos].symbol = str[i];
  }
}

void tau_fill(tau_ctx *ctx, uint32_t symbol, tau_style style) {
  if (!ctx)
    return;

  for (size_t i = 0; i < ctx->nb_cells; i++) {
    ctx->back_buffer[i].symbol = symbol;
    ctx->back_buffer[i].style = style;
  }
}

// Attributes of a group share the same "off" sequence: turning off one of them
// also turns off the others
static const struct {
  uint32_t attrs;
  const char *off;
} attr_groups[] = {
    {TAU_ATTR_BOLD | TAU_ATTR_FAINT, SGR_BOLD_OFF},
    {TAU_ATTR_ITALIC, SGR_ITALIC_OFF},
    {TAU_ATTR_UNDERLINE | TAU_ATTR_DOUBLE_UNDERLINE, SGR_UNDERLINE_OFF},
    {TAU_ATTR_BLINK_S | TAU_ATTR_BLINK_F, SGR_BLINK_OFF},
    {TAU_ATTR_REVERSE, SGR_REVERSE_OFF},
    {TAU_ATTR_CONCEAL, SGR_CONCEAL_OFF},
    {TAU_ATTR_STRIKE, SGR_STRIKE_OFF},
    {TAU_ATTR_FRAME | TAU_ATTR_ENCIRCLE, SGR_FRAME_OFF},
    {TAU_ATTR_OVERLINE, SGR_OVERLINE_OFF},
};

static const struct {
  uint32_t attr;
  const char *on;
} attr_sequences[] = {
    {TAU_ATTR_BOLD, SGR_BOLD},
    {TAU_ATTR_FAINT, SGR_FAINT},
    {TAU_ATTR_ITALIC, SGR_ITALIC},
    {TAU_ATTR_UNDERLINE, SGR_UNDERLINE},
    {TAU_ATTR_BLINK_S, SGR_BLINK_SLOW},
    {TAU_ATTR_BLINK_F, SGR_BLINK_RAPID},
    {TAU_ATTR_REVERSE, SGR_REVERSE},
    {TAU_ATTR_CONCEAL, SGR_CONCEAL},
    {TAU_ATTR_STRIKE, SGR_STRIKE},
    {TAU_ATTR_DOUBLE_UNDERLINE, SGR_DOUBLE_UNDERLINE},
    {TAU_ATTR_FRAME, SGR_FRAME},
    {TAU_ATTR_ENCIRCLE, SGR_ENCIRCLE},
    {TAU_ATTR_OVERLINE, SGR_OVERLINE},
};

// old must be the style really active in the terminal
void write_style_in_buffer(tau_writer *cursor, tau_style old, tau_style new) {

  // font styles
  uint32_t changed_attrs = new.attrs ^ old.attrs;
  uint32_t attrs_to_enable = 0;
  for (size_t i = 0; i < sizeof(attr_groups) / sizeof(attr_groups[0]); i++) {
    uint32_t group = attr_groups[i].attrs;
    if (!(changed_attrs & group))
      continue;

    // restart the group from nothing, then enable all that is wanted in it
    if (old.attrs & group)
      write_in_buffer(cursor, attr_groups[i].off);
    attrs_to_enable |= new.attrs & group;
  }
  for (size_t i = 0; i < sizeof(attr_sequences) / sizeof(attr_sequences[0]);
       i++) {
    if (attrs_to_enable & attr_sequences[i].attr)
      write_in_buffer(cursor, attr_sequences[i].on);
  }

  // colors
  if (new.has_bg && new.has_fg) {
    write_in_buffer_colors(cursor, new.fg, new.bg);
  } else if (new.has_bg && !new.has_fg) {
    write_in_buffer_bg_color(cursor, new.bg);
    write_in_buffer(cursor, SGR_RESET_FG);
  } else if (new.has_fg && !new.has_bg) {
    write_in_buffer_fg_color(cursor, new.fg);
    write_in_buffer(cursor, SGR_RESET_BG);
  } else {
    write_in_buffer(cursor, SGR_RESET_COLORS);
  }
}

static bool colors_differ(tau_rgb a, tau_rgb b) {
  return a.r != b.r || a.g != b.g || a.b != b.b;
}

// true only if it is visible: a color that is not enabled does not count
int styles_differ(struct tau_style a, struct tau_style b) {
  return a.attrs != b.attrs || a.has_fg != b.has_fg || a.has_bg != b.has_bg ||
         (a.has_fg && colors_differ(a.fg, b.fg)) ||
         (a.has_bg && colors_differ(a.bg, b.bg));
}

int cells_differ(struct tau_cell a, struct tau_cell b) {
  return a.symbol != b.symbol || styles_differ(a.style, b.style);
}

// utf is 1 to 4 bytes, convert it from unicode (32bits)
size_t utf8_encode(uint32_t symbol, char out[4]) {
  // control characters ('\r', ESC...) would move the cursor or change the
  // terminal instead of filling a cell
  if (symbol < 0x20 || (symbol >= 0x7F && symbol < 0xA0))
    symbol = ' ';

  if (symbol <= 0x7F) {
    // on 1 byte utf is compatible with ascii
    out[0] = (char)symbol;
    return 1;
  } else if (symbol <= 0x7FF) {
    // next, utf8 contains 6 bits payload per bytes
    out[0] = (char)(0xC0 | (symbol >> 6));
    out[1] = (char)(0x80 | (symbol & 0x3F));
    return 2;
  } else if (symbol <= 0xFFFF) {
    out[0] = (char)(0xE0 | (symbol >> 12));
    out[1] = (char)(0x80 | ((symbol >> 6) & 0x3F));
    out[2] = (char)(0x80 | (symbol & 0x3F));
    return 3;
  } else {
    out[0] = (char)(0xF0 | (symbol >> 18));
    out[1] = (char)(0x80 | ((symbol >> 12) & 0x3F));
    out[2] = (char)(0x80 | ((symbol >> 6) & 0x3F));
    out[3] = (char)(0x80 | (symbol & 0x3F));
    return 4;
  }
}

void tau_draw_full(tau_ctx *ctx) {
  if (!ctx || !ctx->back_buffer || !ctx->output_buffer)
    return;

  // before drawing: if it is set again meanwhile, next draw will handle it
  tau_g_redraw_needed = 0;

  tau_writer cursor = {.start = ctx->output_buffer,
                       .capacity = ctx->output_capacity};

  // start sync to reduce flickering
  write_in_buffer(&cursor, SYNC_BEGIN);
  // HOME cursor and clear
  write_in_buffer(&cursor, CURSOR_HOME);

  // start from a known style: cached_style is always the one in the terminal
  write_in_buffer(&cursor, SGR_RESET);
  tau_style cached_style = TAU_STYLE_DEFAULT;

  // COPY back buffer to output
  for (size_t y = 0; y < ctx->nb_rows; y++) {
    for (size_t x = 0; x < ctx->nb_cols; x++) {
      size_t i = y * ctx->nb_cols + x;
      struct tau_cell cell = ctx->back_buffer[i];

      if (styles_differ(cell.style, cached_style)) {
        write_style_in_buffer(&cursor, cached_style, cell.style);
        cached_style = cell.style;
      }

      char utf8[4];
      size_t symbol_len = utf8_encode(cell.symbol, utf8);
      write_in_buffer_bytes(&cursor, utf8, symbol_len);
    }

    if (y + 1 < ctx->nb_rows) {
      write_in_buffer(&cursor, "\r\n");
    }
  }

  // end sync
  write_in_buffer(&cursor, SYNC_END);

  // DRAWS once ouput
  size_t len = cursor.len;
  ctx->is_front_valid = write_all(ctx->output_buffer, len) == 0;

  // UPDATES front buffer to be what is on screen
  memcpy(ctx->front_buffer, ctx->back_buffer,
         ctx->nb_cells * sizeof(*ctx->front_buffer));
}

// draws the difference between back buffer (what is new from the user)
// and front buffer (believed to be on screen)
// NOTE: current algo redraws in-between first and last diff in each row
void tau_draw_diff(tau_ctx *ctx) {
  if (!ctx || !ctx->front_buffer || !ctx->back_buffer || !ctx->output_buffer)
    return;

  // a difference has no meaning if we don't know what is on screen
  if (!ctx->is_front_valid || tau_g_redraw_needed) {
    tau_draw_full(ctx);
    return;
  }

  tau_writer cursor = {.start = ctx->output_buffer,
                       .capacity = ctx->output_capacity};

  // start sync to reduce flickering
  write_in_buffer(&cursor, SYNC_BEGIN);

  // start from a known style: cached_style is always the one in the terminal
  // NOTE: moving the cursor keeps the style, so it stays valid between rows
  write_in_buffer(&cursor, SGR_RESET);
  tau_style cached_style = TAU_STYLE_DEFAULT;

  for (size_t row = 0; row < ctx->nb_rows; row++) {
    int diff_in_line = 0;
    size_t first_index = 0;
    size_t last_index = 0;
    int first_diff_x = 0;

    for (size_t col = 0; col < ctx->nb_cols; col++) {
      size_t i = row * ctx->nb_cols + col;

      if (cells_differ(ctx->back_buffer[i], ctx->front_buffer[i])) {
        // first diff in line, get the x value
        if (!diff_in_line) {
          diff_in_line = 1;
          first_diff_x = col;
          first_index = i;
        }
        // last diff in line is always the latest
        last_index = i;
      }
    }

    if (diff_in_line) {
      write_in_buffer_move(&cursor, row + 1, first_diff_x + 1);

      for (size_t i = first_index; i <= last_index; i++) {
        struct tau_cell cell = ctx->back_buffer[i];

        if (styles_differ(cell.style, cached_style)) {
          write_style_in_buffer(&cursor, cached_style, cell.style);
          cached_style = cell.style;
        }

        char utf8[4];
        size_t symbol_len = utf8_encode(cell.symbol, utf8);
        write_in_buffer_bytes(&cursor, utf8, symbol_len);
      }

      // UPDATES front buffer to be what is on screen (with only the part that
      // changed)
      memcpy(&ctx->front_buffer[first_index], &ctx->back_buffer[first_index],
             (last_index - first_index + 1) * sizeof(*ctx->back_buffer));
    }
  }

  // end sync
  write_in_buffer(&cursor, SYNC_END);

  // DRAWS differences found
  size_t len = cursor.len;
  ctx->is_front_valid = write_all(ctx->output_buffer, len) == 0;
}

void tau_put_line(tau_ctx *ctx, int x0, int y0, int x1, int y1, uint32_t symbol,
                  tau_style style) {
  if (!ctx)
    return;

  int dx = abs(x1 - x0);
  int dy = -abs(y1 - y0);
  int sx = x0 < x1 ? 1 : -1;
  int sy = y0 < y1 ? 1 : -1;
  int err = dx + dy;

  while (1) {
    tau_put_char(ctx, symbol, x0, y0, style);

    if (x0 == x1 && y0 == y1)
      break;

    int e2 = 2 * err;
    if (e2 >= dy) {
      err += dy;
      x0 += sx;
    }

    if (e2 <= dx) {
      err += dx;
      y0 += sy;
    }
  }
}
void tau_put_vline(tau_ctx *ctx, int x, int y0, int y1, uint32_t symbol,
                   tau_style style) {
  if (!ctx)
    return;

  if (x < 0 || x >= (int)ctx->nb_cols)
    return;

  if (y0 > y1) {
    int temp = y0;
    y0 = y1;
    y1 = temp;
  }

  if (y0 < 0)
    y0 = 0;

  if (y1 >= (int)ctx->nb_rows)
    y1 = (int)ctx->nb_rows - 1;

  for (int i = y0; i <= y1; i++) {
    tau_put_char(ctx, symbol, x, i, style);
  }
}

void tau_put_hline(tau_ctx *ctx, int y, int x0, int x1, uint32_t symbol,
                   tau_style style) {
  if (!ctx)
    return;

  if (y < 0 || y >= (int)ctx->nb_rows)
    return;

  if (x0 > x1) {
    int temp = x0;
    x0 = x1;
    x1 = temp;
  }

  if (x0 < 0)
    x0 = 0;

  if (x1 >= (int)ctx->nb_cols)
    x1 = (int)ctx->nb_cols - 1;

  for (int i = x0; i <= x1; i++) {
    tau_put_char(ctx, symbol, i, y, style);
  }
}

void tau_put_line_aspect(tau_ctx *ctx, int x0, int y0, int x1, int y1,
                         uint32_t symbol, tau_style style) {
  double aspect = 2.0; // cell height / cell width

  double px0 = x0;
  double py0 = y0 * aspect;
  double px1 = x1;
  double py1 = y1 * aspect;

  double dx = px1 - px0;
  double dy = py1 - py0;

  int steps = (int)(fabs(dx) > fabs(dy) ? fabs(dx) : fabs(dy));
  if (steps == 0) {
    tau_put_char(ctx, symbol, x0, y0, style);
    return;
  }

  for (int i = 0; i <= steps; i++) {
    double t = (double)i / (double)steps;

    double px = px0 + t * dx;
    double py = py0 + t * dy;

    int gx = (int)lround(px);
    int gy = (int)lround(py / aspect);

    tau_put_char(ctx, symbol, gx, gy, style);
  }
}
