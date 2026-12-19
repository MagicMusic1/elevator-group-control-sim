/*
 * dispatch.c - 群控派梯、高峰 30 秒保持与救援派梯
 * 负责人：成员 B
 */
#include "elevator.h"
#include <string.h>

/* 每个区/楼层/方向的普通请求汇总。 */
typedef struct {
    int pax[ZONE_COUNT][FLOOR_COUNT + 1][2];
    long oldest[ZONE_COUNT][FLOOR_COUNT + 1][2];
} LayerTable;

static int is_peak_tick(void)
{
    long second = (g_sim.nowTick * TICK_SECONDS) % 86400L;

    if (second >= 7L * 3600L && second < 8L * 3600L) {
        return 1;
    }
    if (second >= 11L * 3600L + 1800L && second < 13L * 3600L + 1800L) {
        return 1;
    }
    if (second >= 17L * 3600L && second < 18L * 3600L) {
        return 1;
    }
    return 0;
}

static int floor_distance(int a, int b)
{
    return (a > b) ? (a - b) : (b - a);
}

static const char *direction_name(int direction)
{
    return (direction > 0) ? "up" : "down";
}

/* 根据未分配的候梯普通请求构建分层表。 */
static void build_layer_table(LayerTable *t)
{
    int z;
    int f;
    int d;
    int i;

    memset(t->pax, 0, sizeof(t->pax));
    for (z = 0; z < ZONE_COUNT; z++) {
        for (f = 0; f <= FLOOR_COUNT; f++) {
            for (d = 0; d < 2; d++) {
                t->oldest[z][f][d] = -1;
            }
        }
    }
    for (i = 0; i < g_sim.callCount; i++) {
        const Call *c = &g_sim.calls[i];
        if (c->kind != CALL_NORMAL || c->status != CALL_WAITING) {
            continue;
        }
        if (c->assignedElev != -1) {
            continue;
        }
        if (c->zone < 0 || c->zone >= ZONE_COUNT) {
            continue;
        }
        if (c->origin < 1 || c->origin > FLOOR_COUNT) {
            continue;
        }
        if (c->direction != 1 && c->direction != -1) {
            continue;
        }
        z = c->zone;
        d = DIR_INDEX(c->direction);
        t->pax[z][c->origin][d] += c->passengers;
        if (t->oldest[z][c->origin][d] == -1 ||
            c->arriveTick < t->oldest[z][c->origin][d]) {
            t->oldest[z][c->origin][d] = c->arriveTick;
        }
    }
}

/* 批量预约后重新统计一个分层。 */
static void recompute_layer(LayerTable *t, int zone, int floor, int direction)
{
    int i;
    int idx = DIR_INDEX(direction);
    int pax = 0;
    long oldest = -1;

    for (i = 0; i < g_sim.callCount; i++) {
        const Call *c = &g_sim.calls[i];
        if (c->kind != CALL_NORMAL || c->status != CALL_WAITING || c->assignedElev != -1) {
            continue;
        }
        if (c->zone != zone || c->origin != floor || c->direction != direction) {
            continue;
        }
        pax += c->passengers;
        if (oldest == -1 || c->arriveTick < oldest) {
            oldest = c->arriveTick;
        }
    }
    t->pax[zone][floor][idx] = pax;
    t->oldest[zone][floor][idx] = oldest;
}

/* 候选优先级：更近、候梯人数更多、请求更早、楼层更低、上行优先。 */
static int candidate_better(int dist, int pax, long oldest, int floor, int direction,
                            int best_dist, int best_pax, long best_oldest,
                            int best_floor, int best_direction)
{
    if (dist != best_dist) {
        return dist < best_dist;
    }
    if (pax != best_pax) {
        return pax > best_pax;
    }
    if (oldest != best_oldest) {
        return oldest < best_oldest;
    }
    if (floor != best_floor) {
        return floor < best_floor;
    }
    return direction > best_direction;
}

/* 在本梯所在区选择一个楼层/方向。 */
static int choose_normal_target(const Elevator *e, const LayerTable *t,
                                int *floor_out, int *direction_out,
                                int *dist_out, int *pax_out, long *oldest_out)
{
    int f;
    int di;
    int found = 0;
    int best_floor = 0;
    int best_direction = 0;
    int best_dist = 0;
    int best_pax = 0;
    long best_oldest = 0;

    for (f = 1; f <= FLOOR_COUNT; f++) {
        for (di = 0; di < 2; di++) {
            int direction = (di == 1) ? 1 : -1;
            int pax = t->pax[e->zone][f][di];
            long oldest = t->oldest[e->zone][f][di];
            int dist = floor_distance(e->floor, f);

            if (pax <= 0) {
                continue;
            }
            if (dispatch_hold_active(e->zone, f, direction)) {
                continue;
            }
            if (!found ||
                candidate_better(dist, pax, oldest, f, direction,
                                 best_dist, best_pax, best_oldest,
                                 best_floor, best_direction)) {
                found = 1;
                best_floor = f;
                best_direction = direction;
                best_dist = dist;
                best_pax = pax;
                best_oldest = oldest;
            }
        }
    }
    if (found) {
        *floor_out = best_floor;
        *direction_out = best_direction;
        *dist_out = best_dist;
        *pax_out = best_pax;
        *oldest_out = best_oldest;
    }
    return found;
}

