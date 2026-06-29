
#ifdef POSIX

#include <stdio.h>
#include <errno.h>

#include <unistd.h>
#include <termios.h>
#include <sys/ioctl.h>
#include <fcntl.h>
#include <signal.h>

void out(const char* str, int len) {
  write(STDOUT_FILENO, str, len);
}

#define ERASE_SCREEN "\x1b[2J"
#define RESTORE_SCREEN "\x1b[?47l"
#define RESTORE_CURSOR_POSITION "\x1b""8"

void le_die(const char* s) {
  out(ERASE_SCREEN RESTORE_SCREEN RESTORE_CURSOR_POSITION, 12);
  perror(s);
  exit(1);
}

enum e_key {
  ESC = 27,
  BACKSPACE = 127,
  ARROW_LEFT = 1000,
  ARROW_RIGHT,
  ARROW_UP,
  ARROW_DOWN,
  PAGE_UP,
  PAGE_DOWN,
  HOME_KEY,
  END_KEY,
  DEL_KEY,
};

static struct termios rawmode(int val) { // val != 0,1 => only get
  static struct termios term;
  int flags = 0;
  static int rawmode = -1;
  if (rawmode == -1){
    flags = fcntl(STDIN_FILENO, F_GETFL, 0);
    if (flags == -1) le_die("fcntl");
    if (tcgetattr(STDIN_FILENO, &term) == -1) le_die("tcgetattr");
    rawmode = 0;
  }
  if (rawmode == 1 && val == 0){
    if (fcntl(STDIN_FILENO, F_SETFL, flags) == -1) le_die("fcntl");
    if (tcsetattr(STDIN_FILENO, TCSAFLUSH, &term) == -1) le_die("tcsetattr");
  } else if (rawmode == 0 && val == 1){
    if (fcntl(STDIN_FILENO, F_SETFL, flags | O_NONBLOCK) == -1) le_die("fcntl");
    struct termios raw = term;
    raw.c_iflag &= ~(BRKINT | ICRNL | INPCK | ISTRIP | IXON);
    raw.c_oflag &= ~(OPOST);
    raw.c_cflag |= CS8;
    raw.c_lflag &= ~(ECHO | ICANON | IEXTEN | ISIG);
    raw.c_cc[VMIN] = 0;
    raw.c_cc[VTIME] = 1;
    if (tcsetattr(STDIN_FILENO, TCSAFLUSH, &raw) == -1) le_die("tcsetattr");
  }
  if (val == 0 || val == 1)
    rawmode = val;
  return term;
}

static void get_terminal_geometry(unsigned int* w, unsigned int* h) {
  struct winsize ws;
  if (ioctl(STDOUT_FILENO, TIOCGWINSZ, &ws) == -1 || ws.ws_col == 0) {
    le_die("ioctl");
  }
  *w = ws.ws_col;
  *h = ws.ws_row;
}

static void exitfunc();
static int exitenable(int val) { // val != 0,1 => only get
  static int exitset = 0;
  static int exitenable = 0;
  if (!exitset) {
    atexit(exitfunc);
    exitset = 1;
  }
  if (val == 0 || val == 1)
    exitenable = val;
  return exitenable;
}

static void reset_terminal_mode(struct termios* term) {
  if (tcsetattr(STDIN_FILENO, TCSAFLUSH, term) == -1) le_die("tcsetattr");
}

static void signalhandler(int sig) {
  struct termios term = rawmode(-1);
  reset_terminal_mode(&term);
  fprintf(stderr, "le has crashed. Signal %d:\n", sig);
  exit(1);
}

static void editormode(int val){
  static int edit = 0;
  if (!edit && val){
    rawmode(1);
    exitenable(1);
    signal(SIGSEGV, signalhandler);
    signal(SIGABRT, signalhandler);
  } else if (edit && !val){
    rawmode(0);
    exitenable(0);
    signal(SIGSEGV, SIG_DFL);
    signal(SIGABRT, SIG_DFL);
  }
  edit = val;
  return 0;
}

static void exitfunc() {
  if (exitenable(-1))
    editormode(0);
}

#endif // POSIX

#ifdef WINDOWS

// TODO : quick and dirt implementation. CLEAN UP !

#include <stdio.h>
#include <windows.h>

static HANDLE hIn;
static HANDLE hOut;
static DWORD  orig_in_mode;
static DWORD  orig_out_mode;

static void le_die(const char* s) {
  fprintf(stderr, "%s failed (error %lu)\n", s, GetLastError());
  exit(1);
}

static void init_handles(void) {
  static int done = 0;
  if (!done) {
    hIn  = GetStdHandle(STD_INPUT_HANDLE);
    hOut = GetStdHandle(STD_OUTPUT_HANDLE);
    if (!GetConsoleMode(hIn,  &orig_in_mode))  le_die("GetConsoleMode(in)");
    if (!GetConsoleMode(hOut, &orig_out_mode)) le_die("GetConsoleMode(out)");
    done = 1;
  }
}

