#define _POSIX_C_SOURCE 200809L
#include "race.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <math.h>
#include <time.h>
#ifdef USE_RAYLIB
#include <raylib.h>
#else
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <X11/keysym.h>
#include "bitmap_font.h"
#endif
#define W 1280
#define H 720
#define C_BG 0x080d18u
#define C_PANEL 0x172337u
#define C_LINE 0x2b3b51u
#define C_WHITE 0xf2f6ffu
#define C_MUTED 0x9cafc8u
#define C_CYAN 0x00d9ffu
#define C_GREEN 0x39e58cu
#define C_AMBER 0xffca4bu
#define C_RED 0xff526bu
static const unsigned liveries[] = {
    0x00d9ff, 0xff526b, 0xffca4b, 0x39e58c, 0xa78bfa, 0xff8c42, 0xe879f9, 0x8ba9ff
};
static int mx, my, click, key, typed, ww = W, hh = H;
static bool closing, mute = true;
static double now(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return t.tv_sec + t.tv_nsec / 1e9;
}
enum { SOUND_BUTTON, SOUND_COUNTDOWN, SOUND_START, SOUND_ENGINE,
       SOUND_BOOST, SOUND_BREAKDOWN, SOUND_FINISH, SOUND_WINNER };
#ifdef USE_RAYLIB
static Sound sounds[8];
static bool audio;
static bool sound_loaded[8];
static Color rgb(unsigned c)
{
    return (Color)
    {
        (c >> 16) & 255, (c >> 8) & 255, c & 255, 255
    };
}

static void open_view(void)
{
    SetConfigFlags(FLAG_WINDOW_RESIZABLE | FLAG_VSYNC_HINT);
    InitWindow(W, H, "Quantum Rush | Round-Robin Racing Simulator");
    SetWindowMinSize(960, 540);
    SetExitKey(KEY_NULL);
    SetTargetFPS(60);
    InitAudioDevice();
    audio = IsAudioDeviceReady();
    if (audio)
    {
        /* Original short synthesized tones, no external files needed. */
        const int frequencies[8] = {660, 440, 880, 110, 990, 150, 740, 1047};
        for (int j = 0; j < 8; j++)
        {
            short samples[2205];
            for (int i = 0; i < 2205; i++)
            {
                double phase = 6.2831853 * frequencies[j] * i / 22050.0;
                samples[i] = (short)(sin(phase) * 3500 * (1 - i / 2205.0));
            }
            Wave wave = {2205, 22050, 16, 1, samples};
            sounds[j] = LoadSoundFromWave(wave);
            sound_loaded[j] = sounds[j].frameCount > 0;
        }
    }
}

static void play_effect(int effect)
{
    if (audio && !mute && sound_loaded[effect]) PlaySound(sounds[effect]);
}

static void poll_view(void)
{
    closing = WindowShouldClose();
    ww = GetScreenWidth();
    hh = GetScreenHeight();
    if (ww < 1) ww = 1;
    if (hh < 1) hh = 1;
    Vector2 p = GetMousePosition();
    mx = (int)(p.x * W / ww);
    my = (int)(p.y * H / hh);
    click = IsMouseButtonPressed(MOUSE_BUTTON_LEFT);
    key = 0;
    typed = GetCharPressed();
    if (IsKeyPressed(KEY_SPACE)) key = ' ';
    if (IsKeyPressed(KEY_ENTER)) key = '\n';
    if (IsKeyPressed(KEY_ESCAPE)) key = 27;
    if (IsKeyPressed(KEY_BACKSPACE)) key = 8;
    if (IsKeyPressed(KEY_RIGHT)) key = '>';
    if (IsKeyPressed(KEY_LEFT)) key = '<';
    if (IsKeyPressed(KEY_S)) key = 's';
    if (IsKeyPressed(KEY_T)) key = 't';
    if (IsKeyPressed(KEY_M)) key = 'm';
}

static void begin_view(void)
{
    BeginDrawing();
    ClearBackground(rgb(C_BG));
}

static void end_view(void)
{
    EndDrawing();
}

static void rect(int x, int y, int w, int h, unsigned c)
{
    DrawRectangle(x * ww / W, y * hh / H, w * ww / W, h * hh / H, rgb(c));
}

static void text_at(int x, int y, int size, unsigned c, const char *s)
{
    DrawText(s, x * ww / W, y * hh / H, size * hh / H, rgb(c));
}

static void close_view(void)
{
    if (audio)
    {
        for (int i = 0; i < 8; i++)
            if (sound_loaded[i]) UnloadSound(sounds[i]);
        CloseAudioDevice();
    }
    CloseWindow();
}
#else
static Display *d;
static Window win;
static GC gc;
static Pixmap pix;
static Atom wm_delete;
static void open_view(void)
{
    d = XOpenDisplay(NULL);
    if (!d)
    {
        fprintf(stderr, "No X display\n");
        exit(1);
    }
    int screen = DefaultScreen(d);
    win = XCreateSimpleWindow(d, RootWindow(d, screen), 0, 0, W, H, 0, 0, C_BG);
    XStoreName(d, win, "Quantum Rush | Round-Robin Racing Simulator (X11)");
    XSelectInput(d,
        win,
        ExposureMask | StructureNotifyMask | ButtonPressMask | PointerMotionMask | KeyPressMask);
    wm_delete = XInternAtom(d, "WM_DELETE_WINDOW", False);
    XSetWMProtocols(d, win, &wm_delete, 1);
    XMapWindow(d, win);
    gc = XCreateGC(d, win, 0, NULL);
    pix = XCreatePixmap(d, win, W, H, DefaultDepth(d, screen));
}

