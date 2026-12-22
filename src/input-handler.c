#include "escape-sequences.h"
#include "terminal-anim-internal.h"
#include "terminal-anim.h"
#include <asm-generic/errno-base.h>
#include <asm-generic/errno.h>
#include <errno.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>
#include <sys/ioctl.h>
#include <unistd.h>

volatile sig_atomic_t tau_g_resize_pending = 0;

static int parse_sgr_mouse(const char *buffer, size_t len,
                           tau_event *out_event) {

  if (!buffer || len < 6 || !out_event)
    return 0;

  if (buffer[0] != ESC_CHAR || buffer[1] != ESC_SEP_CHAR || buffer[2] != '<')
    return 0;

  char tmp[64];
  if (len >= sizeof(tmp))
    return 0;

  memcpy(tmp, buffer, len);
  tmp[len] = '\0';

  int pb = 0, px = 0, py = 0;
  char final = 0;

  if (sscanf(tmp + 3, "%d;%d;%d%c", &pb, &px, &py, &final) != 4)
    return 0;

  if (final != 'M' && final != 'm')
    return 0;
  if (px <= 0 || py <= 0)
    return 0;

  int base = pb & 3;
  int is_motion = (pb & 32) != 0;
  int is_wheel = (pb & 64) != 0;

  out_event->data.mouse.button = base;
  out_event->data.mouse.x = px - 1;
  out_event->data.mouse.y = py - 1;
  out_event->data.mouse.shift = (pb & 4) != 0;
  out_event->data.mouse.alt = (pb & 8) != 0;
  out_event->data.mouse.ctrl = (pb & 16) != 0;
  out_event->data.mouse.motion = is_motion;
  out_event->data.mouse.wheel = is_wheel;
  out_event->data.mouse.release = (final == 'm');

  if (is_wheel) {
    if (base == 0)
      out_event->type = TAU_EVT_MOUSE_WHEEL_UP;
    else if (base == 1)
      out_event->type = TAU_EVT_MOUSE_WHEEL_DOWN;
    else
      return 0;
  } else if (final == 'm') {
    out_event->type = TAU_EVT_MOUSE_RELEASE;
  } else if (is_motion) {
    out_event->type = TAU_EVT_MOUSE_MOVE;
  } else {
    out_event->type = TAU_EVT_MOUSE_PRESS;
  }

  return 1;
}

static int parse_input(tau_ctx *ctx, tau_event *out_evt) {
  unsigned char tmp[128];
  size_t n = input_fifo_peek(&ctx->input_state.in_fifo, tmp, sizeof(tmp));

  if (n == 0)
    return 0;

  if (tmp[0] != ESC_CHAR) {
    out_evt->type = TAU_EVT_KEY;
    out_evt->data.key.key = tmp[0];
    input_fifo_discard(&ctx->input_state.in_fifo, 1);
    return 1;
  }

  if (n >= 3 && tmp[0] == 0x1b && tmp[1] == '[' && tmp[2] == '<') {
    for (size_t i = 3; i < n; i++) {
      if (tmp[i] == 'M' || tmp[i] == 'm') {
        // unknown or invalid: still consumed, or it would block the next ones
        if (!parse_sgr_mouse((const char *)tmp, i + 1, out_evt))
          out_evt->type = TAU_EVT_NONE;
        input_fifo_discard(&ctx->input_state.in_fifo, i + 1);
        return 1;
      }
      // broken sequence: drop it, but keep this byte for the next event
      if (tmp[i] != ';' && (tmp[i] < '0' || tmp[i] > '9')) {
        out_evt->type = TAU_EVT_NONE;
        input_fifo_discard(&ctx->input_state.in_fifo, i);
        return 1;
      }
    }
    if (n < sizeof(tmp))
      return 0; // incomplete, wait for the end
    out_evt->type = TAU_EVT_NONE;
    input_fifo_discard(&ctx->input_state.in_fifo, n);
    return 1;
  }

  // may be the start of a mouse sequence received in several parts
  if (n == 1 || (n == 2 && tmp[1] == '['))
    return 0;

  out_evt->type = TAU_EVT_KEY;
  out_evt->data.key.key = 0x1b;
  out_evt->data.key.codepoint = 0x1b;
  input_fifo_discard(&ctx->input_state.in_fifo, 1);
  return 1;
}

