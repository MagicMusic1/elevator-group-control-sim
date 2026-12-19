/*
 * sim.c - 全局状态、时钟与单步模拟推进
 * 负责人：成员 A
 */
#include "elevator.h"
#include <stdio.h>
#include <string.h>

SimState g_sim;

/* 在 00:00:00 初始化空楼宇，所有电梯从 1 层开始。 */
void sim_init(void)
{
    int i;

    memset(&g_sim, 0, sizeof(g_sim));
    for (i = 0; i < ELEVATOR_COUNT; i++) {
        Elevator *e = &g_sim.elevators[i];
        e->id = i;
        e->zone = i / ELEVATORS_PER_ZONE;
        e->number = i % ELEVATORS_PER_ZONE + 1;
        e->isFire = (i == FIRE_ELEVATOR_ID) ? 1 : 0;
        e->floor = 1;
        e->state = ELEV_IDLE;
        e->load = 0;
        e->capacity = ELEVATOR_CAPACITY;
        e->fullAlarmTicks = 0;
        e->pickupFloor = 0;
        e->tripDir = 0;
        e->busyTicks = 0;
    }
    g_sim.nextCallId = 1;
    g_sim.nowTick = 0;
    g_sim.fireMode = 0;
}

/*
 * 推进恰好一个 tick（5 秒）。
 * 顺序固定，便于每位同学解释和测试同一套行为：
 * 1. 递减满载报警；2. 时钟前进；
 * 3. 更新高峰保持；4. 为空闲电梯派梯；
 * 5. 电梯移动并完成上下客；6. 累计忙碌 tick。
 */
void sim_step(void)
{
    int i;

    for (i = 0; i < ELEVATOR_COUNT; i++) {
        if (g_sim.elevators[i].fullAlarmTicks > 0) {
            g_sim.elevators[i].fullAlarmTicks--;
        }
    }

    g_sim.nowTick++;

    dispatch_update_peak_holds();
    dispatch_tick();
    elevator_update_all();

    for (i = 0; i < ELEVATOR_COUNT; i++) {
        Elevator *e = &g_sim.elevators[i];
        if (e->state == ELEV_TO_PICKUP || e->state == ELEV_IN_SERVICE) {
            e->busyTicks++;
        }
    }
}

/* 推进多个 tick：seconds 必须是 5 的正整数倍，且不超过 86400。 */
int sim_advance_seconds(long seconds)
{
    long ticks;
    long i;

    if (seconds <= 0 || seconds % TICK_SECONDS != 0) {
        return 0;
    }
    if (seconds > MAX_ADVANCE_SECONDS) {
        return 0;
    }
    ticks = seconds / TICK_SECONDS;
    for (i = 0; i < ticks; i++) {
        sim_step();
    }
    return 1;
}

/* 将 tick 数格式化为 HH:MM:SS（24 小时制）。 */
void sim_format_clock(long tick, char *buffer, size_t size)
{
    long seconds;
    long hours;
    long minutes;
    long secs;

    if (size == 0) {
        return;
    }
    seconds = (tick * TICK_SECONDS) % 86400L;
    hours = seconds / 3600L;
    minutes = (seconds % 3600L) / 60L;
    secs = seconds % 60L;
    snprintf(buffer, size, "%02ld:%02ld:%02ld", hours, minutes, secs);
}