static void play_effect(int effect)
{
    if (!mute && effect != SOUND_ENGINE) XBell(d, 0);
}

static void poll_view(void)
{
    click = key = typed = 0;
    while (XPending(d))
    {
        XEvent e;
        XNextEvent(d, &e);
        if (e.type == ClientMessage && (Atom) e.xclient.data.l[0] == wm_delete) closing = true;
        else if (e.type == ConfigureNotify)
        {
            int nw = e.xconfigure.width, nh = e.xconfigure.height;
            if (nw != ww || nh != hh)
            {
                ww = nw;
                hh = nh;
                XFreePixmap(d, pix);
                pix = XCreatePixmap(d, win, ww, hh, DefaultDepth(d, DefaultScreen(d)));
            }
        } else if (e.type == MotionNotify)
        {
            mx = e.xmotion.x * W / ww;
            my = e.xmotion.y * H / hh;
        } else if (e.type == ButtonPress)
        {
            mx = e.xbutton.x * W / ww;
            my = e.xbutton.y * H / hh;
            click = 1;
        } else if (e.type == KeyPress)
        {
            char buf[8];
            KeySym sym;
            int n = XLookupString(&e.xkey, buf, sizeof buf, &sym, NULL);
            if (n)
            {
                typed = (unsigned char) buf[0];
                key = typed;
            }
            if (sym == XK_Return) key = '\n';
            if (sym == XK_Right) key = '>';
            if (sym == XK_Left) key = '<';
            if (sym == XK_BackSpace) key = 8;
            if (sym == XK_Escape) key = 27;
        }
    }
}

static void rect(int x, int y, int w, int h, unsigned c)
{
    if (w <= 0 || h <= 0) return;
    XSetForeground(d, gc, c);
    XFillRectangle(d,
        pix,
        gc,
        x * ww / W,
        y * hh / H,
        (unsigned)(w * ww / W),
        (unsigned)(h * hh / H));
}

static void text_at(int x, int y, int size, unsigned c, const char *s)
{
    int w, h;
    const uint32_t *bits;
    if (size >= 28)
    {
        w = F30_W;
        h = F30_H;
        bits = &font30[0][0];
    } else if (size >= 19)
    {
        w = F20_W;
        h = F20_H;
        bits = &font20[0][0];
    } else if (size >= 16)
    {
        w = F16_W;
        h = F16_H;
        bits = &font16[0][0];
    } else
    {
        w = F14_W;
        h = F14_H;
        bits = &font14[0][0];
    }
    XSetForeground(d, gc, c);
    for (int i = 0; s[i]; i++)
    {
        unsigned ch = (unsigned char) s[i];
        if (ch < 32 || ch > 126) ch = '?';
        for (int r = 0; r < h; r++)
        {
            uint32_t row = bits[(ch - 32) * h + r];
            for (int j = 0; j < w;)
            {
                if (!(row & (1u << j)))
                {
                    j++;
                    continue;
                }
                int a = j;
                while (j < w && (row & (1u << j))) j++;
                int x1 = (x + i * w + a) * ww / W,
                    x2 = (x + i * w + j) * ww / W,
                    y1 = (y + r) * hh / H,
                    y2 = (y + r + 1) * hh / H;
                if (x2 > x1 && y2 > y1) XFillRectangle(d,
                    pix,
                    gc,
                    x1,
                    y1,
                    (unsigned)(x2 - x1),
                    (unsigned)(y2 - y1));
            }
        }
    }
}

static void begin_view(void)
{
    rect(0, 0, W, H, C_BG);
}

static void end_view(void)
{
    XCopyArea(d, pix, win, gc, 0, 0, ww, hh, 0, 0);
    XFlush(d);
    struct timespec t = {
        0, 16000000
    };
    nanosleep(&t, NULL);
}

static void close_view(void)
{
    XFreePixmap(d, pix);
    XFreeGC(d, gc);
    XDestroyWindow(d, win);
    XCloseDisplay(d);
}
#endif
static void label(int x, int y, int size, unsigned c, const char *fmt, ...)
{
    char b[256];
    va_list a;
    va_start(a, fmt);
    vsnprintf(b, sizeof b, fmt, a);
    va_end(a);
    text_at(x, y, size, c, b);
}

static bool hover(int x, int y, int w, int h)
{
    return mx >= x && mx < x + w && my >= y && my < y + h;
}

static bool button(int x, int y, int w, int h, const char *s)
{
    bool hot = hover(x, y, w, h);
    rect(x, y, w, h, hot ? 0x29435c : C_PANEL);
    rect(x, y, 3, h, hot ? C_CYAN : C_LINE);
    label(x + 10, y + (h - 16) / 2, 15, hot ? C_WHITE : C_MUTED, "%s", s);
    if (hot && click)
    {
        play_effect(SOUND_BUTTON);
        return true;
    }
    return false;
}

static void panel(int x, int y, int w, int h)
{
    rect(x, y, w, h, C_PANEL);
    rect(x, y, w, 2, C_LINE);
}

static unsigned status_color(int s)
{
    return s == RUNNING ? C_GREEN : s == WAITING ? C_AMBER : s == BLOCKED ? C_RED : C_CYAN;
}

static int color_index[MAX_CARS] = {
    0, 1, 2, 3, 4, 5, 6, 7
};
static unsigned car_color(int i)
{
    return liveries[color_index[i]];
}

