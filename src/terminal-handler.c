#include "escape-sequences.h"
#include "terminal-anim-internal.h"
#include "terminal-anim.h"
#include <errno.h>
#include <poll.h>
#include <signal.h>
#include <stdatomic.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/poll.h>
#include <termios.h>
#include <unistd.h>

volatile int g_tau_ctx_nb_open = 0;
// only one at a time, volatile since it is read in a signal handler
static tau_ctx *volatile g_active_ctx = NULL;
volatile sig_atomic_t tau_g_is_running;
volatile sig_atomic_t tau_g_redraw_needed = 0;

// what was set before tau_create, to give it back in tau_destroy
// SIGHUP is received when the terminal is closed. SIGQUIT (Ctrl-\) is not here
// on purpose: it stays an emergency stop
static const int end_signals[] = {SIGINT, SIGTERM, SIGHUP};
#define NB_END_SIGNALS (sizeof(end_signals) / sizeof(end_signals[0]))
static struct sigaction g_end_actions_init[NB_END_SIGNALS];
static struct sigaction g_tstp_action_init;

// enter_terminal and leave_terminal must mirror each other: everything enabled
// in the terminal has to be disabled when leaving.
// NOTE: used in a signal handler, only call async-signal-safe functions
static int enter_terminal(const tau_ctx *ctx) {
  if (tcsetattr(STDIN_FILENO, TCSAFLUSH, &ctx->termios_conf_tau) == -1)
    return -1;

  write_in_term(ALTERNATIVE_BUFFER_ON);
  write_in_term(HIDE_CURSOR);
  write_in_term(CLEAR_ALL);

  // a crashed program may have left them on
  write_in_term(INPUT_ALL_MOTION_OFF);
  write_in_term(INPUT_TRACKING_OFF);
  write_in_term(INPUT_SGR_EXTENDED_OFF);

  // nothing enabled at first, but it can be when coming back from Ctrl-Z
  if (ctx->input_state.is_input_tracking_on) {
    write_in_term(INPUT_TRACKING_ON);
    write_in_term(INPUT_SGR_EXTENDED_ON);
  }
  if (ctx->input_state.is_motion_tracking_on)
    write_in_term(INPUT_ALL_MOTION_ON);
  return 0;
}

static void leave_terminal(const tau_ctx *ctx) {
  write_in_term(SYNC_END); // in case a frame was interrupted
  write_in_term(SGR_RESET);
  write_in_term(INPUT_ALL_MOTION_OFF);
  write_in_term(INPUT_TRACKING_OFF);
  write_in_term(INPUT_SGR_EXTENDED_OFF);
  write_in_term(SHOW_CURSOR);
  // the terminal restores the user's screen itself: nothing to clear after
  write_in_term(ALTERNATIVE_BUFFER_OFF);

  // TCSAFLUSH also drops mouse sequences received but not read yet
  tcsetattr(STDIN_FILENO, TCSAFLUSH, &ctx->termios_conf_init);
}

static void free_ctx(tau_ctx *ctx) {
  free(ctx->back_buffer);
  free(ctx->front_buffer);
  free(ctx->output_buffer);
  free(ctx);
}

static void set_signal_handler(int sig, void (*handler)(int),
                               struct sigaction *old_action) {
  struct sigaction action = {0};
  action.sa_handler = handler;
  sigemptyset(&action.sa_mask);
  sigaction(sig, &action, old_action);
}

static void handler_sigs_end(int sig) {
  (void)sig; // unused
  tau_g_is_running = 0;
}

