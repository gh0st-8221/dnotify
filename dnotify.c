#define _POSIX_C_SOURCE 200809L
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <sys/select.h>
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <X11/Xatom.h>

#define FIFO_PATH "/tmp/osd_pipe"
#define WIN_W 380
#define WIN_H 76
#define TIMEOUT_SEC 3

int main(int argc, char **argv) {
    if (argc > 1) {
        int fd = open(FIFO_PATH, O_WRONLY | O_NONBLOCK);
        if (fd >= 0) {
            for (int i = 1; i < argc; i++) {
                write(fd, argv[i], strlen(argv[i]));
                if (i < argc - 1) write(fd, " ", 1);
            }
            write(fd, "\n", 1);
            close(fd);
        }
        return 0;
    }

    unlink(FIFO_PATH);
    mkfifo(FIFO_PATH, 0666);
    int fd = open(FIFO_PATH, O_RDWR | O_NONBLOCK);
    if (fd < 0) return 1;

    Display *dpy = XOpenDisplay(NULL);
    if (!dpy) return 1;

    int screen = DefaultScreen(dpy);
    Window root = RootWindow(dpy, screen);
    int sw = DisplayWidth(dpy, screen);

    unsigned long c_bg = 0x000000;
    unsigned long c_border = 0x0000ff;
    unsigned long c_dark = 0x1a1a1a;
    unsigned long c_gray = 0x333333;
    unsigned long c_fg = 0xffffff;

    XSetWindowAttributes attrs;
    attrs.override_redirect = True;
    attrs.background_pixel = c_bg;
    attrs.border_pixel = c_border;

    Window win = XCreateWindow(
        dpy, root,
        (sw - WIN_W) / 2, 24,
        WIN_W, WIN_H, 2,
        CopyFromParent, InputOutput, CopyFromParent,
        CWOverrideRedirect | CWBackPixel | CWBorderPixel,
        &attrs
    );

    GC gc = XCreateGC(dpy, win, 0, NULL);
    XFontStruct *font = XLoadQueryFont(dpy, "-*-fixed-bold-r-*-*-14-*-*-*-*-*-*-*");
    if (!font) font = XLoadQueryFont(dpy, "fixed");
    if (font) XSetFont(dpy, gc, font->fid);

    int x11_fd = ConnectionNumber(dpy);
    int visible = 0;
    int timer = 0;
    char title[128] = "";
    char body[256] = "";
    int bar_val = -1;

    char buf[512];
    while (1) {
        fd_set fds;
        FD_ZERO(&fds);
        FD_SET(fd, &fds);
        FD_SET(x11_fd, &fds);

        int max_fd = (fd > x11_fd ? fd : x11_fd) + 1;
        struct timeval tv;
        tv.tv_sec = 1;
        tv.tv_usec = 0;

        int ret = select(max_fd, &fds, NULL, NULL, &tv);

        if (ret > 0 && FD_ISSET(fd, &fds)) {
            ssize_t n = read(fd, buf, sizeof(buf) - 1);
            if (n > 0) {
                buf[n] = '\0';
                char *nl = strchr(buf, '\n');
                if (nl) *nl = '\0';

                bar_val = -1;
                char *sep1 = strchr(buf, '|');
                if (sep1) {
                    *sep1 = '\0';
                    strncpy(title, buf, sizeof(title) - 1);
                    title[sizeof(title) - 1] = '\0';
                    char *rest = sep1 + 1;
                    char *sep2 = strchr(rest, '|');
                    if (sep2) {
                        *sep2 = '\0';
                        bar_val = atoi(sep2 + 1);
                        if (bar_val < 0) bar_val = 0;
                        if (bar_val > 100) bar_val = 100;
                    }
                    strncpy(body, rest, sizeof(body) - 1);
                    body[sizeof(body) - 1] = '\0';
                } else {
                    strncpy(title, "MSG", sizeof(title) - 1);
                    strncpy(body, buf, sizeof(body) - 1);
                    body[sizeof(body) - 1] = '\0';
                }

                XMapRaised(dpy, win);
                visible = 1;
                timer = TIMEOUT_SEC;
                goto redraw;
            }
        }

        if (ret == 0 && visible) {
            timer--;
            if (timer <= 0) {
                XUnmapWindow(dpy, win);
                XFlush(dpy);
                visible = 0;
            }
        }

        while (XPending(dpy)) {
            XEvent ev;
            XNextEvent(dpy, &ev);
            if (ev.type == Expose && visible) {
            redraw:
                XSetForeground(dpy, gc, c_bg);
                XFillRectangle(dpy, win, gc, 0, 0, WIN_W, WIN_H);

                XSetForeground(dpy, gc, c_dark);
                XFillRectangle(dpy, win, gc, 0, 0, WIN_W, 24);

                XSetForeground(dpy, gc, c_gray);
                XDrawLine(dpy, win, gc, 0, 24, WIN_W, 24);

                XSetForeground(dpy, gc, c_fg);
                XDrawString(dpy, win, gc, 12, 17, title, strlen(title));

                if (bar_val >= 0) {
                    XDrawString(dpy, win, gc, 12, 46, body, strlen(body));
                    int bx = 12, by = 54, bw = WIN_W - 24, bh = 10;
                    XSetForeground(dpy, gc, c_dark);
                    XFillRectangle(dpy, win, gc, bx, by, bw, bh);
                    XSetForeground(dpy, gc, c_gray);
                    XDrawRectangle(dpy, win, gc, bx, by, bw, bh);
                    XSetForeground(dpy, gc, c_border);
                    XFillRectangle(dpy, win, gc, bx + 1, by + 1, ((bw - 1) * bar_val) / 100, bh - 1);
                } else {
                    XDrawString(dpy, win, gc, 12, 54, body, strlen(body));
                }

                XFlush(dpy);
            }
        }
    }

    if (font) XFreeFont(dpy, font);
    XFreeGC(dpy, gc);
    XDestroyWindow(dpy, win);
    XCloseDisplay(dpy);
    close(fd);
    unlink(FIFO_PATH);
    return 0;
}