static void car_draw(int x, int y, int id, int scale)
{
    unsigned c = car_color(id);
    int s = scale;
    rect(x - 30 * s, y - 13 * s, 62 * s, 28 * s, 0x0b1019);
    for (int side = - 1; side <= 1; side += 2)
    {
        int wy = y + side * 11 * s - 4 * s;
        rect(x - 21 * s, wy, 14 * s, 8 * s, 0x06080c);
        rect(x + 11 * s, wy, 14 * s, 8 * s, 0x06080c);
        rect(x - 18 * s, wy + 2 * s, 7 * s, 4 * s, 0x465363);
        rect(x + 14 * s, wy + 2 * s, 7 * s, 4 * s, 0x465363);
    }
    rect(x - 26 * s, y - 9 * s, 49 * s, 18 * s, c);
    rect(x - 21 * s, y - 12 * s, 35 * s, 24 * s, c);
    rect(x + 14 * s, y - 9 * s, 11 * s, 18 * s, c);
    rect(x + 25 * s, y - 6 * s, 5 * s, 12 * s, c);
    rect(x - 13 * s, y - 9 * s, 22 * s, 18 * s, 0x172839);
    rect(x - 11 * s, y - 7 * s, 5 * s, 14 * s, 0x64849a);
    rect(x + 3 * s, y - 7 * s, 5 * s, 14 * s, 0x8daec2);
    rect(x - 5 * s, y - 7 * s, 7 * s, 14 * s, 0x293c50);
    rect(x - 24 * s, y - 2 * s, 10 * s, 4 * s, C_WHITE);
    rect(x + 11 * s, y - 2 * s, 15 * s, 4 * s, C_WHITE);
    rect(x - 29 * s, y - 13 * s, 4 * s, 26 * s, 0x9aa5b4);
    rect(x + 25 * s, y - 7 * s, 4 * s, 4 * s, 0xffedb0);
    rect(x + 25 * s, y + 3 * s, 4 * s, 4 * s, 0xffedb0);
    rect(x - 26 * s, y - 7 * s, 3 * s, 4 * s, C_RED);
    rect(x - 26 * s, y + 3 * s, 3 * s, 4 * s, C_RED);
    if (s > 1) label(x - 20 * s, y - 7 * s, 14, C_BG, "%02d", id + 1);
}

static void header(const char *sub)
{
    rect(0, 0, W, 60, 0x111b2d);
    rect(0, 58, W, 2, C_CYAN);
    label(24, 10, 30, C_WHITE, "QUANTUM RUSH");
    label(305, 21, 15, C_MUTED, "/ %s", sub);
    if (button(1150, 12, 106, 34, mute ? "Audio OFF" : "Audio ON")) mute = !mute;
}
typedef enum {
    MENU, SETUP, LIVE, RESULT, LEARN, COMPARE, HELP, TEAM, REPLAY
} GameScreen;
static GameScreen screen = MENU;
static Config config;
static Race race;
static bool have_race, paused, learning;
static int edit = - 1, menu_focus = 0, speed_level = 2;
static double next_tick, countdown, winner_until;
static double move_from, move_start, move_end;
static int moving_car = -1;
static int countdown_value;
static char error[100];
static int timeline_offset;
static int replay_pos;
static Snapshot replay_snap;
static int comparison[4][4];
static bool compared;
static void dispose(void)
{
    if (have_race)
    {
        race_free(&race);
        have_race = false;
    }
}

static void start(void)
{
    error[0] = 0;
    timeline_offset = 0;
    winner_until = 0;
    moving_car = - 1;
    const char *e = validate_config(&config);
    if (e)
    {
        snprintf(error, sizeof error, "%s", e);
        screen = SETUP;
        return;
    }
    dispose();
    if (race_init(&race, &config))
    {
        snprintf(error, sizeof error, "Thread initialization failed");
        screen = SETUP;
        return;
    }
    have_race = true;
    paused = learning;
    countdown = now() + 3;
    countdown_value = 4;
    next_tick = countdown;
    screen = LIVE;
}

static void finish(void)
{
    cleanup_race(&race);
    screen = RESULT;
}

/* Animate only a position that the worker has already authorized. */
static void one_step(void)
{
    Snapshot before = race.s;
    bool advanced = round_robin_scheduler(&race);
    if (advanced)
    {
        for (int i = 0; i < race.s.count; i++)
        {
            if (race.s.cars[i].position != before.cars[i].position)
            {
                moving_car = i;
                move_from = before.cars[i].position;
                move_start = now();
                move_end = move_start + 0.30 / speed_level;
                Car old = before.cars[i];
                Car car = race.s.cars[i];
                if (car.rank > 0) play_effect(SOUND_FINISH);
                else if (car.breakdowns > old.breakdowns) play_effect(SOUND_BREAKDOWN);
                else if (car.boosts > old.boosts) play_effect(SOUND_BOOST);
                else play_effect(SOUND_ENGINE);
            }
        }
        if (before.winner < 0 && race.s.winner >= 0)
        {
            winner_until = now() + 2.6;
            play_effect(SOUND_WINNER);
        }
    }
    if (!advanced || race.s.done)
    {
        finish();
        play_effect(SOUND_FINISH);
    }
}

static void one_turn(void)
{
    if (!have_race || screen != LIVE) return;
    int n = race.s.history_count;
    do
    {
        one_step();
    } while (screen == LIVE && race.s.history_count == n);
}

