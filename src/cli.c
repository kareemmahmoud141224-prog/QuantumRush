#include "race.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <limits.h>

// Convert text input to an integer
static int number(const char *s)
{
    char *e;
    errno = 0;

    long x = strtol(s, &e, 10);

    if (errno || !*s || *e ||
        x < INT_MIN || x > INT_MAX)
    {
        fprintf(stderr, "Invalid number: %s\n", s);
        exit(2);
    }

    return (int)x;
}

int main(int argc, char **argv)
{
    Config c = default_config();
    bool quiet = false;

    // Read race settings
    for (int i = 1; i < argc; i++)
    {
        if (!strcmp(argv[i], "--reference"))
        {
            c = default_config();

            c.count = 3;
            c.distance = 12;
            c.quantum = 2;

            for (int j = 0; j < 3; j++)
            {
                c.speed[j] = 3 - j;
                snprintf(c.name[j], NAME_LEN, "%c", 'A' + j);
            }
        }
        else if (!strcmp(argv[i], "--bonus"))
        {
            c.weather = true;
            c.obstacles = true;
            c.boosts = true;
            c.random = true;
        }
        else if (!strcmp(argv[i], "--quiet"))
        {
            quiet = true;
        }
        else if (i + 1 < argc && !strcmp(argv[i], "--cars"))
        {
            c.count = number(argv[++i]);
        }
        else if (i + 1 < argc && !strcmp(argv[i], "--quantum"))
        {
            c.quantum = number(argv[++i]);
        }
        else if (i + 1 < argc && !strcmp(argv[i], "--distance"))
        {
            c.distance = number(argv[++i]);
        }
        else if (i + 1 < argc && !strcmp(argv[i], "--seed"))
        {
            c.seed = (uint32_t)number(argv[++i]);
        }
        else
        {
            fprintf(stderr, "Invalid argument: %s\n", argv[i]);
            return 2;
        }
    }

    // Check race settings
    const char *error = validate_config(&c);

    if (error)
    {
        fprintf(stderr, "%s\n", error);
        return 2;
    }

    // Initialize the race
    Race r;

    if (race_init(&r, &c))
    {
        fprintf(stderr, "Could not initialize race\n");
        return 1;
    }

    printf("========== QUANTUM RUSH ==========\n");
    printf("Cars: %d\n", c.count);
    printf("Distance: %d units\n", c.distance);
    printf("Quantum: %d steps\n", c.quantum);
    printf("Seed: %u\n", c.seed);
    printf("Weather: %d\n", c.weather);
    printf("Obstacles: %d\n", c.obstacles);
    printf("Boosts: %d\n", c.boosts);
    printf("Random events: %d\n", c.random);

    for (int i = 0; i < c.count; i++)
    {
        printf("%s speed=%d\n", c.name[i], c.speed[i]);
    }

    race_print(&c, &r.s);

    int last = 0;
    bool winner_announced = false;

    // Run the Round-Robin scheduler
    while (round_robin_scheduler(&r))
    {
        if (!winner_announced && r.s.winner >= 0)
        {
            printf("FIRST FINISHER: #%d %s\n",
                   r.s.winner + 1,
                   c.name[r.s.winner]);

            winner_announced = true;
        }

        if (r.s.history_count != last)
        {
            Turn t = r.history[last++];

            if (!quiet)
            {
                printf("TURN %d: %s %d -> %d (%d steps)\n",
                       last,
                       c.name[t.car],
                       t.from,
                       t.to,
                       t.end - t.start);

                race_print(&c, &r.s);
            }
        }
    }

    // Join threads and display final results
    cleanup_race(&r);

    printf("\n========== RACE RESULTS ==========\n");

    if (r.s.winner >= 0)
    {
        printf("Winner: %s\n", c.name[r.s.winner]);
    }

    printf("Total steps: %d\n", r.s.steps);
    printf("Total turns: %d\n", r.s.turn);
    printf("Joined threads: %d/%d\n",
           r.s.joined, r.s.created);

    race_print(&c, &r.s);

    // Export results and release memory
    int rc = export_results(&r, "race");

    race_free(&r);

    return rc ? 1 : 0;
}