static void parse_pending_input(tau_ctx *ctx) {
  // when events are full, bytes just wait for the next update
  while (!event_fifo_full(&ctx->input_state.evt_fifo)) {
    tau_event evt = {0};
    if (!parse_input(ctx, &evt))
      break;
    if (evt.type != TAU_EVT_NONE)
      event_fifo_push(&ctx->input_state.evt_fifo, evt);
  }
}

void tau_update_input(tau_ctx *ctx) {
  if (!ctx)
    return;

  unsigned char read_buffer[MAX_INPUT_NB];

  // make space first, some bytes may have waited since last update
  parse_pending_input(ctx);

  // non blocking from the attributes of termios in ctx
  while (true) {
    // only read what can be stored, the rest stays in the terminal
    size_t available =
        MAX_INPUT_NB - 1 - input_fifo_count(&ctx->input_state.in_fifo);
    if (available == 0)
      break;

    ssize_t len = read(ctx->input_state.stdin_fd, read_buffer, available);
    if (len > 0) {
      for (ssize_t i = 0; i < len; i++) {
        input_fifo_push(&ctx->input_state.in_fifo, read_buffer[i]);
      }
      parse_pending_input(ctx);
    } else if (len == 0) {
      break;
    } else {
      if (errno == EINTR) {
        continue;
      } else if (errno == EWOULDBLOCK || errno == EAGAIN) {
        break;
      } else {
        break;
      }
    }
  }
}

void tau_update_resize(tau_ctx *ctx) {
  if (!ctx || !ctx->input_state.is_resize_tracking_on)
    return;

  if (ctx->input_state.is_resize_tracking_with_signal && !tau_g_resize_pending)
    return;

  tau_g_resize_pending = 0;

  int rows, cols;
  struct winsize ws;
  if (ioctl(STDIN_FILENO, TIOCGWINSZ, &ws) == -1)
    return;

  rows = ws.ws_row;
  cols = ws.ws_col;
  if (cols != (int)ctx->nb_cols || rows != (int)ctx->nb_rows) {
    // size and buffers must always change together
    if (tau_resize_buffers(ctx, rows, cols) != 0) {
      tau_g_resize_pending = 1; // retry at next update
      return;
    }

    tau_event evt = {0};
    evt.type = TAU_EVT_RESIZE;
    evt.data.resize.cols = cols;
    evt.data.resize.rows = rows;
    event_fifo_push(&ctx->input_state.evt_fifo, evt);
  }
}

bool tau_poll_event(tau_ctx *ctx, tau_event *evt) {
  if (!ctx || !evt)
    return false;

  return event_fifo_pop(&ctx->input_state.evt_fifo, evt);
}

static void handler_winch(int sig) {
  (void)sig; // unused
  tau_g_resize_pending = 1;
}

void tau_toggle_resize_evt(tau_ctx *ctx, bool enable, bool use_signals) {
  if (!ctx)
    return;

  ctx->input_state.is_resize_tracking_on = enable;
  ctx->input_state.is_resize_tracking_with_signal = use_signals;

  bool want_handler = enable && use_signals;
  if (want_handler == ctx->input_state.is_winch_handler_set)
    return;
  ctx->input_state.is_winch_handler_set = want_handler;

  if (want_handler) {
    struct sigaction sig_action;
    sig_action.sa_handler = handler_winch;
    sig_action.sa_flags = 0;
    sigemptyset(&sig_action.sa_mask);
    sigaction(SIGWINCH, &sig_action, &ctx->input_state.winch_action_init);
  } else {
    sigaction(SIGWINCH, &ctx->input_state.winch_action_init, NULL);
  }
}

void tau_toggle_input_evt(tau_ctx *ctx, bool enable) {
  if (!ctx)
    return;

  ctx->input_state.is_input_tracking_on = enable;
  if (enable) {
    write_in_term(INPUT_TRACKING_ON);
    write_in_term(INPUT_SGR_EXTENDED_ON);

  } else {
    write_in_term(INPUT_TRACKING_OFF);
    write_in_term(INPUT_SGR_EXTENDED_OFF);
  }
}

void tau_toggle_motion_evt(tau_ctx *ctx, bool enable) {
  if (!ctx)
    return;

  ctx->input_state.is_motion_tracking_on = enable;
  if (enable)
    write_in_term(INPUT_ALL_MOTION_ON);
  else
    write_in_term(INPUT_ALL_MOTION_OFF);
}