static void comparison_run(void)
{
    Config c = config;
    const char *problem = validate_config(&c);
    if (problem)
    {
        snprintf(error, sizeof error, "%s", problem);
        return;
    } error[0] = 0;
    c.weather = c.obstacles = c.boosts = c.random = false;
    int qs[] = {
        1, 2, 4, 8
    };
    for (int i = 0; i < 4; i++)
    {
        c.quantum = qs[i];
        Race r;
        if (race_init(&r, &c)) return;
        while (round_robin_scheduler(&r))
        {
        }
        cleanup_race(&r);
        comparison[i][0] = r.s.turn;
        comparison[i][1] = r.s.steps;
        comparison[i][2] = r.s.winner;
        int waiting = 0;
        for (int j = 0; j < c.count; j++) waiting += r.s.cars[j].waiting;
        comparison[i][3] = waiting;
        race_free(&r);
    }
    compared = true;
}

static void menu(void)
{
    header("Round-Robin Racing Simulator");
    label(42, 94, 15, C_CYAN, "CSE233 / OPERATING SYSTEMS");
    label(42, 126, 34, C_WHITE, "ENGINEER THE RACE");
    label(42, 177, 19, C_MUTED, "One car. One quantum.");
    const char *items[] = {
        "Start race",
            "Race configuration",
            "OS learning mode",
            "Quantum comparison",
            "How to play",
            "Team responsibilities",
            "Exit"
    };
    if (key == '>') menu_focus = (menu_focus + 1) % 7;
    if (key == '<') menu_focus = (menu_focus + 6) % 7;
    for (int i = 0; i < 7; i++)
    {
        int y = 245 + i * 52;
        bool selected = button(42, y, 340, 43, items[i]);
        if (menu_focus == i) rect(42, y, 3, 43, C_CYAN);
        if (selected || (key == '\n' && menu_focus == i))
        {
            switch (i)
            {
                case 0:
                learning = false;
                start();
                break;
                case 1:
                screen = SETUP;
                break;
                case 2:
                learning = true;
                screen = LEARN;
                break;
                case 3:
                screen = COMPARE;
                compared = false;
                break;
                case 4:
                screen = HELP;
                break;
                case 5:
                screen = TEAM;
                break;
                case 6:
                closing = true;
                break;
            }
        }
    }
    panel(430, 100, 808, 570);
    for (int i = 0; i < 4; i++)
    {
        int y = 180 + i * 108;
        rect(446, y, 776, 90, 0x252c37);
        for (int x = 460; x < 1210; x += 64) rect(x, y + 87, 38, 2, 0x778391);
        int px = 490 + (int)(fmod(now() * 80 + i * 133, 650));
        car_draw(px, y + 45, i, 2);
    }
    label(457, 115, 16, C_CYAN, "01 / SCHEDULER CONTROLLED MOTORSPORT");
    label(457, 630, 15, C_MUTED, "MENU ANIMATION / NOT LIVE SIMULATION");
}

static void adjust(int x, int y, int * v, int min, int max)
{
    if (button(x, y, 35, 30, "-") && * v > min)( * v)--;
    label(x + 45, y + 6, 16, C_WHITE, "%d", * v);
    if (button(x + 100, y, 35, 30, "+") && * v < max)( * v)++;
}

static void toggle(int x, int y, const char *name, bool * v)
{
    char b[70];
    snprintf(b, sizeof b, "%s: %s", name, * v ? "ON" : "OFF");
    if (button(x, y, 220, 34, b)) * v = !*v;
}

static void setup(void)
{
    header("Race configuration");
    panel(24, 78, 745, 590);
    panel(790, 78, 466, 590);
    label(40, 93, 20, C_WHITE, "GRID / CAR CONFIGURATION");
    label(40, 128, 15, C_MUTED, "Cars");
    adjust(115, 120, &config.count, 3, 8);
    label(280, 128, 15, C_MUTED, "Click name to edit / click car to change color");
    for (int i = 0; i < config.count; i++)
    {
        int y = 170 + i * 55;
        rect(40, y, 710, 48, 0x111b2d);
        car_draw(82, y + 24, i, 1);
        if (click && hover(45, y, 80, 48))
        {
            int next = (color_index[i] + 1) % 8;
            for (int j = 0; j < MAX_CARS; j++) if (j != i && color_index[j] == next)
            {
                color_index[j] = color_index[i];
                break;
            } color_index[i] = next;
        }
        rect(130, y + 5, 260, 38, edit == i ? 0x29435c : C_PANEL);
        label(142, y + 14, 16, C_WHITE, "%s%s", config.name[i], edit == i ? "_" : "");
        if (click && hover(130, y, 260, 48)) edit = i;
        label(420, y + 14, 15, C_MUTED, "Speed");
        adjust(495, y + 8, &config.speed[i], 1, 9);
    }
    if (edit >= config.count) edit = - 1;
    if (edit >= 0)
    {
        size_t n = strlen(config.name[edit]);
        if (key == '\n' || key == 27) edit = - 1;
        else if (key == 8 && n) config.name[edit][n - 1] = 0;
        else if (typed >= 32 && typed <= 126 && typed != ',' && typed != '"' && n < NAME_LEN - 1)
        {
            config.name[edit][n] = (char) typed;
            config.name[edit][n + 1] = 0;
        }
    }
    label(810, 94, 20, C_WHITE, "RACE PARAMETERS");
    label(810, 140, 15, C_MUTED, "Distance (units)");
    adjust(1050, 133, &config.distance, 1, 500);
    label(810, 188, 15, C_MUTED, "Quantum (steps)");
    adjust(1050, 181, &config.quantum, 1, 32);
    label(810, 236, 15, C_MUTED, "Playback level");
    adjust(1050, 229, &speed_level, 1, 5);
    int seed = (int)(config.seed % 10000);
    label(810, 284, 15, C_MUTED, "Random seed");
    adjust(1050, 277, &seed, 0, 9999);
    config.seed = (uint32_t) seed;
    toggle(810, 330, "Weather", &config.weather);
    toggle(1030, 330, "Obstacles", &config.obstacles);
    toggle(810, 375, "Boost zones", &config.boosts);
    toggle(1030, 375, "Random events", &config.random);
    label(810, 435, 15, C_CYAN, "QUANTUM = MAXIMUM STEPS PER TURN");
    label(810,
        460,
        15,
        C_WHITE,
        "%d speed x %d steps = %d units",
        config.speed[0],
        config.quantum,
        config.speed[0] * config.quantum);
    label(810, 483, 15, C_MUTED, "Normal movement; finish may end turn early.");
    if (button(810,
        525,
        205,
        37,
        "Clean simulation")) config.weather = config.obstacles = config.boosts = config.random = false;
    if (button(1030, 525, 205, 37, "Reset defaults"))
    {
        config = default_config();
        error[0] = 0;
    }
    if (button(810, 578, 205, 45, "Start race"))
    {
        edit = - 1;
        start();
    }
    if (button(1030, 578, 205, 45, "Main menu"))
    {
        screen = MENU;
        edit = - 1;
    }
    label(810, 635, 14, C_RED, "%s", error);
}

