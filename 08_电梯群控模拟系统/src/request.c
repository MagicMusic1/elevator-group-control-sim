/*
 * request.c - 请求的创建、校验与列表显示
 * 负责人：成员 A
 */
#include "elevator.h"
#include <stdio.h>

/* 校验普通或救援请求的路线和乘客人数。 */
static int validate_route(int origin, int dest, int passengers)
{
    if (origin < 1 || origin > FLOOR_COUNT) {
        printf("Origin floor must be between 1 and %d.\n", FLOOR_COUNT);
        return 0;
    }
    if (dest < 1 || dest > FLOOR_COUNT) {
        printf("Destination floor must be between 1 and %d.\n", FLOOR_COUNT);
        return 0;
    }
    if (origin == dest) {
        printf("Origin and destination floors must be different.\n");
        return 0;
    }
    if (passengers < 1 || passengers > ELEVATOR_CAPACITY) {
        printf("Passengers must be between 1 and %d.\n", ELEVATOR_CAPACITY);
        return 0;
    }
    return 1;
}

/* 完成所有校验后新增请求：成功返回新编号，请求表已满返回 -1。 */
static int add_call(int kind, int zone, int origin, int dest, int passengers)
{
    Call *c;

    if (g_sim.callCount >= MAX_CALLS) {
        printf("The call table is full (%d records). Save or start a new simulation.\n", MAX_CALLS);
        return -1;
    }
    c = &g_sim.calls[g_sim.callCount];
    c->id = g_sim.nextCallId++;
    c->kind = kind;
    c->zone = zone;
    c->origin = origin;
    c->dest = dest;
    c->direction = (dest > origin) ? 1 : -1;
    c->passengers = passengers;
    c->arriveTick = g_sim.nowTick;
    c->pickupTick = 0;
    c->finishTick = 0;
    c->status = CALL_WAITING;
    c->assignedElev = -1;
    g_sim.callCount++;

    if (kind == CALL_NORMAL) {
        log_event("CALL_ADD id=%d normal zone=%c %d->%d pax=%d",
                  c->id, ui_zone_name(zone)[0], origin, dest, passengers);
    } else {
        log_event("CALL_ADD id=%d rescue zone=%c %d->%d pax=%d",
                  c->id, ui_zone_name(zone)[0], origin, dest, passengers);
    }
    return c->id;
}

/* 对外接口：在 0..3 区新增一条普通请求。 */
int request_add_normal(int zone, int origin, int dest, int passengers)
{
    if (zone < 0 || zone >= ZONE_COUNT) {
        printf("Zone must be A, B, C, or D.\n");
        return -1;
    }
    if (!validate_route(origin, dest, passengers)) {
        return -1;
    }
    return add_call(CALL_NORMAL, zone, origin, dest, passengers);
}

/* 对外接口：新增一条消防救援请求，仅在消防模式开启时允许。 */
int request_add_rescue(int origin, int dest, int passengers)
{
    if (!g_sim.fireMode) {
        printf("Rescue calls can only be added while fire mode is active.\n");
        return -1;
    }
    if (!validate_route(origin, dest, passengers)) {
        return -1;
    }
    return add_call(CALL_RESCUE, ZONE_TAG_C, origin, dest, passengers);
}

/* 按状态统计请求组数量；候梯数包括已预约但尚未上车的请求。 */
void request_get_counts(int *waiting, int *onboard, int *done)
{
    int i;
    int w = 0;
    int o = 0;
    int d = 0;

    for (i = 0; i < g_sim.callCount; i++) {
        switch (g_sim.calls[i].status) {
            case CALL_WAITING: w++; break;
            case CALL_BOARDED: o++; break;
            case CALL_DONE: d++; break;
            default: break;
        }
    }
    *waiting = w;
    *onboard = o;
    *done = d;
}

/* 打印活动请求（或全部请求）；等待时间按创建到上车的时长计算。 */
void request_print_list(int include_done)
{
    int i;
    int shown = 0;
    char route[16];
    char lift[8];
    char status[32];
    long wait_ticks;

    printf("\n%-4s %-7s %-4s %-7s %-4s %-14s %-5s %-8s\n",
           "ID", "Kind", "Zone", "Route", "Pax", "Status", "Lift", "Wait(s)");
    for (i = 0; i < g_sim.callCount; i++) {
        Call *c = &g_sim.calls[i];
        if (!include_done && c->status == CALL_DONE) {
            continue;
        }
        sprintf(route, "%2d->%2d", c->origin, c->dest);
        if (c->assignedElev >= 0) {
            ui_elevator_name(c->assignedElev, lift, sizeof(lift));
        } else {
            sprintf(lift, "-");
        }
        if (c->status == CALL_WAITING) {
            if (c->assignedElev >= 0) {
                sprintf(status, "WAIT(%s)", lift);
            } else {
                sprintf(status, "WAITING");
            }
        } else if (c->status == CALL_BOARDED) {
            sprintf(status, "ONBOARD(%s)", lift);
        } else {
            sprintf(status, "DONE");
        }
        if (c->pickupTick > 0) {
            wait_ticks = c->pickupTick - c->arriveTick;
        } else {
            wait_ticks = g_sim.nowTick - c->arriveTick;
        }
        if (wait_ticks < 0) {
            wait_ticks = 0;
        }
        printf("%-4d %-7s %-4c %-7s %-4d %-14s %-5s %-8ld\n",
               c->id, (c->kind == CALL_NORMAL) ? "NORMAL" : "RESCUE",
               ui_zone_name(c->zone)[0], route, c->passengers, status,
               (c->assignedElev >= 0) ? lift : "-", wait_ticks * TICK_SECONDS);
        shown++;
    }
    if (shown == 0) {
        printf("No calls to show.\n");
    }
}