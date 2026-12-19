/*
 * rules.c - 检修规则、消防应急规则及其菜单
 * 负责人：成员 C
 */
#include "elevator.h"
#include <stdio.h>

int rules_enter_maintenance(int elevator_id)
{
    Elevator *e;
    char name[8];

    if (elevator_id < 0 || elevator_id >= ELEVATOR_COUNT) {
        printf("Invalid elevator.\n");
        return 0;
    }
    e = &g_sim.elevators[elevator_id];
    ui_elevator_name(e->id, name, sizeof(name));
    if (e->state == ELEV_MAINTENANCE) {
        printf("%s is already in maintenance.\n", name);
        return 0;
    }
    if (e->state != ELEV_IDLE) {
        printf("%s cannot enter maintenance while its state is %s.\n",
               name, elevator_state_name(e->state));
        log_event("MAINT_DENIED %s state=%s", name, elevator_state_name(e->state));
        return 0;
    }
    if (e->load != 0) {
        printf("%s is not empty and cannot enter maintenance.\n", name);
        log_event("MAINT_DENIED %s load=%d", name, e->load);
        return 0;
    }
    if (e->isFire && g_sim.fireMode) {
        printf("Fire elevator %s cannot enter maintenance while fire mode is active.\n", name);
        log_event("MAINT_DENIED %s fire mode is active", name);
        return 0;
    }
    e->state = ELEV_MAINTENANCE;
    e->pickupFloor = 0;
    e->tripDir = 0;
    log_event("MAINT_ENTER %s floor=%d", name, e->floor);
    printf("%s is now in maintenance at floor %d.\n", name, e->floor);
    return 1;
}

int rules_exit_maintenance(int elevator_id)
{
    Elevator *e;
    char name[8];

    if (elevator_id < 0 || elevator_id >= ELEVATOR_COUNT) {
        printf("Invalid elevator.\n");
        return 0;
    }
    e = &g_sim.elevators[elevator_id];
    ui_elevator_name(e->id, name, sizeof(name));
    if (e->state != ELEV_MAINTENANCE) {
        printf("%s is not in maintenance.\n", name);
        return 0;
    }
    e->state = ELEV_IDLE;
    e->pickupFloor = 0;
    e->tripDir = 0;
    log_event("MAINT_EXIT %s floor=%d", name, e->floor);
    printf("%s left maintenance and is idle at floor %d.\n", name, e->floor);
    return 1;
}

int rules_fire_start(void)
{
    Elevator *fire = &g_sim.elevators[FIRE_ELEVATOR_ID];

    if (g_sim.fireMode) {
        printf("Fire mode is already active.\n");
        return 0;
    }
    if (fire->state == ELEV_MAINTENANCE) {
        printf("C5 is in maintenance. Exit maintenance before starting fire mode.\n");
        log_event("FIRE_START_DENIED C5 is in maintenance");
        return 0;
    }
    g_sim.fireMode = 1;
    log_event("FIRE_START C5");
    printf("Fire mode is ON.\n");
    printf("C5 will finish its current trip, then serve rescue calls only.\n");
    printf("Add rescue calls from Request management option 2.\n");
    return 1;
}

int rules_fire_end(void)
{
    Elevator *fire = &g_sim.elevators[FIRE_ELEVATOR_ID];
    int i;
    int unresolved = 0;

    if (!g_sim.fireMode) {
        printf("Fire mode is not active.\n");
        return 0;
    }
    if (fire->state != ELEV_IDLE) {
        printf("C5 is still %s. Wait until C5 is idle before ending fire mode.\n",
               elevator_state_name(fire->state));
        log_event("FIRE_END_DENIED C5 state=%s", elevator_state_name(fire->state));
        return 0;
    }
    for (i = 0; i < g_sim.callCount; i++) {
        Call *c = &g_sim.calls[i];
        if (c->kind == CALL_RESCUE && c->status != CALL_DONE) {
            unresolved++;
        }
    }
    if (unresolved > 0) {
        printf("Fire mode cannot end: %d rescue call(s) are still waiting or onboard.\n",
               unresolved);
        log_event("FIRE_END_DENIED unresolved=%d", unresolved);
        return 0;
    }
    g_sim.fireMode = 0;
    log_event("FIRE_END C5");
    printf("Fire mode is OFF. C5 returns to normal zone C duty.\n");
    return 1;
}

void rules_maintenance_menu(void)
{
    long choice;
    long index;
    int elevator_id;

    while (!ui_eof()) {
        printf("\n---------- Maintenance management ----------\n");
        printf("1. Enter maintenance\n");
        printf("2. Exit maintenance\n");
        printf("3. Show elevator status\n");
        printf("0. Back\n");
        if (!ui_read_int("Select: ", 0, 3, &choice)) {
            return;
        }
        switch ((int)choice) {
            case 0:
                return;
            case 1:
                if (!ui_read_int("Elevator number (1-20, A1=1, A2=2, ..., D5=20): ", 1, ELEVATOR_COUNT, &index)) {
                    return;
                }
                elevator_id = (int)index - 1;
                rules_enter_maintenance(elevator_id);
                break;
            case 2:
                if (!ui_read_int("Elevator number (1-20, A1=1, A2=2, ..., D5=20): ", 1, ELEVATOR_COUNT, &index)) {
                    return;
                }
                elevator_id = (int)index - 1;
                rules_exit_maintenance(elevator_id);
                break;
            case 3:
                elevator_print_status();
                break;
            default:
                break;
        }
    }
}

void rules_fire_menu(void)
{
    long choice;
    Elevator *fire;
    char clock_text[16];

    while (!ui_eof()) {
        fire = &g_sim.elevators[FIRE_ELEVATOR_ID];
        sim_format_clock(g_sim.nowTick, clock_text, sizeof(clock_text));
        printf("\n---------- Fire emergency management ----------\n");
        printf("Time: %s | Fire mode: %s\n", clock_text, g_sim.fireMode ? "ON" : "OFF");
        printf("C5: floor %d, state %s, load %d/%d\n",
               fire->floor, elevator_state_name(fire->state), fire->load, fire->capacity);
        printf("1. Start fire mode\n");
        printf("2. End fire mode\n");
        printf("3. Show elevator status\n");
        printf("0. Back\n");
        if (!ui_read_int("Select: ", 0, 3, &choice)) {
            return;
        }
        switch ((int)choice) {
            case 0:
                return;
            case 1:
                rules_fire_start();
                break;
            case 2:
                rules_fire_end();
                break;
            case 3:
                elevator_print_status();
                break;
            default:
                break;
        }
    }
}