static void track(const Snapshot *s, const Config *c, bool replay)
{
    panel(24, 78, 824, 444);
    label(40, 92, 20, C_WHITE, "01 / RACE TRACK");
    label(420, 96, 15, C_MUTED, "DISTANCE %d   |   %s", s->distance, weather_name(s->weather));
    for (int j = 0; j < 8; j++)
    {
        rect(200 + j * 78, 123, 48, 4, 0x6d879c);
        rect(216 + j * 78, 119, 16, 4, 0xe6f3ff);
    }
    int lane = 370 / s->count;
    int startx = 235, endx = 800;
    for (int i = 0; i < s->count; i++)
    {
        const Car *a = &s->cars[i];
        int y = 137 + i * lane;
        rect(39, y, 793, lane - 3, a->state == RUNNING ? 0x273a38 : 0x252c37);
        for (int j = 0; j < 70; j++)
        {
            int tx = 200 + (j * 83 + i * 19) % 620;
            int ty = y + 4 + (j * 29) % (lane - 12);
            rect(tx, ty, 3, 1, 0x34404a);
        }
        for (int j = 0; j < 32; j++)
        {
            rect(200 + j * 19, y + lane - 4, 19, 3, j % 2 ? 0xc4cbd2 : 0x9d303b);
        }
        rect(39, y, 4, lane - 3, status_color(a->state));
        for (int x = 200; x < 825; x += 45) rect(x, y + lane - 5, 25, 2, 0x748090);
        rect(199, y + 2, 2, lane - 6, 0x5c6a77);
        rect(210, y + 5, 2, lane - 12, 0x586673);
        for (int j = 0; j < 5; j++)
        {
            int mark = startx + (endx - startx) * j / 5;
            rect(mark, y + lane - 12, 2, 5, 0x50606f);
        }
        for (int k = 0; k < lane - 6; k += 8)
        {
            rect(endx, y + 2 + k, 7, 7, (k / 8) % 2 ? 0x141a22 : C_WHITE);
            rect(endx + 7, y + 2 + k, 7, 7, (k / 8) % 2 ? C_WHITE : 0x141a22);
        }
        if (c->boosts) rect(startx + (endx - startx) / 4, y + 5, 10, lane - 12, 0x258477);
        if (c->obstacles) rect(startx + (endx - startx) * (45 + (int)(c->seed % 11)) / 100,
            y + 5,
            7,
            lane - 12,
            0x7d5144);
        label(50, y + 5, 14, car_color(i), "%02d %.14s", i + 1, c->name[i]);
        label(50, y + 20, 14, C_WHITE, "%d / %d", a->position, s->distance);
        double position = a->position;
        if (!replay && i == moving_car && now() < move_end)
        {
            double fraction = (now() - move_start) / (move_end - move_start);
            if (fraction < 0) fraction = 0;
            position = move_from + (a->position - move_from) * fraction;
        }
        int x = startx + (int)(position * (endx - startx) / s->distance);
        car_draw(x, y + (lane - 3) / 2, i, 1);
        if (a->boost)
        {
            rect(x - 39, y + (lane - 3) / 2 - 3, 9, 6, C_CYAN);
            label(147, y + 20, 14, C_CYAN, "+%d", a->boost);
        }
    }
    if (s->weather != CLEAR)
    {
        for (int i = 0; i < 35; i++)
        {
            int x = 200 + (i * 97 + (int) fmod(now() * 90, 600)) % 600, y = 138 + (i * 41) % 360;
            rect(x, y, 2, s->weather == RAIN ? 8 : 2, s->weather == RAIN ? 0x698a9d : 0x89939b);
        }
    }
}

