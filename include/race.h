#ifndef RACE_H
#define RACE_H

#include <pthread.h>
#include <stdbool.h>
#include <stdint.h>

#define MAX_CARS 8
#define MAX_EVENTS 32000
#define MAX_TURNS 5000
#define MAX_STEPS 4000
#define NAME_LEN 20

// Car states
typedef enum {
    WAITING,
    RUNNING,
    BLOCKED,
    FINISHED
} State;

// Weather conditions
typedef enum {
    CLEAR,
    RAIN,
    FOG
} Weather;

// Race configuration
typedef struct {
    int count;
    int distance;
    int quantum;
    int speed[MAX_CARS];
    char name[MAX_CARS][NAME_LEN];

    bool weather;
    bool obstacles;
    bool boosts;
    bool random;

    uint32_t seed;
} Config;

// Car information
typedef struct {
    int id;
    int position;
    int speed;
    int effective;
    int state;
    int remaining;
    int turns;
    int rank;
    int completion;
    int blocked;
    int boost;
    int breakdowns;
    int boosts;
    int slow;
    int obstacle_seen;
    int boost_seen;
    int waiting;

    pthread_t thread;
} Car;

// Scheduling turn information
typedef struct {
    int car;
    int start;
    int end;
    int from;
    int to;
    int cycle;
} Turn;

// Race event information
typedef struct {
    int step;
    int car;
    char text[100];
} Event;

// Current race information
typedef struct {
    Car cars[MAX_CARS];

    int count;
    int distance;
    int quantum;
    int current;
    int cycle;
    int turn;
    int steps;
    int finished;
    int winner;
    int weather;
    int created;
    int joined;

    bool stopped;
    bool done;

    int history_count;
    int event_count;
} Snapshot;

typedef struct Race Race;

// Arguments passed to each car thread
typedef struct {
    Race *race;
    int id;
} CarArg;

// Shared race data and synchronization
struct Race {
    Config config;
    Snapshot s;

    pthread_mutex_t mutex;

    pthread_cond_t wake[MAX_CARS];
    pthread_cond_t ack;
    pthread_cond_t weather_wake;

    pthread_t weather_thread;

    bool weather_created;
    bool weather_pending;
    bool work;
    bool stop;
    bool initialized;

    int next;
    int turn_start;
    int turn_from;

    uint32_t rng;
    uint32_t weather_rng;

    Turn *history;
    Event *events;
    Snapshot *frames;

    CarArg args[MAX_CARS];
};

// Function declarations
Config default_config(void);

const char *validate_config(const Config *c);
const char *state_name(int s);
const char *weather_name(int w);

int race_init(Race *r, const Config *c);

bool round_robin_scheduler(Race *r);

void race_snapshot(Race *r, Snapshot *s);
void stop_race(Race *r);
void cleanup_race(Race *r);
void race_free(Race *r);

int export_results(const Race *r, const char *prefix);

void race_print(const Config *c, const Snapshot *s);

#endif
