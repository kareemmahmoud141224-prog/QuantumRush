#include "race.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>

// Record race events
static void event(Race *r, int car, const char *fmt, ...)
{
    if (r->s.event_count >= MAX_EVENTS)
        return;

    Event *e = &r->events[r->s.event_count++];

    e->step = r->s.steps;
    e->car = car;

    va_list ap;
    va_start(ap, fmt);
    vsnprintf(e->text, sizeof e->text, fmt, ap);
    va_end(ap);
}

// Generate random numbers
static unsigned random_next(uint32_t *s)
{
    *s = *s * 1664525u + 1013904223u;

    return *s >> 16;
}

// Default race settings
Config default_config(void)
{
    Config c = {
        .count = 5,
        .distance = 100,
        .quantum = 2,
        .seed = 233
    };

    const char *names[] = {
        "VOLT", "NOVA", "APEX", "ION",
        "RIFT", "ECHO", "FLUX", "ORBIT"
    };

    for (int i = 0; i < MAX_CARS; i++)
    {
        snprintf(c.name[i], NAME_LEN, "%s", names[i]);

        c.speed[i] = 1 + i % 3;
    }

    return c;
}

// Check race settings
const char *validate_config(const Config *c)
{
    if (c->count < 3 || c->count > 8)
        return "Car count must be 3-8";

    if (c->distance < 1 || c->distance > 500)
        return "Distance must be 1-500";

    if (c->quantum < 1 || c->quantum > 32)
        return "Quantum must be 1-32";

    for (int i = 0; i < c->count; i++)
    {
        if (c->speed[i] < 1 || c->speed[i] > 9)
            return "Speed must be 1-9";

        if (!memchr(c->name[i], 0, NAME_LEN) ||
            !c->name[i][0] ||
            strpbrk(c->name[i], ",\"\n\r"))
        {
            return "Invalid name";
        }

        for (int j = 0; j < i; j++)
        {
            if (!strcmp(c->name[i], c->name[j]))
                return "Duplicate name";
        }
    }

    return NULL;
}

// Return the car state
const char *state_name(int s)
{
    static const char *n[] = {
        "WAITING",
        "RUNNING",
        "BLOCKED",
        "FINISHED"
    };

    return n[s];
}

// Return the weather condition
const char *weather_name(int w)
{
    static const char *n[] = {
        "CLEAR",
        "RAIN",
        "FOG"
    };

    return n[w];
}

// Mark a car as finished
static void finish_car(Race *r, Car *c)
{
    c->state = FINISHED;
    c->rank = ++r->s.finished;
    c->completion = r->s.steps;

    if (c->rank == 1)
    {
        r->s.winner = c->id;

        event(r, c->id, "WINNER: %s",
              r->config.name[c->id]);
    }

    event(r, c->id, "Finished rank %d", c->rank);
}

// Move the selected car safely
static void move_car(Race *r, Car *c)
{
    int id = c->id;
    int old = c->position;
    int speed = c->speed;

    if (c->boost > 0)
        speed += 2;

    if (c->slow > 0)
        speed--;

    if (r->s.weather == RAIN)
        speed--;

    if (r->s.weather == FOG)
        speed -= 2;

    if (speed < 1)
        speed = 1;

    c->effective = speed;
    c->position += speed;

    if (c->position > r->s.distance)
        c->position = r->s.distance;

    c->remaining--;
    r->s.steps++;

    // Update waiting time
    for (int i = 0; i < r->s.count; i++)
    {
        if (i != id && r->s.cars[i].state == WAITING)
            r->s.cars[i].waiting++;
    }

    if (c->boost > 0)
        c->boost--;

    if (c->slow > 0)
        c->slow--;

    event(r, id, "Move %d -> %d (speed %d)",
          old, c->position, speed);

    // Check the finish line
    if (c->position == r->s.distance)
    {
        finish_car(r, c);
    }
    else
    {
        // Obstacle zone
        int zone = r->s.distance *
                   (45 + (int)(r->config.seed % 11)) / 100;

        if (r->config.obstacles &&
            !c->obstacle_seen &&
            old < zone &&
            c->position >= zone)
        {
            c->obstacle_seen = 1;
            c->blocked = 2;
            c->state = BLOCKED;

            event(r, id,
                  "Obstacle: blocked for 2 cycle boundaries");
        }

        // Boost zone
        zone = r->s.distance / 4;

        if (r->config.boosts &&
            !c->boost_seen &&
            old < zone &&
            c->position >= zone)
        {
            c->boost_seen = 1;
            c->boost = 3;
            c->boosts++;

            event(r, id, "Boost zone: +2 for 3 steps");
        }

        // Random car events
        if (r->config.random)
        {
            unsigned roll = random_next(&r->rng) % 100;

            if (roll < 4)
            {
                c->blocked = 2;
                c->breakdowns++;
                c->state = BLOCKED;

                event(r, id,
                      "Breakdown: blocked for 2 boundaries");
            }
            else if (roll < 9)
            {
                c->boost = 3;
                c->boosts++;

                event(r, id, "Random boost");
            }
            else if (roll < 13)
            {
                c->slow = 2;

                event(r, id, "Temporary speed reduction");
            }
        }
    }
}