static void monitor(const Snapshot *s, const Config *c)
{
    panel(864, 78, 392, 444);
    label(880, 92, 20, C_WHITE, "02 / OS MONITOR");
    label(880,
        128,
        15,
        C_CYAN,
        "ACTIVE: %.19s",
        s->current >= 0 ? c->name[s->current] : "YIELD / DISPATCH");
    label(880, 153, 15, C_WHITE, "Cycle %d | Turn %d | Step %d", s->cycle, s->turn, s->steps);
    label(880,
        177,
        15,
        C_WHITE,
        "Quantum %d | Remaining %d",
        s->quantum,
        s->current >= 0 ? s->cars[s->current].remaining : 0);
    label(880, 201, 15, C_MUTED, "Finished %d/%d | Handoffs %d", s->finished, s->count, s->turn);
    char q[100] = "";
    int start = s->current >= 0 ? s->current + 1 : race.next;
    for (int n = 0; n < s->count; n++)
    {
        int j = (start + n) % s->count;
        if (s->cars[j].state == WAITING)
        {
            char v[16];
            snprintf(v, sizeof v, "%d ", j + 1);
            strncat(q, v, sizeof q - strlen(q) - 1);
        }
    }
    label(880, 225, 15, C_AMBER, "READY (cyclic): %s", q[0] ? q : "none");
    rect(880, 251, 360, 2, C_LINE);
    label(880, 259, 14, C_MUTED, "ID  NAME       STATE      POS  TURNS");
    for (int i = 0; i < s->count; i++)
    {
        int y = 281 + i * 23;
        const Car *a = &s->cars[i];
        label(880, y, 14, car_color(i), "%02d  %-9.9s", i + 1, c->name[i]);
        label(1000, y, 14, status_color(a->state), "%-8s", state_name(a->state));
        label(1085, y, 14, C_WHITE, "%3d   %3d", a->position, a->turns);
    }
    if (s->winner >= 0) label(880, 482, 19, C_GREEN, "WINNER: %.15s", c->name[s->winner]);
    else label(880, 484, 14, C_MUTED, "Waiting threads block on conditions.");
}

static void timeline(const Snapshot *s, int limit)
{
    panel(24, 534, 1232, 94);
    label(40, 544, 16, C_WHITE, "03 / SCHEDULING TIMELINE");
    label(520, 546, 14, C_MUTED, "Width = steps | Left/Right to inspect");
    int end = s->steps;
    if ((screen == LIVE && !paused) || screen == REPLAY) timeline_offset = 0;
    int window = 40;
    int right = end - timeline_offset;
    if (right < window) right = window;
    int left = right - window;
    for (int i = 0; i < limit; i++)
    {
        Turn t = race.history[i];
        if (t.end <= left || t.start >= right) continue;
        int st = t.start < left ? left : t.start, en = t.end > right ? right : t.end;
        int x = 40 + (st - left) * 30, w = (en - st) * 30;
        rect(x, 570, w - 2, 30, car_color(t.car));
        label(x + 4, 576, 14, 0x10131b, "%d", t.car + 1);
        if (w >= 58) label(x + 4, 602, 14, C_MUTED, "%d-%d", t.start, t.end);
    }
    if (s->current >= 0)
    {
        int active_start = limit > 0 ? race.history[limit - 1].end : 0;
        int st = active_start < left ? left : active_start;
        int en = s->steps > right ? right : s->steps;
        if (en > st)
        {
            int x = 40 + (st - left) * 30;
            rect(x, 570, (en - st) * 30 - 2, 30, car_color(s->current));
            label(x + 4, 576, 14, C_BG, "%d", s->current + 1);
            rect(x, 599, (en - st) * 30 - 2, 2, C_WHITE);
        }
        label(900, 545, 14, C_GREEN, "%d left", s->cars[s->current].remaining);
    }
}

/* A dedicated timer keeps the winner visible even when the event log changes. */
static void winner_banner(const Snapshot *s)
{
    if (s->winner < 0 || now() >= winner_until) return;
    rect(267, 67, 550, 63, 0x101a2a);
    rect(267, 67, 550, 3, C_AMBER);
    label(282, 80, 20, C_AMBER, "WINNER / #%02d %.19s", s->winner + 1, race.config.name[s->winner]);
    label(282, 107, 14, C_WHITE, "First across the line!");
    for (int i = 0; i < 18; i++)
    {
        int x = 270 + (i * 47) % 540;
        int y = 69 + (i * 19 + (int)((now() - winner_until + 2.6) * 70)) % 58;
        rect(x, y, 3, 3, car_color(i % race.s.count));
    }
}

static void live(void)
{
    header(learning ? "OS learning mode / LIVE" : "Live race / real POSIX threads");
    if (key == ' ')
    {
        paused = !paused;
        countdown = 0;
    }
    if (key == 's' || key == 27)
    {
        stop_race(&race);
        finish();
        return;
    }
    if (key == 't')
    {
        paused = true;
        countdown = 0;
        one_turn();
    }
    if (key == '>')
    {
        if (paused
            && timeline_offset > 0) timeline_offset -= timeline_offset > 10 ? 10 : timeline_offset;
    }
    if (key == '<' && paused && timeline_offset + 40 < race.s.steps) timeline_offset += 10;
    if (screen != LIVE) return;
    if (!paused && now() >= countdown && now() >= next_tick)
    {
        if (race.s.steps == 0) play_effect(SOUND_START);
        one_step();
        next_tick = now() + 0.36 / speed_level;
    }
    if (screen != LIVE) return;
    Snapshot s;
    race_snapshot(&race, &s);
    track(&s, &race.config, false);
    monitor(&s, &race.config);
    timeline(&s, s.history_count);
    winner_banner(&s);
    if (now() < countdown)
    {
        rect(360, 285, 155, 95, C_BG);
        int number = (int)ceil(countdown - now());
        if (number != countdown_value)
        {
            countdown_value = number;
            play_effect(SOUND_COUNTDOWN);
        }
        label(413, 309, 34, C_CYAN, "%d", number);
    }
    if (button(24, 646, 125, 45, paused ? "Resume" : "Pause"))
    {
        paused = !paused;
        countdown = 0;
    }
    if (button(160, 646, 125, 45, "One step"))
    {
        paused = true;
        countdown = 0;
        one_step();
    }
    if (button(296, 646, 125, 45, "One turn"))
    {
        paused = true;
        countdown = 0;
        one_turn();
    }
    if (button(432, 646, 110, 45, "Stop"))
    {
        stop_race(&race);
        finish();
    }
    if (button(552, 646, 110, 45, "Restart")) start();
    label(682, 655, 14, C_MUTED, "Playback");
    adjust(762, 651, &speed_level, 1, 5);
    if (s.event_count > 0) label(910, 648, 14, C_CYAN, "%.40s", race.events[s.event_count - 1].text);
}