/* 在一个区内选择最优的（空闲电梯，分层）组合。 */
static int plan_normal_dispatch(const LayerTable *t, int zone, int *index_out,
                                int *floor_out, int *direction_out)
{
    int j;
    int found = 0;
    int best_index = 0;
    int best_floor = 0;
    int best_direction = 0;
    int best_dist = 0;
    int best_pax = 0;
    long best_oldest = 0;

    for (j = 0; j < ELEVATORS_PER_ZONE; j++) {
        Elevator *e = &g_sim.elevators[zone * ELEVATORS_PER_ZONE + j];
        int floor;
        int direction;
        int dist;
        int pax;
        long oldest;
        int better = 0;

        if (e->state != ELEV_IDLE || e->fullAlarmTicks > 0) {
            continue;
        }
        if (e->isFire && g_sim.fireMode) {
            continue;
        }
        if (!choose_normal_target(e, t, &floor, &direction, &dist, &pax, &oldest)) {
            continue;
        }
        if (!found) {
            better = 1;
        } else if (candidate_better(dist, pax, oldest, floor, direction,
                                    best_dist, best_pax, best_oldest,
                                    best_floor, best_direction)) {
            better = 1;
        } else if (dist == best_dist && pax == best_pax && oldest == best_oldest &&
                   floor == best_floor && direction == best_direction &&
                   j < best_index) {
            better = 1;
        }
        if (better) {
            found = 1;
            best_index = j;
            best_floor = floor;
            best_direction = direction;
            best_dist = dist;
            best_pax = pax;
            best_oldest = oldest;
        }
    }
    if (found) {
        *index_out = best_index;
        *floor_out = best_floor;
        *direction_out = best_direction;
    }
    return found;
}

/* 按 FIFO 顺序预约同一楼层/方向的请求，直到载满或放不下下一条。 */
static int reserve_normal_batch(Elevator *e, int zone, int floor, int direction,
                                LayerTable *t, int *total_out)
{
    int i;
    int count = 0;
    int total = 0;
    char name[8];

    ui_elevator_name(e->id, name, sizeof(name));
    for (i = 0; i < g_sim.callCount; i++) {
        Call *c = &g_sim.calls[i];
        if (c->kind != CALL_NORMAL || c->status != CALL_WAITING || c->assignedElev != -1) {
            continue;
        }
        if (c->zone != zone || c->origin != floor || c->direction != direction) {
            continue;
        }
        if (total + c->passengers > e->capacity) {
            break;
        }
        c->assignedElev = e->id;
        total += c->passengers;
        count++;
        log_event("ASSIGN %s call=%d pax=%d", name, c->id, c->passengers);
        if (total >= e->capacity) {
            break;
        }
    }
    if (count > 0) {
        recompute_layer(t, zone, floor, direction);
    }
    *total_out = total;
    return count;
}

/* 普通批次上车后，续期或清除高峰保持。 */
static void after_normal_pickup(int zone, int floor, int direction, int remaining_pax)
{
    int idx = DIR_INDEX(direction);

    if (is_peak_tick() && remaining_pax >= HIGH_LOAD_THRESHOLD) {
        g_sim.holdUntil[zone][floor][idx] = g_sim.nowTick + HIGH_HOLD_TICKS;
        log_event("PEAK_HOLD zone=%c floor=F%02d dir=%s pax=%d untilTick=%ld",
                  ui_zone_name(zone)[0], floor, direction_name(direction),
                  remaining_pax, g_sim.holdUntil[zone][floor][idx]);
    } else {
        g_sim.holdUntil[zone][floor][idx] = 0L;
    }
}

/* 统计一个分层中未分配的普通候梯人数。 */
static int count_layer_waiting(int zone, int floor, int direction)
{
    int i;
    int pax = 0;

    for (i = 0; i < g_sim.callCount; i++) {
        const Call *c = &g_sim.calls[i];
        if (c->kind != CALL_NORMAL || c->status != CALL_WAITING || c->assignedElev != -1) {
            continue;
        }
        if (c->zone != zone || c->origin != floor || c->direction != direction) {
            continue;
        }
        pax += c->passengers;
    }
    return pax;
}