static void rawmode(int val) { // val != 0,1 => only get
  static int raw = 0;
  init_handles();
  if (raw == 1 && val == 0) {
    SetConsoleMode(hIn,  orig_in_mode);
    SetConsoleMode(hOut, orig_out_mode);
  } else if (raw == 0 && val == 1) {
    DWORD in_mode  = (orig_in_mode  & ~(ENABLE_ECHO_INPUT | ENABLE_LINE_INPUT | ENABLE_PROCESSED_INPUT))
                     | ENABLE_VIRTUAL_TERMINAL_INPUT;
    DWORD out_mode = orig_out_mode | ENABLE_VIRTUAL_TERMINAL_PROCESSING | DISABLE_NEWLINE_AUTO_RETURN;
    if (!SetConsoleMode(hIn,  in_mode))  le_die("SetConsoleMode(in)");
    if (!SetConsoleMode(hOut, out_mode)) le_die("SetConsoleMode(out)");
  }
  if (val == 0 || val == 1)
    raw = val;
}

static void get_terminal_geometry(unsigned int* w, unsigned int* h) {
  init_handles();
  CONSOLE_SCREEN_BUFFER_INFO csbi;
  if (!GetConsoleScreenBufferInfo(hOut, &csbi)) le_die("GetConsoleScreenBufferInfo");
  *w = csbi.srWindow.Right  - csbi.srWindow.Left + 1;
  *h = csbi.srWindow.Bottom - csbi.srWindow.Top  + 1;
}

static void exitfunc();
static int exitenable(int val) { // val != 0,1 => only get
  static int exitset = 0;
  static int en = 0;
  if (!exitset) {
    atexit(exitfunc);
    exitset = 1;
  }
  if (val == 0 || val == 1)
    en = val;
  return en;
}

static LONG WINAPI crashhandler(EXCEPTION_POINTERS* ep) {
  rawmode(0);
  fprintf(stderr, "le has crashed. Exception 0x%lx\n", ep->ExceptionRecord->ExceptionCode);
  return EXCEPTION_CONTINUE_SEARCH;
}

static void editormode(int val) {
  static int edit = 0;
  if (!edit && val) {
    rawmode(1);
    exitenable(1);
    SetUnhandledExceptionFilter(crashhandler);
  } else if (edit && !val) {
    rawmode(0);
    exitenable(0);
    SetUnhandledExceptionFilter(NULL);
  }
  edit = val;
}

static void exitfunc() {
  if (exitenable(-1))
    editormode(0);
}

static int get_byte_win(void) {
  init_handles();
  if (WaitForSingleObject(hIn, 0) != WAIT_OBJECT_0) return -1;
  char buf[1];
  DWORD n = 0;
  if (!ReadFile(hIn, buf, 1, &n, NULL) || n == 0) return -1;
  return (unsigned char)buf[0];
}

#endif // WINDOWS

// ---------------------------------------------------------------------

#include "lua.h"
#include "lualib.h"
#include "lauxlib.h"

#ifdef POSIX

static int set_table_field(lua_State *L, const char * field_name){
  lua_pushstring(L, field_name);
  lua_insert(L, -2);
  lua_settable(L, -3);
  return 0;
}

static int start_editor_mode(lua_State *L){
  editormode(1);
  return 0;
}

static int stop_editor_mode(lua_State *L){
  editormode(0);
  return 0;
}

static int get_terminal_geometry_(lua_State *L){
  unsigned int w, h;
  get_terminal_geometry(&w, &h);
  lua_pushnumber(L, w);
  lua_pushnumber(L, h);
  return 2;
}

static int get_byte_from_terminal_(lua_State *L){
  char buf[2] = {0};
  int n = fread(buf, sizeof(char), 1, stdin);
  if (n == 0) {
    lua_pushnil(L);
  } else {
    lua_pushstring(L, buf);
  }
  return 1;
}

#endif // POSIX

#ifdef WINDOWS

static int set_table_field(lua_State *L, const char * field_name){
  lua_pushstring(L, field_name);
  lua_insert(L, -2);
  lua_settable(L, -3);
  return 0;
}

static int start_editor_mode(lua_State *L){
  editormode(1);
  return 0;
}

static int stop_editor_mode(lua_State *L){
  editormode(0);
  return 0;
}

static int get_terminal_geometry_(lua_State *L){
  unsigned int w, h;
  get_terminal_geometry(&w, &h);
  lua_pushnumber(L, w);
  lua_pushnumber(L, h);
  return 2;
}

static int get_byte_from_terminal_(lua_State *L){
  int c = get_byte_win();
  if (c < 0) {
    lua_pushnil(L);
  } else {
    char buf[2] = { (char)c, 0 };
    lua_pushstring(L, buf);
  }
  return 1;
}

#endif // WINDOWS

int luaopen_lua_tui_mode(lua_State *L) {
  
  lua_newtable(L);
 
  lua_pushcfunction(L, start_editor_mode);
  set_table_field(L, "start_editor_mode");

  lua_pushcfunction(L, stop_editor_mode);
  set_table_field(L, "stop_editor_mode");

  lua_pushcfunction(L, get_terminal_geometry_);
  set_table_field(L, "get_terminal_geometry");

  lua_pushcfunction(L, get_byte_from_terminal_);
  set_table_field(L, "get_byte_from_terminal");

  return 1;
}
