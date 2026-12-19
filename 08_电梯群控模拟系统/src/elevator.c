/*
 * elevator.c - 电梯移动、上下客与状态显示
 * 负责人：成员 B
 */
#include "elevator.h"
#include <stdio.h>

const char *elevator_state_name(int state)
{
    switch (state) {
        case ELEV_IDLE: return "IDLE";
        case ELEV_TO_PICKUP: return "TO_PICKUP";
        case ELEV_IN_SERVICE: return "IN_SERVICE";
        case ELEV_MAINTENANCE: return "MAINTENANCE";
        default: return "UNKNOWN";
    }
}

/* 让已预约给本梯的请求在接客楼层上车。 */
static int board_reserved(Elevator *e)
{
    int i;
    int count = 0;
    char name[8];

    ui_elevator_name(e->id, name, sizeof(name));
    for (i = 0; i < g_sim.callCount; i++) {
        Call *c = &g_sim.calls[i];
        if (c->status != CALL_WAITING || c->assignedElev != e->id) {
            continue;
        }
        if (e->load + c->passengers > e->capacity) {
            log_event("ERROR %s reserved call %d does not fit; call stays waiting", name, c->id);
            continue;
        }
        c->status = CALL_BOARDED;
        c->pickupTick = g_sim.nowTick;
        e->load += c->passengers;
        count++;
        log_event("BOARD %s call=%d pax=%d load=%d", name, c->id, c->passengers, e->load);
    }
    return count;
}

/* 判断运行中的电梯能否沿途接客。 */
static int can_board_opportunistic(const Elevator *e)
{
    if (e->fullAlarmTicks > 0) {
        return 0;
    }
    if (e->load >= e->capacity) {
        return 0;
    }
    if (e->tripDir == 0) {
        return 0;
    }
    if (e->isFire && g_sim.fireMode) {
        return 0;
    }
    if (dispatch_hold_active(e->zone, e->floor, e->tripDir)) {
        return 0;
    }
    return 1;
}

/* 在当前楼层按运行方向接上未预约的普通请求。 */
static int board_opportunistic(Elevator *e)
{
    int i;
    int count = 0;
    char name[8];

    if (!can_board_opportunistic(e)) {
        return 0;
    }
    ui_elevator_name(e->id, name, sizeof(name));
    for (i = 0; i < g_sim.callCount; i++) {
        Call *c = &g_sim.calls[i];
        if (c->kind != CALL_NORMAL) {
            continue;
        }
        if (c->status != CALL_WAITING || c->assignedElev != -1) {
            continue;
        }
        if (c->zone != e->zone) {
            continue;
        }
        if (c->origin != e->floor || c->direction != e->tripDir) {
            continue;
        }
        if (e->load + c->passengers > e->capacity) {
            break;
        }
        c->status = CALL_BOARDED;
        c->assignedElev = e->id;
        c->pickupTick = g_sim.nowTick;
        e->load += c->passengers;
        count++;
        log_event("BOARD_ON_ROUTE %s call=%d pax=%d load=%d", name, c->id, c->passengers, e->load);
        if (e->load >= e->capacity) {
            break;
        }
    }
    if (count > 0) {
        dispatch_note_normal_boarding(e->zone, e->floor, e->tripDir);
    }
    return count;
}

/* 送达所有目的楼层为当前楼层的在梯请求。 */
static void unload_at_floor(Elevator *e)
{
    int i;
    char name[8];

    ui_elevator_name(e->id, name, sizeof(name));
    for (i = 0; i < g_sim.callCount; i++) {
        Call *c = &g_sim.calls[i];
        if (c->status != CALL_BOARDED || c->assignedElev != e->id) {
            continue;
        }
        if (c->dest != e->floor) {
            continue;
        }
        c->status = CALL_DONE;
        c->finishTick = g_sim.nowTick;
        e->load -= c->passengers;
        if (e->load < 0) {
            log_event("ERROR %s load became negative at call %d", name, c->id);
            e->load = 0;
        }
        log_event("ALIGHT %s call=%d pax=%d load=%d", name, c->id, c->passengers, e->load);
    }
}

/* 载客数首次达到容量时启动满载报警。 */
static void check_full_alarm(Elevator *e, int was_full)
{
    char name[8];

    if (e->load == e->capacity && !was_full) {
        e->fullAlarmTicks = FULL_ALARM_TICKS;
        g_sim.fullAlarmCount++;
        ui_elevator_name(e->id, name, sizeof(name));
        log_event("FULL_LOAD %s alarm=%ds", name, FULL_ALARM_TICKS * TICK_SECONDS);
    }
}