/* 消防模式：仅消防梯服务救援请求，一次执行一个批次。 */
static void dispatch_rescue(void)
{
    Elevator *fire = &g_sim.elevators[FIRE_ELEVATOR_ID];
    Call *first = NULL;
    int i;
    int count = 0;
    int total = 0;
    int dist;
    char name[8];

    ui_elevator_name(fire->id, name, sizeof(name));
    if (fire->state != ELEV_IDLE || fire->fullAlarmTicks > 0 || fire->load != 0) {
        return;
    }
    for (i = 0; i < g_sim.callCount; i++) {
        Call *c = &g_sim.calls[i];
        if (c->kind != CALL_RESCUE || c->status != CALL_WAITING || c->assignedElev != -1) {
            continue;
        }
        if (first == NULL || c->arriveTick < first->arriveTick ||
            (c->arriveTick == first->arriveTick && c->id < first->id)) {
            first = c;
        }
    }
    if (first == NULL) {
        return;
    }
    for (i = 0; i < g_sim.callCount; i++) {
        Call *c = &g_sim.calls[i];
        if (c->kind != CALL_RESCUE || c->status != CALL_WAITING || c->assignedElev != -1) {
            continue;
        }
        if (c->origin != first->origin || c->direction != first->direction) {
            continue;
        }
        if (total + c->passengers > fire->capacity) {
            break;
        }
        c->assignedElev = fire->id;
        total += c->passengers;
        count++;
        log_event("ASSIGN_RESCUE %s call=%d pax=%d", name, c->id, c->passengers);
        if (total >= fire->capacity) {
            break;
        }
    }
    if (count == 0) {
        return;
    }
    fire->state = ELEV_TO_PICKUP;
    fire->pickupFloor = first->origin;
    fire->tripDir = first->direction;
    dist = floor_distance(fire->floor, first->origin);
    if (dist > 0) {
        g_sim.emptyRuns++;
        g_sim.emptyFloors += dist;
    }
    log_event("DISPATCH_RESCUE %s floor=F%02d dir=%s calls=%d pax=%d empty=%d",
              name, first->origin, direction_name(first->direction), count, total, dist);
}

int dispatch_hold_active(int zone, int floor, int direction)
{
    if (zone < 0 || zone >= ZONE_COUNT || floor < 1 || floor > FLOOR_COUNT) {
        return 0;
    }
    if (direction != 1 && direction != -1) {
        return 0;
    }
    if (!is_peak_tick()) {
        return 0;
    }
    return g_sim.holdUntil[zone][floor][DIR_INDEX(direction)] > g_sim.nowTick;
}

void dispatch_update_peak_holds(void)
{
    LayerTable table;
    int z;
    int f;
    int di;

    if (!is_peak_tick()) {
        for (z = 0; z < ZONE_COUNT; z++) {
            for (f = 0; f <= FLOOR_COUNT; f++) {
                for (di = 0; di < 2; di++) {
                    g_sim.holdUntil[z][f][di] = 0L;
                }
            }
        }
        return;
    }
    build_layer_table(&table);
    for (z = 0; z < ZONE_COUNT; z++) {
        for (f = 1; f <= FLOOR_COUNT; f++) {
            for (di = 0; di < 2; di++) {
                if (g_sim.holdUntil[z][f][di] == 0 &&
                    table.pax[z][f][di] >= HIGH_LOAD_THRESHOLD) {
                    g_sim.holdUntil[z][f][di] = g_sim.nowTick + HIGH_HOLD_TICKS;
                    log_event("PEAK_HOLD zone=%c floor=F%02d dir=%s pax=%d untilTick=%ld",
                              ui_zone_name(z)[0], f, di == 1 ? "up" : "down",
                              table.pax[z][f][di], g_sim.holdUntil[z][f][di]);
                }
            }
        }
    }
}

/* 顺路接客后调用，使同一套 30 秒规则同样生效。 */
void dispatch_note_normal_boarding(int zone, int floor, int direction)
{
    after_normal_pickup(zone, floor, direction,
                        count_layer_waiting(zone, floor, direction));
}

void dispatch_tick(void)
{
    LayerTable table;
    int z;
    int j;
    int target_floor;
    int target_dir;
    int count;
    int total;
    int dist;
    Elevator *e;
    char name[8];

    if (g_sim.fireMode) {
        dispatch_rescue();
    }
    build_layer_table(&table);
    for (z = 0; z < ZONE_COUNT; z++) {
        while (plan_normal_dispatch(&table, z, &j, &target_floor, &target_dir)) {
            e = &g_sim.elevators[z * ELEVATORS_PER_ZONE + j];
            total = 0;
            count = reserve_normal_batch(e, z, target_floor, target_dir, &table, &total);
            if (count <= 0) {
                break;
            }
            e->state = ELEV_TO_PICKUP;
            e->pickupFloor = target_floor;
            e->tripDir = target_dir;
            dist = floor_distance(e->floor, target_floor);
            if (dist > 0) {
                g_sim.emptyRuns++;
                g_sim.emptyFloors += dist;
            }
            ui_elevator_name(e->id, name, sizeof(name));
            log_event("DISPATCH %s zone=%c floor=F%02d dir=%s calls=%d pax=%d empty=%d",
                      name, ui_zone_name(z)[0], target_floor, direction_name(target_dir),
                      count, total, dist);
            after_normal_pickup(z, target_floor, target_dir,
                                table.pax[z][target_floor][DIR_INDEX(target_dir)]);
        }
    }
}