static void results(void)
{
    header("Race results");
    Snapshot s = race.s;
    panel(24, 80, 450, 490);
    panel(490, 80, 766, 490);
    label(45, 100, 19, C_CYAN, s.stopped ? "STOPPED / PARTIAL RESULTS" : "RACE COMPLETE");
    label(45, 147, 30, C_WHITE, "%.19s", s.winner >= 0 ? race.config.name[s.winner] : "NO WINNER");
    label(45, 190, 15, C_MUTED, "%d steps | %d turns", s.steps, s.turn);
    label(45, 216, 15, C_GREEN, "Threads joined: %d/%d", s.joined, s.created);
    for (int i = 0; i < s.count; i++)
    {
        const Car *a = &s.cars[i];
        if (a->rank > 0 && a->rank <= 3)
        {
            int x = 60 + (a->rank == 1 ? 1 : a->rank == 2 ? 0 : 2) * 130,
                y = 425 - (4 - a->rank) * 34;
            rect(x, y, 110, 505 - y, car_color(i));
            car_draw(x + 55, y - 26, i, 1);
            label(x + 10, y + 12, 20, C_BG, "#%d", a->rank);
            label(x + 4, 513, 14, C_WHITE, "%.12s", race.config.name[i]);
        }
    }
    label(510, 100, 20, C_WHITE, "FINAL CLASSIFICATION");
    label(510, 145, 14, C_MUTED, "RANK  DRIVER               POS   TURNS   STEP   BOOST   FAIL");
    int row = 0;
    for (int rank = 1; rank <= s.finished + 1; rank++) for (int i = 0; i < s.count; i++)
    {
        Car a = s.cars[i];
        if ((a.rank ? a.rank : s.finished + 1) != rank) continue;
        int y = 175 + row++ * 41;
        rect(506, y, 730, 36, 0x111b2d);
        char b[16];
        if (a.rank) snprintf(b, sizeof b, "%d", a.rank);
        else strcpy(b, "DNF");
        label(516,
            y + 10,
            14,
            car_color(i),
            "%-4s  %-18.18s %4d   %4d   %4d   %4d   %4d",
            b,
            race.config.name[i],
            a.position,
            a.turns,
            a.completion,
            a.boosts,
            a.breakdowns);
    }
    if (button(24, 600, 180, 46, "Race again")) start();
    if (button(216, 600, 180, 46, "Replay"))
    {
        replay_pos = 0;
        replay_snap = race.frames[0];
        winner_until = 0;
        paused = false;
        next_tick = now();
        screen = REPLAY;
    }
    if (button(408, 600, 180, 46, "Export CSV"))
    {
        snprintf(error,
            sizeof error,
            "%s",
            export_results(&race,
            "race") ? "Export failed" : "Exported race CSV files");
    }
    if (button(600, 600, 180, 46, "Main menu")) screen = MENU;
    if (button(792, 600, 180, 46, "Exit")) closing = true;
    label(24, 665, 14, C_CYAN, "%s", error);
    winner_banner(&s);
}

static void replay(void)
{
    header("REPLAY / recorded simulation steps (not live)");
    if (!paused && now() >= next_tick && replay_pos < race.s.steps)
    {
        int previous_winner = replay_snap.winner;
        replay_snap = race.frames[++replay_pos];
        if (previous_winner < 0 && replay_snap.winner >= 0) winner_until = now() + 2.6;
        next_tick = now() + 0.3 / speed_level;
    }
    track(&replay_snap, &race.config, true);
    panel(864, 78, 392, 444);
    label(880, 100, 20, C_CYAN, "RECORDED REPLAY");
    label(880, 145, 15, C_WHITE, "Step %d / %d", replay_pos, race.s.steps);
    label(880, 175, 15, C_WHITE, "Turn %d | Cycle %d", replay_snap.turn, replay_snap.cycle);
    label(880, 205, 15, C_WHITE, "Weather: %s", weather_name(replay_snap.weather));
    for (int i = 0; i < replay_snap.count; i++)
    {
        Car a = replay_snap.cars[i];
        label(880,
            245 + i * 25,
            14,
            car_color(i),
            "%02d %.10s %s %d",
            i + 1,
            race.config.name[i],
            state_name(a.state),
            a.position);
    }
    timeline(&replay_snap, replay_snap.history_count);
    winner_banner(&replay_snap);
    if (button(24, 646, 160, 44, paused ? "Resume" : "Pause")) paused = !paused;
    if (button(200, 646, 180, 44, "Back to results")) screen = RESULT;
}