// Each car has its own thread
static void *car_thread(void *arg)
{
    CarArg *a = arg;
    Race *r = a->race;
    int id = a->id;

    pthread_mutex_lock(&r->mutex);

    Car *c = &r->s.cars[id];

    while (!r->stop && c->state != FINISHED)
    {
        // Wait for the scheduler
        while (!r->stop &&
               c->state != FINISHED &&
               !(r->work && r->s.current == id))
        {
            pthread_cond_wait(&r->wake[id], &r->mutex);
        }

        if (r->stop || c->state == FINISHED)
            break;

        assert(c->state == RUNNING && c->remaining > 0);

        move_car(r, c);

        // Signal the scheduler
        r->work = false;

        pthread_cond_signal(&r->ack);
    }

    pthread_mutex_unlock(&r->mutex);

    return NULL;
}

// Separate weather thread
static void *weather_worker(void *arg)
{
    Race *r = arg;

    pthread_mutex_lock(&r->mutex);

    while (!r->stop)
    {
        while (!r->stop && !r->weather_pending)
        {
            pthread_cond_wait(&r->weather_wake, &r->mutex);
        }

        if (r->stop)
            break;

        r->s.weather =
            (r->s.weather + 1 +
             (int)(random_next(&r->weather_rng) % 2)) % 3;

        event(r, -1, "Weather: %s",
              weather_name(r->s.weather));

        r->weather_pending = false;

        pthread_cond_broadcast(&r->ack);

        for (int i = 0; i < r->s.count; i++)
        {
            pthread_cond_signal(&r->wake[i]);
        }
    }

    pthread_mutex_unlock(&r->mutex);

    return NULL;
}

// Initialize the race and create threads
int race_init(Race *r, const Config *c)
{
    memset(r, 0, sizeof *r);

    if (validate_config(c))
        return -1;

    r->config = *c;

    r->s.count = c->count;
    r->s.distance = c->distance;
    r->s.quantum = c->quantum;

    r->s.current = -1;
    r->s.winner = -1;
    r->s.cycle = 1;

    r->rng = c->seed;
    r->weather_rng = c->seed ^ 0x12345678u;

    // Allocate memory
    r->history = calloc(MAX_TURNS, sizeof *r->history);
    r->events = calloc(MAX_EVENTS, sizeof *r->events);
    r->frames = calloc(MAX_STEPS + 1, sizeof *r->frames);

    if (!r->history || !r->events || !r->frames)
        goto fail_alloc;

    // Initialize synchronization objects
    if (pthread_mutex_init(&r->mutex, NULL))
        goto fail_alloc;

    if (pthread_cond_init(&r->ack, NULL))
        goto fail_mutex;

    if (pthread_cond_init(&r->weather_wake, NULL))
        goto fail_ack;

    int n = 0;

    for (; n < c->count; n++)
    {
        if (pthread_cond_init(&r->wake[n], NULL))
            goto fail_cond;
    }

    r->initialized = true;

    pthread_mutex_lock(&r->mutex);

    // Create car threads
    for (int i = 0; i < c->count; i++)
    {
        Car *car = &r->s.cars[i];

        car->id = i;
        car->speed = c->speed[i];
        car->effective = c->speed[i];

        r->args[i].race = r;
        r->args[i].id = i;

        if (pthread_create(&car->thread, NULL,
                           car_thread, &r->args[i]))
        {
            goto fail_threads;
        }

        r->s.created++;

        event(r, i, "Car thread created");
    }

    // Create weather thread
    if (c->weather)
    {
        if (pthread_create(&r->weather_thread, NULL,
                           weather_worker, r))
        {
            goto fail_threads;
        }

        r->weather_created = true;
        r->s.created++;

        event(r, -1, "Weather thread created");
    }

    r->frames[0] = r->s;

    pthread_mutex_unlock(&r->mutex);

    return 0;

    // Handle initialization errors
fail_threads:

    pthread_mutex_unlock(&r->mutex);

    cleanup_race(r);
    race_free(r);

    return -1;

fail_cond:

    while (n > 0)
        pthread_cond_destroy(&r->wake[--n]);

    pthread_cond_destroy(&r->weather_wake);

fail_ack:

    pthread_cond_destroy(&r->ack);

fail_mutex:

    pthread_mutex_destroy(&r->mutex);

fail_alloc:

    free(r->history);
    free(r->events);
    free(r->frames);

    r->history = NULL;
    r->events = NULL;
    r->frames = NULL;

    return -1;
}