// Ctrl-Z: give a clean terminal to the shell, stop, then take it back
static void handler_suspend(int sig) {
  int saved_errno = errno; // the interrupted code may be about to read it
  tau_ctx *ctx = g_active_ctx;
  if (ctx)
    leave_terminal(ctx);

  // stop for real with the default action. The signal is blocked while its
  // handler runs, so it is only delivered when unblocked
  struct sigaction tau_action;
  set_signal_handler(sig, SIG_DFL, &tau_action);
  raise(sig);
  sigset_t suspend_set, old_set;
  sigemptyset(&suspend_set);
  sigaddset(&suspend_set, sig);
  sigprocmask(SIG_UNBLOCK, &suspend_set, &old_set);

  // ... stopped here, until the user runs "fg"

  sigprocmask(SIG_SETMASK, &old_set, NULL);
  sigaction(sig, &tau_action, NULL);
  if (ctx)
    enter_terminal(ctx);
  tau_g_redraw_needed = 1;
  tau_g_resize_pending = 1; // SIGWINCH is not received while stopped
  errno = saved_errno;
}

void tau_destroy(tau_ctx *ctx) {
  if (!ctx)
    return;

  // signals first: handler_suspend uses ctx
  tau_toggle_resize_evt(ctx, false, false);
  sigaction(SIGTSTP, &g_tstp_action_init, NULL);
  g_active_ctx = NULL;

  leave_terminal(ctx);

  // last: Ctrl-C must not kill the process before the terminal is restored
  for (size_t i = 0; i < NB_END_SIGNALS; i++) {
    sigaction(end_signals[i], &g_end_actions_init[i], NULL);
  }

  g_tau_ctx_nb_open--;
  free_ctx(ctx);
}

void generic_destroy(void) { tau_destroy(g_active_ctx); }

tau_ctx *tau_create() {

  if (g_active_ctx != NULL) {
    fprintf(stderr, "a tau_ctx is already active\n");
    return NULL;
  }

  if (!isatty(STDIN_FILENO) || !isatty(STDOUT_FILENO)) {
    perror("stdin and stdout must be a terminal");
    return NULL;
  }

  int rows, cols;
  struct winsize ws;
  if (ioctl(STDIN_FILENO, TIOCGWINSZ, &ws) == -1) {
    perror("cant get terminal size");
    return NULL;
  }

  tau_ctx *ctx = calloc(1, sizeof(*ctx));
  if (!ctx)
    return NULL;

  ctx->input_state.stdin_fd = STDIN_FILENO;

  rows = ws.ws_row;
  cols = ws.ws_col;

  // from empty buffers to the terminal size
  if (tau_resize_buffers(ctx, rows, cols) != 0) {
    fprintf(stderr, "cant create buffers for terminal size %dx%d\n", cols,
            rows);
    free_ctx(ctx);
    return NULL;
  }

  if (tcgetattr(STDIN_FILENO, &ctx->termios_conf_init) == -1) {
    perror("cant get terminal configuration");
    free_ctx(ctx);
    return NULL;
  }

  // copy existing
  struct termios termios_conf_new = ctx->termios_conf_init;

  // diable flow control with C-S/C-Q
  termios_conf_new.c_iflag &= ~IXON;
  // disable disable carriage return to new line
  termios_conf_new.c_iflag &= ~ICRNL;
  // disable other post processing
  termios_conf_new.c_oflag &= ~OPOST;

  // disable print user
  // wait for enter input (byte by byte instead)
  // Disable C-V (paste)
  termios_conf_new.c_lflag &= ~(ECHO | ICANON | IEXTEN);

  // special control characters stay signal (ctrl-c stays SIGINT for example)
  termios_conf_new.c_lflag |= ISIG;

  // read() return immediately if bytes available, else return 0 immediately
  // NOTE: O_NONBLOCK is not needed, and it would also apply to stdout
  termios_conf_new.c_cc[VMIN] = 0;
  termios_conf_new.c_cc[VTIME] = 0;

  ctx->termios_conf_tau = termios_conf_new;

  // set new conf
  if (enter_terminal(ctx) == -1) {
    perror("cant configure terminal");
    free_ctx(ctx);
    return NULL;
  }
  ctx->is_front_valid = true; // screen is cleared, and front_buffer is blank

  // only register a ctx that is fully created
  g_active_ctx = ctx;
  ctx->id = ++g_tau_ctx_nb_open;

  static bool is_atexit_registered = false;
  if (!is_atexit_registered)
    is_atexit_registered = atexit(generic_destroy) == 0;

  for (size_t i = 0; i < NB_END_SIGNALS; i++) {
    set_signal_handler(end_signals[i], handler_sigs_end,
                       &g_end_actions_init[i]);
    // started with nohup: closing the terminal must not end the program
    if (end_signals[i] == SIGHUP &&
        g_end_actions_init[i].sa_handler == SIG_IGN)
      sigaction(SIGHUP, &g_end_actions_init[i], NULL);
  }
  set_signal_handler(SIGTSTP, handler_suspend, &g_tstp_action_init);
  // ignored means that the parent has no job control: nobody could resume us
  if (g_tstp_action_init.sa_handler == SIG_IGN)
    sigaction(SIGTSTP, &g_tstp_action_init, NULL);

  tau_g_is_running = 1;
  return ctx;
}

