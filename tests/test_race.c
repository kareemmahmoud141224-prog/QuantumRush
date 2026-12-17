#include "race.h"
#include <stdio.h>
#include <assert.h>

// Create a small race for testing
static Config reference_config(void)
{
    Config c = default_config();

    c.count = 3;
    c.distance = 12;
    c.quantum = 2;

    for (int i = 0; i < 3; i++)
    {
        c.speed[i] = 3 - i;
        snprintf(c.name[i], NAME_LEN, "%c", 'A' + i);
    }

    return c;
}

// Test the normal Round-Robin race
static void test_normal(void)
{
    Config c = reference_config();
    Race r;

    assert(race_init(&r, &c) == 0);

    int order[] = {0, 1, 2, 0, 1, 2, 1, 2, 2, 2, 2};

    while (round_robin_scheduler(&r))
    {
    }

    assert(r.s.winner == 0);
    assert(r.s.turn == 11);
    assert(r.s.steps == 22);
    assert(r.s.history_count == 11);

    for (int i = 0; i < 11; i++)
    {
        assert(r.history[i].car == order[i]);
    }

    for (int i = 0; i < 3; i++)
    {
        assert(r.s.cars[i].position == 12);
        assert(r.s.cars[i].rank == i + 1);
    }

    cleanup_race(&r);

    assert(r.s.joined == 3);

    race_free(&r);

    printf("[PASS] Normal race\n");
    printf("[PASS] Early car completion\n");
    printf("[PASS] Thread cleanup\n");
}

// Test different time quantum values
static void test_quantum(void)
{
    int quantum[] = {1, 2, 4, 8};
    int turns[] = {22, 11, 6, 4};

    for (int i = 0; i < 4; i++)
    {
        Config c = reference_config();
        Race r;

        c.quantum = quantum[i];

        assert(race_init(&r, &c) == 0);

        while (round_robin_scheduler(&r))
        {
        }

        assert(r.s.turn == turns[i]);
        assert(r.s.steps == 22);

        race_free(&r);
    }

    printf("[PASS] Different time quantum\n");
}

// Check that only one car moves per step
static void test_synchronization(void)
{
    Config c = reference_config();
    Race r;
    Snapshot before, after;

    assert(race_init(&r, &c) == 0);

    race_snapshot(&r, &before);

    while (round_robin_scheduler(&r))
    {
        race_snapshot(&r, &after);

        int moved = 0;
        int running = 0;

        for (int i = 0; i < c.count; i++)
        {
            if (after.cars[i].position !=
                before.cars[i].position)
            {
                moved++;

                assert(before.cars[i].state != FINISHED);
                assert(after.cars[i].position >
                       before.cars[i].position);

                assert(after.cars[i].position <= c.distance);
            }

            if (after.cars[i].state == RUNNING)
                running++;
        }

        assert(moved == 1);
        assert(running <= 1);
        assert(after.steps == before.steps + 1);

        before = after;
    }

    race_free(&r);

    printf("[PASS] Shared data and synchronization\n");
}

// Test stopping a race before completion
static void test_termination(void)
{
    Config c = reference_config();
    Race r;

    assert(race_init(&r, &c) == 0);

    assert(round_robin_scheduler(&r));

    stop_race(&r);

    int steps = r.s.steps;

    assert(r.s.stopped);
    assert(!round_robin_scheduler(&r));
    assert(r.s.steps == steps);

    cleanup_race(&r);

    assert(r.s.joined == r.s.created);

    race_free(&r);

    printf("[PASS] Race termination\n");
}

// Test invalid configuration values
static void test_invalid(void)
{
    Config c = default_config();

    c.quantum = 0;
    assert(validate_config(&c) != NULL);

    c = default_config();
    c.count = 2;
    assert(validate_config(&c) != NULL);

    c = default_config();
    c.count = 9;
    assert(validate_config(&c) != NULL);

    c = default_config();
    c.distance = 0;
    assert(validate_config(&c) != NULL);

    printf("[PASS] Invalid configuration\n");
}

// Test 100 races with different settings
static void test_stress(void)
{
    for (int i = 0; i < 100; i++)
    {
        Config c = default_config();
        Race r;

        c.count = 3 + i % 6;
        c.quantum = 1 + i % 32;
        c.distance = 20 + i;
        c.seed = 233 + i;

        c.weather = true;
        c.obstacles = true;
        c.boosts = true;
        c.random = true;

        assert(race_init(&r, &c) == 0);

        while (round_robin_scheduler(&r))
        {
        }

        assert(r.s.finished == c.count);

        for (int j = 0; j < c.count; j++)
        {
            assert(r.s.cars[j].position == c.distance);
            assert(r.s.cars[j].state == FINISHED);
        }

        cleanup_race(&r);

        assert(r.s.joined == r.s.created);

        race_free(&r);
    }

    printf("[PASS] 100 stress test races\n");
}

// Run all tests
int main(void)
{
    printf("======= QUANTUM RUSH TESTS =======\n\n");

    test_normal();
    test_quantum();
    test_synchronization();
    test_termination();
    test_invalid();
    test_stress();

    printf("\nALL TESTS PASSED\n");

    return 0;
}