// Start a new scheduling cycle
static void cycle_boundary(Race *r)
{
    r->s.cycle++;

    // Recover blocked cars
    for (int i = 0; i < r->s.count; i++)
    {
        Car *c = &r->s.cars[i];

        if (c->state == BLOCKED && --c->blocked == 0)
        {
            c->state = WAITING;

            event(r, i, "Recovered: WAITING");
        }
    }

    // Update weather every three cycles
    if (r->weather_created && r->s.cycle % 3 == 0)
    {
        r->weather_pending = true;

        pthread_cond_signal(&r->weather_wake);

        while (r->weather_pending && !r->stop)
        {
            pthread_cond_wait(&r->ack, &r->mutex);
        }
    }
}

// Select the next available car
static int select_next_car(Race *r)
{
    while (!r->stop)
    {
        if (r->next == r->s.count)
        {
            r->next = 0;

            cycle_boundary(r);
        }

        int id = r->next++;

        if (r->s.cars[id].state == WAITING)
            return id;
    }

    return -1;
}

// Give the selected car its time quantum
static void dispatcher(Race *r, int id)
{
    Car *c = &r->s.cars[id];

    r->s.current = id;

    c->state = RUNNING;
    c->remaining = r->s.quantum;

    c->turns++;
    r->s.turn++;

    r->turn_start = r->s.steps;
    r->turn_from = c->position;

    event(r, id, "Grant turn %d, quantum %d",
          r->s.turn, r->s.quantum);
}

// Finish the current turn
static void finish_turn(Race *r)
{
    int id = r->s.current;

    Car *c = &r->s.cars[id];

    if (r->s.history_count < MAX_TURNS)
    {
        r->history[r->s.history_count++] = (Turn)
        {
            id,
            r->turn_start,
            r->s.steps,
            r->turn_from,
            c->position,
            r->s.cycle
        };
    }

    if (c->state == RUNNING)
        c->state = WAITING;

    c->remaining = 0;

    event(r, id, "Yield: %s", state_name(c->state));

    r->s.current = -1;
}

// Main thread runs the Round-Robin scheduler
bool round_robin_scheduler(Race *r)
{
    pthread_mutex_lock(&r->mutex);

    if (r->stop || r->s.finished == r->s.count)
    {
        pthread_mutex_unlock(&r->mutex);

        return false;
    }

    // Select a car if there is no active turn
    if (r->s.current < 0)
    {
        dispatcher(r, select_next_car(r));
    }

    int id = r->s.current;

    r->work = true;

    pthread_cond_signal(&r->wake[id]);

    // Wait for the car to complete one step
    while (r->work && !r->stop)
    {
        pthread_cond_wait(&r->ack, &r->mutex);
    }

    Car *c = &r->s.cars[id];

    // End the turn when needed
    if (c->remaining == 0 || c->state != RUNNING)
    {
        finish_turn(r);
    }

    // Check race completion
    if (r->s.finished == r->s.count)
    {
        r->s.done = true;

        event(r, -1, "Race completed");
    }

    // Save the current state for replay
    r->frames[r->s.steps] = r->s;

    pthread_mutex_unlock(&r->mutex);

    return true;
}

// Read the current race data safely
void race_snapshot(Race *r, Snapshot *s)
{
    if (r->initialized)
        pthread_mutex_lock(&r->mutex);

    *s = r->s;

    if (r->initialized)
        pthread_mutex_unlock(&r->mutex);
}

