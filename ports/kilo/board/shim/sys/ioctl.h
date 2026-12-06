/* Shim: Kilo asks for the window size with ioctl(TIOCGWINSZ); the board's call always fails, so Kilo uses its own cursor-position query. */
#ifndef FRL_SHIM_IOCTL_H
#define FRL_SHIM_IOCTL_H
struct winsize { unsigned short ws_row, ws_col, ws_xpixel, ws_ypixel; };
#define TIOCGWINSZ 0x5413
int ioctl(int fd, unsigned long req, ...);
#endif
