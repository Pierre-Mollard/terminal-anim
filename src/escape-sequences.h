#ifndef TERMINAL_ANIM_LIB_H
#define TERMINAL_ANIM_LIB_H

#include "terminal-anim.h"
#include <errno.h>
#include <poll.h>
#include <stdarg.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#define MAX_BUFFER_WIDTH 100000

// The 'escape' of espace sequence, 04/08 octal since /e is not standard
#define ESC_CHAR '\033'
#define ESC_SEP_CHAR '['
#define ESC "\033"
#define ESC_SEP "["
#define CSI ESC ESC_SEP

// Note: _F means formatted
#define CURSOR_CMD "H"
#define CURSOR_HOME CSI CURSOR_CMD
#define CURSOR_TO_F CSI "%d;%d" CURSOR_CMD

#define CLEAR_SCREEN CSI "2J"
#define CLEAR_ALL CLEAR_SCREEN CURSOR_HOME

#define SYNC_BEGIN CSI "?2026h"
#define SYNC_END CSI "?2026l"

// Colors
// Note: _RGB means formatted
#define SGR_FG_RGB CSI "38;2;%d;%d;%dm"
#define SGR_BG_RGB CSI "48;2;%d;%d;%dm"
#define SGR_FG_BG_RGB CSI "38;2;%d;%d;%d;48;2;%d;%d;%dm"

#define SGR_RESET_COLORS CSI "39;49m"
#define SGR_RESET_FG CSI "39m"
#define SGR_RESET_BG CSI "49m"

// Styles
#define SGR_RESET CSI "0m"

#define SGR_BOLD CSI "1m"
#define SGR_FAINT CSI "2m"
#define SGR_ITALIC CSI "3m"
#define SGR_UNDERLINE CSI "4m"
#define SGR_BLINK_SLOW CSI "5m"
#define SGR_BLINK_RAPID CSI "6m"
#define SGR_REVERSE CSI "7m"
#define SGR_CONCEAL CSI "8m"
#define SGR_STRIKE CSI "9m"

#define SGR_BOLD_OFF CSI "22m"
#define SGR_FAINT_OFF CSI "22m"
#define SGR_ITALIC_OFF CSI "23m"
#define SGR_UNDERLINE_OFF CSI "24m"
#define SGR_BLINK_OFF CSI "25m"
#define SGR_REVERSE_OFF CSI "27m"
#define SGR_CONCEAL_OFF CSI "28m"
#define SGR_STRIKE_OFF CSI "29m"

// Less supported styles
#define SGR_DOUBLE_UNDERLINE CSI "21m"
#define SGR_FRAME CSI "51m"
#define SGR_ENCIRCLE CSI "52m"
#define SGR_OVERLINE CSI "53m"

#define SGR_DOUBLE_UNDERLINE_OFF CSI "24m"
#define SGR_FRAME_OFF CSI "54m"
#define SGR_ENCIRCLE_OFF CSI "54m"
#define SGR_OVERLINE_OFF CSI "55m"

// Not in the ECMA spec, Xterm control sequences
#define HIDE_CURSOR CSI "?25l"
#define SHOW_CURSOR CSI "?25h"
#define ALTERNATIVE_BUFFER_ON CSI "?1049h"
#define ALTERNATIVE_BUFFER_OFF CSI "?1049l"
#define INPUT_TRACKING_ON CSI "?1000h"
#define INPUT_TRACKING_OFF CSI "?1000l"
#define INPUT_ALL_MOTION_ON CSI "?1003h"
#define INPUT_ALL_MOTION_OFF CSI "?1003l"
#define INPUT_SGR_EXTENDED_ON CSI "?1006h"
#define INPUT_SGR_EXTENDED_OFF CSI "?1006l"

// write() can send only a part of the bytes, or be interrupted by a signal.
// Returns 0 when everything is sent, -1 on error.
// NOTE: also used in a signal handler, only call async-signal-safe functions
static inline int write_all(const char *bytes, size_t len) {
  while (len > 0) {
    ssize_t written = write(STDOUT_FILENO, bytes, len);
    if (written >= 0) {
      bytes += written;
      len -= (size_t)written;
    } else if (errno == EAGAIN || errno == EWOULDBLOCK) {
      // stdout can be non blocking if the parent process made it so: wait
      struct pollfd out = {.fd = STDOUT_FILENO, .events = POLLOUT};
      if (poll(&out, 1, -1) == -1 && errno != EINTR)
        return -1;
    } else if (errno != EINTR) {
      return -1;
    }
  }
  return 0;
}

static inline int write_in_term(const char *seq) {
  return write_all(seq, strlen(seq));
}

// Bounded writer: a sequence that does not fit is dropped entirely, it never
// writes past the end (and never leaves half of an escape sequence)
typedef struct {
  char *start;
  size_t len;
  size_t capacity;
} tau_writer;

static inline void write_in_buffer_bytes(tau_writer *writer, const char *bytes,
                                         size_t len) {
  if (len > writer->capacity - writer->len)
    return;
  memcpy(writer->start + writer->len, bytes, len);
  writer->len += len;
}

static inline void write_in_buffer(tau_writer *writer, const char *seq) {
  write_in_buffer_bytes(writer, seq, strlen(seq));
}

static inline void write_in_buffer_f(tau_writer *writer, const char *format,
                                     ...) {
  size_t available = writer->capacity - writer->len;

  va_list args;
  va_start(args, format);

  int len = vsnprintf(writer->start + writer->len, available, format, args);

  va_end(args);

  // vsnprintf returns the length it needed, not what it wrote
  if (len < 0 || (size_t)len >= available)
    return;
  writer->len += (size_t)len;
}

static inline void write_in_buffer_move(tau_writer *writer, int row, int col) {
  write_in_buffer_f(writer, CURSOR_TO_F, row, col);
}

static inline void write_in_buffer_fg_color(tau_writer *writer,
                                            tau_rgb color) {
  write_in_buffer_f(writer, SGR_FG_RGB, color.r, color.g, color.b);
}

static inline void write_in_buffer_bg_color(tau_writer *writer,
                                            tau_rgb color) {
  write_in_buffer_f(writer, SGR_BG_RGB, color.r, color.g, color.b);
}

static inline void write_in_buffer_colors(tau_writer *writer, tau_rgb fg_color,
                                          tau_rgb bg_color) {
  write_in_buffer_f(writer, SGR_FG_BG_RGB, fg_color.r, fg_color.g, fg_color.b,
                    bg_color.r, bg_color.g, bg_color.b);
}

#endif
