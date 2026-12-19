/*
 * stats.c - 对模拟状态进行只读审计统计
 * 负责人：成员 C
 */
#include "elevator.h"
#include <stdio.h>

typedef struct {
    int total;
    int waiting;
    int onboard;
    int done;
    int delivered_pax;
    int picked_up;
    long wait_ticks;
    long max_wait_ticks;
} KindStats;

static void print_kind_row(const char *label, const KindStats *s)
{
    double avg_wait = 0.0;
    long max_wait = s->max_wait_ticks * TICK_SECONDS;

    if (s->picked_up > 0) {
        avg_wait = (double)s->wait_ticks * TICK_SECONDS / s->picked_up;
    }
    printf("%-8s %6d %7d %7d %6d %10d %12.1f %12ld\n",
           label, s->total, s->waiting, s->onboard, s->done,
           s->delivered_pax, avg_wait, max_wait);
}

void stats_print(void)
{
    KindStats st[2];
    KindStats all;
    int i;
    int k;
    int state_count[4];
    long total_busy = 0;
    long possible = g_sim.nowTick * ELEVATOR_COUNT;
    double utilization = 0.0;
    char clock_text[16];

    for (k = 0; k < 2; k++) {
        st[k].total = 0;
        st[k].waiting = 0;
        st[k].onboard = 0;
        st[k].done = 0;
        st[k].delivered_pax = 0;
        st[k].picked_up = 0;
        st[k].wait_ticks = 0;
        st[k].max_wait_ticks = 0;
    }
    for (i = 0; i < g_sim.callCount; i++) {
        Call *c = &g_sim.calls[i];
        KindStats *s;

        if (c->kind != CALL_NORMAL && c->kind != CALL_RESCUE) {
            continue;
        }
        s = &st[c->kind];
        s->total++;
        if (c->status == CALL_WAITING) {
            s->waiting++;
        } else if (c->status == CALL_BOARDED) {
            s->onboard++;
        } else if (c->status == CALL_DONE) {
            s->done++;
            s->delivered_pax += c->passengers;
        }
        if (c->status == CALL_BOARDED || c->status == CALL_DONE) {
            long wait = c->pickupTick - c->arriveTick;
            if (wait < 0) {
                wait = 0;
            }
            s->picked_up++;
            s->wait_ticks += wait;
            if (wait > s->max_wait_ticks) {
                s->max_wait_ticks = wait;
            }
        }
    }
    all.total = st[0].total + st[1].total;
    all.waiting = st[0].waiting + st[1].waiting;
    all.onboard = st[0].onboard + st[1].onboard;
    all.done = st[0].done + st[1].done;
    all.delivered_pax = st[0].delivered_pax + st[1].delivered_pax;
    all.picked_up = st[0].picked_up + st[1].picked_up;
    all.wait_ticks = st[0].wait_ticks + st[1].wait_ticks;
    all.max_wait_ticks = (st[0].max_wait_ticks > st[1].max_wait_ticks)
                             ? st[0].max_wait_ticks : st[1].max_wait_ticks;

    for (k = 0; k < 4; k++) {
        state_count[k] = 0;
    }
    for (i = 0; i < ELEVATOR_COUNT; i++) {
        Elevator *e = &g_sim.elevators[i];
        total_busy += e->busyTicks;
        if (e->state >= ELEV_IDLE && e->state <= ELEV_MAINTENANCE) {
            state_count[e->state]++;
        }
    }
    if (possible > 0) {
        utilization = (double)total_busy * 100.0 / possible;
    }
    sim_format_clock(g_sim.nowTick, clock_text, sizeof(clock_text));

    printf("\n==================== Audit Statistics at %s ====================\n", clock_text);
    printf("Fire mode: %s | Simulation ticks: %ld\n", g_sim.fireMode ? "ON" : "OFF", g_sim.nowTick);
    printf("\n%-8s %6s %7s %7s %6s %10s %12s %12s\n",
           "Kind", "Total", "Waiting", "Onboard", "Done", "PaxDone", "AvgWait(s)", "MaxWait(s)");
    print_kind_row("Normal", &st[CALL_NORMAL]);
    print_kind_row("Rescue", &st[CALL_RESCUE]);
    print_kind_row("All", &all);
    printf("\nOperation statistics:\n");
    printf("  Elevator utilization : %.2f%% (%ld busy ticks / %ld possible ticks)\n",
           utilization, total_busy, possible);
    printf("  Empty runs           : %ld\n", g_sim.emptyRuns);
    printf("  Empty travel floors  : %ld\n", g_sim.emptyFloors);
    printf("  Full-load alarms     : %ld\n", g_sim.fullAlarmCount);
    printf("  Elevator states      : IDLE=%d, TO_PICKUP=%d, IN_SERVICE=%d, MAINTENANCE=%d\n",
           state_count[ELEV_IDLE], state_count[ELEV_TO_PICKUP],
           state_count[ELEV_IN_SERVICE], state_count[ELEV_MAINTENANCE]);
    printf("\nNotes:\n");
    printf("- Waiting includes reserved calls that have not boarded yet.\n");
    printf("- Average and maximum waits use calls already picked up (onboard or done).\n");
    printf("- Wait time = (pickup tick - arrival tick) * %d s.\n", TICK_SECONDS);
    printf("- Utilization = sum of elevator busy ticks / (%ld ticks * %d elevators).\n",
           g_sim.nowTick, ELEVATOR_COUNT);
    printf("- Busy means the elevator ended a tick in TO_PICKUP or IN_SERVICE.\n");
}