// Stop the race
void stop_race(Race *r)
{
    if (!r->initialized)
        return;

    pthread_mutex_lock(&r->mutex);

    if (!r->stop)
    {
        r->stop = true;
        r->s.stopped = !r->s.done;

        if (r->s.current >= 0)
            finish_turn(r);

        event(r, -1,
              r->s.stopped ? "Race stopped" : "Shutdown");

        // Wake all waiting threads
        for (int i = 0; i < r->s.count; i++)
        {
            pthread_cond_broadcast(&r->wake[i]);
        }

        pthread_cond_broadcast(&r->weather_wake);
        pthread_cond_broadcast(&r->ack);
    }

    pthread_mutex_unlock(&r->mutex);
}

// Join threads and destroy synchronization objects
void cleanup_race(Race *r)
{
    if (!r->initialized)
        return;

    stop_race(r);

    int cars = r->s.created -
               (r->weather_created ? 1 : 0);

    // Join car threads
    for (int i = 0; i < cars; i++)
    {
        if (!pthread_join(r->s.cars[i].thread, NULL))
        {
            r->s.joined++;

            event(r, i, "Car thread joined");
        }
    }

    // Join weather thread
    if (r->weather_created &&
        !pthread_join(r->weather_thread, NULL))
    {
        r->s.joined++;

        event(r, -1, "Weather thread joined");
    }

    // Destroy condition variables
    for (int i = 0; i < r->s.count; i++)
    {
        pthread_cond_destroy(&r->wake[i]);
    }

    pthread_cond_destroy(&r->weather_wake);
    pthread_cond_destroy(&r->ack);

    pthread_mutex_destroy(&r->mutex);

    r->initialized = false;
}

// Release race memory
void race_free(Race *r)
{
    cleanup_race(r);

    free(r->history);
    free(r->events);
    free(r->frames);

    r->history = NULL;
    r->events = NULL;
    r->frames = NULL;
}

// Export race results to CSV files
int export_results(const Race *r, const char *prefix)
{
    char path[256];

    snprintf(path, sizeof path,
             "%s-results.csv", prefix);

    FILE *f = fopen(path, "w");

    if (!f)
        return -1;

    fprintf(f,
            "id,name,rank,position,turns,"
            "completion,waiting,boosts,breakdowns\n");

    for (int i = 0; i < r->s.count; i++)
    {
        const Car *c = &r->s.cars[i];

        fprintf(f, "%d,%s,%d,%d,%d,%d,%d,%d,%d\n",
                i + 1,
                r->config.name[i],
                c->rank,
                c->position,
                c->turns,
                c->completion,
                c->waiting,
                c->boosts,
                c->breakdowns);
    }

    fclose(f);

    // Export events
    snprintf(path, sizeof path,
             "%s-events.csv", prefix);

    f = fopen(path, "w");

    if (!f)
        return -1;

    fprintf(f, "step,car,event\n");

    for (int i = 0; i < r->s.event_count; i++)
    {
        fprintf(f, "%d,%d,\"%s\"\n",
                r->events[i].step,
                r->events[i].car + 1,
                r->events[i].text);
    }

    fclose(f);

    // Export scheduling history
    snprintf(path, sizeof path,
             "%s-turns.csv", prefix);

    f = fopen(path, "w");

    if (!f)
        return -1;

    fprintf(f, "car,start,end,from,to,cycle\n");

    for (int i = 0; i < r->s.history_count; i++)
    {
        Turn t = r->history[i];

        fprintf(f, "%d,%d,%d,%d,%d,%d\n",
                t.car + 1,
                t.start,
                t.end,
                t.from,
                t.to,
                t.cycle);
    }

    return fclose(f);
}

// Display the race in the terminal
void race_print(const Config *c, const Snapshot *s)
{
    printf("cycle=%d turn=%d step=%d weather=%s\n",
           s->cycle,
           s->turn,
           s->steps,
           weather_name(s->weather));

    for (int i = 0; i < s->count; i++)
    {
        const Car *a = &s->cars[i];

        printf("%-10s [", c->name[i]);

        for (int j = 0; j < 20; j++)
        {
            putchar(j < a->position * 20 / s->distance
                    ? '#' : '.');
        }

        printf("] %3d/%d %-8s turns=%d rank=%d\n",
               a->position,
               s->distance,
               state_name(a->state),
               a->turns,
               a->rank);
    }
}