// Bytes needed by output_buffer in the worst case, 0 if it can't fit in size_t
static size_t output_capacity_for(size_t rows, size_t cols) {
  const size_t max_row_overhead = MAX_BYTES_PER_ROW + MAX_BYTES_PER_FRAME;

  if (cols > (SIZE_MAX - max_row_overhead) / MAX_BYTES_PER_CELL)
    return 0;
  size_t row_bytes = cols * MAX_BYTES_PER_CELL + MAX_BYTES_PER_ROW;

  if (rows > (SIZE_MAX - MAX_BYTES_PER_FRAME) / row_bytes)
    return 0;
  return rows * row_bytes + MAX_BYTES_PER_FRAME;
}

int tau_resize_buffers(tau_ctx *ctx, int rows, int cols) {
  if (ctx == NULL || rows <= 0 || cols <= 0)
    return -1;

  // safe since both are > 0, from here everything is computed in size_t
  size_t new_rows = (size_t)rows;
  size_t new_cols = (size_t)cols;

  // also proves that rows * cols fits, since it is much smaller
  size_t new_output_capacity = output_capacity_for(new_rows, new_cols);
  if (new_output_capacity == 0)
    return -1;
  size_t new_nb_cells = new_rows * new_cols;

  // calloc checks the overflow of its own multiplication
  struct tau_cell *new_back = calloc(new_nb_cells, sizeof(*new_back));
  struct tau_cell *new_front = calloc(new_nb_cells, sizeof(*new_front));
  char *new_output = calloc(new_output_capacity, sizeof(*new_output));
  if (!new_back || !new_front || !new_output) {
    free(new_back);
    free(new_front);
    free(new_output);
    return -1;
  }

  // an empty cell is a space: terminals ignore '\0', it would shift the row
  for (size_t i = 0; i < new_nb_cells; i++) {
    new_back[i].symbol = ' ';
    new_front[i].symbol = ' ';
  }

  size_t min_rows = ctx->nb_rows < new_rows ? ctx->nb_rows : new_rows;
  size_t min_cols = ctx->nb_cols < new_cols ? ctx->nb_cols : new_cols;

  for (size_t y = 0; y < min_rows; y++) {
    memcpy(&new_back[y * new_cols], &ctx->back_buffer[y * ctx->nb_cols],
           min_cols * sizeof(*new_back));
    memcpy(&new_front[y * new_cols], &ctx->front_buffer[y * ctx->nb_cols],
           min_cols * sizeof(*new_front));
  }

  free(ctx->back_buffer);
  free(ctx->front_buffer);
  free(ctx->output_buffer);

  ctx->nb_rows = new_rows;
  ctx->nb_cols = new_cols;
  ctx->nb_cells = new_nb_cells;
  ctx->output_capacity = new_output_capacity;
  ctx->back_buffer = new_back;
  ctx->front_buffer = new_front;
  ctx->output_buffer = new_output;
  // the terminal may have moved or cut its content when resizing
  ctx->is_front_valid = false;
  return 0;
}

void tau_get_terminal_info(tau_ctx *ctx, int *rows, int *cols) {
  if (!ctx)
    return;

  *rows = ctx->nb_rows;
  *cols = ctx->nb_cols;
}