static void info(void)
{
    const char *title = screen == LEARN ? "OS learning mode" : screen == HELP ? "How to play" : "Team responsibilities";
    header(title);
    panel(24, 80, 1232, 550);
    if (screen == LEARN)
    {
        label(48, 110, 30, C_WHITE, "LEARN BY CONTROLLING THE SCHEDULER");
        label(48, 176, 19, C_CYAN, "1. Each car is a real POSIX worker thread.");
        label(48, 220, 19, C_WHITE, "2. The main thread grants one simulation step at a time.");
        label(48,
            264,
            19,
            C_WHITE,
            "3. A mutex protects shared state; condition variables signal turns.");
        label(48, 308, 19, C_WHITE, "4. One turn lasts at most Q steps. Finished cars are skipped.");
        label(48, 352, 19, C_WHITE, "5. Pause, then use One step or One turn to inspect execution.");
        if (button(48, 460, 220, 50, "Start clean learning"))
        {
            config.weather = config.obstacles = config.boosts = config.random = false;
            learning = true;
            start();
        }
    } else if (screen == HELP)
    {
        label(48, 110, 30, C_WHITE, "CONTROLS / RACE RULES");
        const char *lines[] = {
            "Configure 3-8 cars, distance, speed and quantum before starting.",
                "The main scheduler visits eligible cars in cyclic order.",
                "Movement per normal turn = speed x quantum, capped at the finish.",
                "Space: pause / resume. T: single turn. S or Esc: stop.",
                "Use mouse buttons for step, turn, restart and speed.",
                "Left / Right while paused: inspect recent scheduling history.",
                "Bonus effects change movement, never scheduling ownership."
        };
        for (int i = 0; i < 7; i++) label(48, 175 + i * 44, 19, C_WHITE, "%s", lines[i]);
    } else
    {
        label(48, 110, 30, C_WHITE, "TEAM MEMBERS AND RESPONSIBILITIES");
        const char *lines[] = {
            "1. Kareem Mahmoud (23101440) - Scheduler, Dispatcher, Integration",
                "2. Mahmoud Abdelnasser Morsi (23101473) - Threads, Mutex, Synchronization",
                "3. Abdelrhman Rezq (24102115) - Graphics and Car Animation",
                "4. Mohamed Yasser (24100631) - Weather, Obstacles, Boosts, Events",
                "5. Radwa Sabry (24100478) - UI, Statistics, Testing"
        };
        for (int i = 0; i < 5; i++) label(48, 180 + i * 55, 20, C_WHITE, "%s", lines[i]);
        label(48,
            510,
            15,
            C_MUTED,
            "CSE233 - Operating Systems Project");
    }
    if (button(24, 648, 180, 44, "Main menu")) screen = MENU;
}

static void compare(void)
{
    header("Quantum comparison");
    panel(24, 80, 1232, 550);
    label(48, 105, 30, C_WHITE, "CONTROLLED QUANTUM EXPERIMENT");
    label(48, 156, 15, C_MUTED, "Same cars, speeds and distance. All random effects disabled.");
    if (!compared && button(48, 200, 250, 48, "Run 4 real simulations")) comparison_run();
    if (!compared) label(48, 280, 15, C_RED, "%s", error);
    if (compared)
    {
        label(48,
            214,
            16,
            C_MUTED,
            "QUANTUM       HANDOFFS       STEPS      WINNER        READY-WAIT STEPS");
        for (int i = 0; i < 4; i++)
        {
            int y = 250 + i * 68;
            rect(48, y, 1180, 55, 0x111b2d);
            label(65, y + 16, 20, C_CYAN, "Q=%d", 1 << i);
            label(260, y + 16, 19, C_WHITE, "%d", comparison[i][0]);
            label(455, y + 16, 19, C_WHITE, "%d", comparison[i][1]);
            label(630, y + 16, 19, C_WHITE, "%s", config.name[comparison[i][2]]);
            label(880, y + 16, 19, C_WHITE, "%d", comparison[i][3]);
        }
        label(48,
            560,
            15,
            C_MUTED,
            "Handoffs are logical scheduling grants, not measured kernel context switches.");
    }
    if (button(24, 648, 180, 44, "Main menu")) screen = MENU;
}

int main(int argc, char **argv)
{
    config = default_config();
    if (argc > 1 && !strcmp(argv[1], "--reference"))
    {
        config.count = 3;
        config.distance = 12;
        config.quantum = 2;
        for (int i = 0; i < 3; i++)
        {
            config.speed[i] = 3 - i;
            snprintf(config.name[i], NAME_LEN, "%c", 'A' + i);
        }
    }
    for (int i = 1; i + 1 < argc; i++)
    {
        if (!strcmp(argv[i], "--cars"))
        {
            int n = atoi(argv[i + 1]);
            if (n >= 3 && n <= 8) config.count = n;
        }
    }
    open_view();
    if (argc > 1 && !strcmp(argv[1], "--demo"))
    {
        config.weather = config.obstacles = config.boosts = config.random = true;
        speed_level = 5;
        start();
    } while (!closing)
    {
        poll_view();
        if (closing) break;
        begin_view();
        switch (screen)
        {
            case MENU:
            menu();
            break;
            case SETUP:
            setup();
            break;
            case LIVE:
            live();
            break;
            case RESULT:
            results();
            break;
            case REPLAY:
            replay();
            break;
            case COMPARE:
            compare();
            break;
            default:
            info();
            break;
        }
        end_view();
    }
    dispose();
    close_view();
    return 0;
}