/* 按一个 tick 更新一台电梯。 */
static void update_one(Elevator *e)
{
    int next_floor;
    int was_full;
    char name[8];

    if (e->state == ELEV_TO_PICKUP) {
        if (e->pickupFloor < 1 || e->pickupFloor > FLOOR_COUNT) {
            ui_elevator_name(e->id, name, sizeof(name));
            log_event("ERROR %s has an invalid pickup floor", name);
            e->state = ELEV_IDLE;
            e->tripDir = 0;
            return;
        }
        if (e->floor < e->pickupFloor) {
            e->floor++;
        } else if (e->floor > e->pickupFloor) {
            e->floor--;
        }
        if (e->floor == e->pickupFloor) {
            was_full = (e->load == e->capacity) ? 1 : 0;
            board_reserved(e);
            board_opportunistic(e);
            if (e->load > 0) {
                e->state = ELEV_IN_SERVICE;
                check_full_alarm(e, was_full);
            } else {
                e->state = ELEV_IDLE;
                e->tripDir = 0;
                ui_elevator_name(e->id, name, sizeof(name));
                log_event("ERROR %s reached pickup floor with no call", name);
            }
        }
        return;
    }

    if (e->state == ELEV_IN_SERVICE) {
        next_floor = e->floor + e->tripDir;
        if (next_floor < 1 || next_floor > FLOOR_COUNT) {
            ui_elevator_name(e->id, name, sizeof(name));
            log_event("ERROR %s trip would leave the building", name);
            e->state = ELEV_IDLE;
            e->tripDir = 0;
            return;
        }
        e->floor = next_floor;
        unload_at_floor(e);
        was_full = (e->load == e->capacity) ? 1 : 0;
        board_opportunistic(e);
        check_full_alarm(e, was_full);
        if (e->load <= 0) {
            e->load = 0;
            e->state = ELEV_IDLE;
            e->tripDir = 0;
            ui_elevator_name(e->id, name, sizeof(name));
            log_event("TRIP_DONE %s floor=%d", name, e->floor);
        }
    }
}

void elevator_update_all(void)
{
    int i;

    for (i = 0; i < ELEVATOR_COUNT; i++) {
        update_one(&g_sim.elevators[i]);
    }
}

void elevator_print_status(void)
{
    int z;
    int j;
    char clock_text[16];
    char name[8];
    char extra[24];

    sim_format_clock(g_sim.nowTick, clock_text, sizeof(clock_text));
    printf("\n================ Elevator Status at %s ================\n", clock_text);
    printf("Fire mode: %s | Fire elevator: C5\n", g_sim.fireMode ? "ON" : "OFF");
    for (z = 0; z < ZONE_COUNT; z++) {
        printf("Zone %c:\n", ui_zone_name(z)[0]);
        for (j = 0; j < ELEVATORS_PER_ZONE; j++) {
            Elevator *e = &g_sim.elevators[z * ELEVATORS_PER_ZONE + j];
            ui_elevator_name(e->id, name, sizeof(name));
            extra[0] = '\0';
            if (e->state == ELEV_TO_PICKUP) {
                snprintf(extra, sizeof(extra), "target=F%02d", e->pickupFloor);
            } else if (e->state == ELEV_IN_SERVICE) {
                snprintf(extra, sizeof(extra), "trip=%s", e->tripDir > 0 ? "up" : "down");
            } else if (e->state == ELEV_MAINTENANCE) {
                snprintf(extra, sizeof(extra), "out of service");
            }
            printf("  %-2s floor=%02d state=%-11s load=%2d/%2d alarm=%2ds %-14s %s%s\n",
                   name, e->floor, elevator_state_name(e->state), e->load, e->capacity,
                   e->fullAlarmTicks * TICK_SECONDS, extra,
                   e->isFire ? (g_sim.fireMode ? "[FIRE-RESCUE]" : "[FIRE]") : "",
                   (e->isFire && g_sim.fireMode && e->state != ELEV_MAINTENANCE)
                       ? (e->state == ELEV_IDLE ? " ready-for-rescue" : " finishing-current-trip")
                       : "");
        }
    }
}
