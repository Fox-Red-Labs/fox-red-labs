/* Shim: the terminal-mode types Kilo uses. The board's terminal is always raw, so the calls behind them do nothing. */
#ifndef FRL_SHIM_TERMIOS_H
#define FRL_SHIM_TERMIOS_H
typedef unsigned int tcflag_t;
struct termios { tcflag_t c_iflag, c_oflag, c_cflag, c_lflag; unsigned char c_cc[20]; };
#define BRKINT 1
#define ICRNL 2
#define INPCK 4
#define ISTRIP 8
#define IXON 16
#define OPOST 1
#define CS8 1
#define ECHO 1
#define ICANON 2
#define IEXTEN 4
#define ISIG 8
#define VMIN 0
#define VTIME 1
#define TCSAFLUSH 2
int tcgetattr(int fd, struct termios *t);
int tcsetattr(int fd, int act, const struct termios *t);
#endif
