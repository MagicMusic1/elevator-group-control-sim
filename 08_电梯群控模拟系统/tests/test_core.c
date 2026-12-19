/*
 * test_core.c - 电梯模拟的自动化回归测试
 *
 * 本文件直接测试共享模拟状态和公开的模块接口
 * （不经过交互菜单）。它与除 main.c 外的所有模块一起编译。
 * 测试在独立的工作目录中运行，因此
 * elevator_data.dat 和 elevator_log.txt
 * 不会影响真实的项目数据目录。
 */
#include "elevator.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int g_checks = 0;
static int g_failures = 0;
static const char *g_current_test = "";

#define CHECK(cond) do { \
    g_checks++; \
    if (!(cond)) { \
        g_failures++; \
        printf("FAIL %s line %d: %s\n", g_current_test, __LINE__, #cond); \
    } \
} while (0)

#define CHECK_EQ(actual, expected) do { \
    long a_ = (long)(actual); \
    long e_ = (long)(expected); \
    g_checks++; \
    if (a_ != e_) { \
        g_failures++; \
        printf("FAIL %s line %d: %s == %s (got %ld, expected %ld)\n", \
               g_current_test, __LINE__, #actual, #expected, a_, e_); \
    } \
} while (0)

#define RUN_TEST(fn) do { \
    int before_ = g_failures; \
    g_current_test = #fn; \
    fn(); \
    printf("%s %s\n", (g_failures == before_) ? "PASS" : "FAIL", #fn); \
} while (0)

/* 启动一次干净的模拟，并删除测试工作目录中的数据文件。 */
static void reset_state(void)
{
    sim_init();
    remove(DATA_FILE);
    remove(LOG_FILE);
}

static Elevator *get_elev(int id)
{
    return &g_sim.elevators[id];
}

static Call *get_call(int id)
{
    int i;

    for (i = 0; i < g_sim.callCount; i++) {
        if (g_sim.calls[i].id == id) {
            return &g_sim.calls[i];
        }
    }
    return NULL;
}

/* 仅用于测试准备：绕过规则检查，强制让一台电梯进入检修。 */
static void force_maintenance(int id)
{
    Elevator *e = &g_sim.elevators[id];

    e->state = ELEV_MAINTENANCE;
    e->load = 0;
    e->tripDir = 0;
    e->fullAlarmTicks = 0;
    e->pickupFloor = 0;
}

static int file_contains(const char *filename, const char *needle)
{
    FILE *file;
    char line[512];
    int found = 0;

    file = fopen(filename, "r");
    if (file == NULL) {
        return 0;
    }
    while (fgets(line, sizeof(line), file) != NULL) {
        if (strstr(line, needle) != NULL) {
            found = 1;
            break;
        }
    }
    fclose(file);
    return found;
}

/* ---------- 1. 初始化、时间上限与时钟格式化 ---------- */
static void test_init_and_time(void)
{
    int i;
    char text[16];

    reset_state();
    CHECK_EQ(g_sim.callCount, 0);
    CHECK_EQ(g_sim.nextCallId, 1);
    CHECK_EQ(g_sim.nowTick, 0);
    CHECK_EQ(g_sim.fireMode, 0);
    CHECK_EQ(g_sim.emptyRuns, 0);
    CHECK_EQ(g_sim.emptyFloors, 0);
    CHECK_EQ(g_sim.fullAlarmCount, 0);
    for (i = 0; i < ELEVATOR_COUNT; i++) {
        Elevator *e = get_elev(i);

        CHECK_EQ(e->id, i);
        CHECK_EQ(e->zone, i / ELEVATORS_PER_ZONE);
        CHECK_EQ(e->number, i % ELEVATORS_PER_ZONE + 1);
        CHECK_EQ(e->isFire, (i == FIRE_ELEVATOR_ID) ? 1 : 0);
        CHECK_EQ(e->floor, 1);
        CHECK_EQ(e->state, ELEV_IDLE);
        CHECK_EQ(e->load, 0);
        CHECK_EQ(e->capacity, ELEVATOR_CAPACITY);
        CHECK_EQ(e->fullAlarmTicks, 0);
        CHECK_EQ(e->pickupFloor, 0);
        CHECK_EQ(e->tripDir, 0);
        CHECK_EQ(e->busyTicks, 0);
    }
    CHECK_EQ(sim_advance_seconds(0), 0);
    CHECK_EQ(sim_advance_seconds(-5), 0);
    CHECK_EQ(sim_advance_seconds(4), 0);
    CHECK_EQ(sim_advance_seconds(6), 0);
    CHECK_EQ(sim_advance_seconds(86405), 0);
    CHECK_EQ(g_sim.nowTick, 0);
    CHECK_EQ(sim_advance_seconds(5), 1);
    CHECK_EQ(g_sim.nowTick, 1);
    CHECK_EQ(sim_advance_seconds(86400), 1);
    CHECK_EQ(g_sim.nowTick, 1 + 86400 / TICK_SECONDS);
    sim_format_clock(0, text, sizeof(text));
    CHECK(strcmp(text, "00:00:00") == 0);
    sim_format_clock(1, text, sizeof(text));
    CHECK(strcmp(text, "00:00:05") == 0);
    sim_format_clock(8639, text, sizeof(text));
    CHECK(strcmp(text, "11:59:55") == 0);
    sim_format_clock(8640, text, sizeof(text));
    CHECK(strcmp(text, "12:00:00") == 0);
    sim_format_clock(86400, text, sizeof(text));
    CHECK(strcmp(text, "00:00:00") == 0);
}

/* ---------- 2. 一次完整的普通行程 ---------- */
static void test_single_trip(void)
{
    reset_state();
    CHECK_EQ(request_add_normal(0, 1, 3, 2), 1);
    CHECK_EQ(get_call(1)->kind, CALL_NORMAL);
    CHECK_EQ(get_call(1)->zone, 0);
    CHECK_EQ(get_call(1)->origin, 1);
    CHECK_EQ(get_call(1)->dest, 3);
    CHECK_EQ(get_call(1)->direction, 1);
    CHECK_EQ(get_call(1)->passengers, 2);
    CHECK_EQ(get_call(1)->arriveTick, 0);
    CHECK_EQ(get_call(1)->status, CALL_WAITING);
    CHECK_EQ(get_call(1)->assignedElev, -1);
    sim_step();
    CHECK_EQ(g_sim.nowTick, 1);
    CHECK_EQ(get_elev(0)->state, ELEV_IN_SERVICE);
    CHECK_EQ(get_elev(0)->floor, 1);
    CHECK_EQ(get_elev(0)->load, 2);
    CHECK_EQ(get_elev(0)->busyTicks, 1);
    CHECK_EQ(get_call(1)->status, CALL_BOARDED);
    CHECK_EQ(get_call(1)->assignedElev, 0);
    CHECK_EQ(get_call(1)->pickupTick, 1);
    CHECK_EQ(g_sim.emptyRuns, 0);
    sim_step();
    CHECK_EQ(get_elev(0)->floor, 2);
    CHECK_EQ(get_elev(0)->state, ELEV_IN_SERVICE);
    CHECK_EQ(get_elev(0)->busyTicks, 2);
    CHECK_EQ(get_call(1)->status, CALL_BOARDED);
    sim_step();
    CHECK_EQ(get_elev(0)->floor, 3);
    CHECK_EQ(get_elev(0)->state, ELEV_IDLE);
    CHECK_EQ(get_elev(0)->tripDir, 0);
    CHECK_EQ(get_elev(0)->load, 0);
    CHECK_EQ(get_elev(0)->busyTicks, 2);
    CHECK_EQ(get_call(1)->status, CALL_DONE);
    CHECK_EQ(get_call(1)->finishTick, 3);
}

/* ---------- 3. 选择最近的空闲电梯 ---------- */
static void test_nearest_elevator(void)
{
    reset_state();
    get_elev(0)->floor = 16;
    CHECK_EQ(request_add_normal(0, 1, 2, 1), 1);
    sim_step();
    CHECK_EQ(get_call(1)->assignedElev, 1);
    CHECK_EQ(get_call(1)->status, CALL_BOARDED);
    CHECK_EQ(get_elev(0)->state, ELEV_IDLE);
    CHECK_EQ(get_elev(0)->floor, 16);
    CHECK_EQ(get_elev(1)->state, ELEV_IN_SERVICE);
    CHECK_EQ(get_elev(1)->load, 1);
    CHECK_EQ(g_sim.emptyRuns, 0);
}

/* ---------- 4. 距离相同时，候梯人数多者优先 ---------- */
static void test_tie_more_passengers(void)
{
    int i;

    reset_state();
    for (i = 0; i < ELEVATORS_PER_ZONE; i++) {
        get_elev(i)->floor = 2;
    }
    CHECK_EQ(request_add_normal(0, 1, 3, 2), 1);  /* X：1 层，2 人 */
    CHECK_EQ(request_add_normal(0, 3, 5, 4), 2);  /* Y：3 层，4 人 */
    sim_step();
    CHECK_EQ(get_call(2)->assignedElev, 0);
    CHECK_EQ(get_call(1)->assignedElev, 1);
    CHECK_EQ(get_elev(0)->state, ELEV_IN_SERVICE);
    CHECK_EQ(get_elev(0)->floor, 3);
    CHECK_EQ(get_elev(0)->load, 4);
    CHECK_EQ(get_elev(1)->state, ELEV_IN_SERVICE);
    CHECK_EQ(get_elev(1)->floor, 1);
    CHECK_EQ(get_elev(1)->load, 2);
    CHECK_EQ(get_call(2)->status, CALL_BOARDED);
    CHECK_EQ(get_call(1)->status, CALL_BOARDED);
}

/* ---------- 5. FIFO 批量预约在放不下下一条请求时停止 ---------- */
static void test_fifo_batch(void)
{
    reset_state();
    CHECK_EQ(request_add_normal(0, 2, 5, 6), 1);
    CHECK_EQ(request_add_normal(0, 2, 5, 5), 2);
    CHECK_EQ(request_add_normal(0, 2, 5, 4), 3);
    sim_step();
    CHECK_EQ(get_call(1)->assignedElev, 0);
    CHECK_EQ(get_call(2)->assignedElev, 1);
    CHECK_EQ(get_call(3)->assignedElev, 1);
    CHECK_EQ(get_call(1)->status, CALL_BOARDED);
    CHECK_EQ(get_call(2)->status, CALL_BOARDED);
    CHECK_EQ(get_call(3)->status, CALL_BOARDED);
    CHECK_EQ(get_elev(0)->load, 6);
    CHECK_EQ(get_elev(1)->load, 9);
    CHECK_EQ(get_elev(2)->state, ELEV_IDLE);
    CHECK_EQ(g_sim.emptyRuns, 2);
    CHECK_EQ(g_sim.emptyFloors, 2);
}

/* ---------- 6. 满载报警阻止上客；报警结束后恢复沿途接客 ---------- */
static void test_full_alarm_blocks_boarding(void)
{
    int i;

    reset_state();
    for (i = 1; i < ELEVATORS_PER_ZONE; i++) {
        force_maintenance(i);
    }
    CHECK_EQ(request_add_normal(0, 1, 2, 5), 1);
    CHECK_EQ(request_add_normal(0, 1, 3, 5), 2);
    sim_step();
    CHECK_EQ(get_elev(0)->floor, 1);
    CHECK_EQ(get_elev(0)->state, ELEV_IN_SERVICE);
    CHECK_EQ(get_elev(0)->load, 10);
    CHECK_EQ(get_elev(0)->fullAlarmTicks, FULL_ALARM_TICKS);
    CHECK_EQ(g_sim.fullAlarmCount, 1);
    CHECK_EQ(get_call(1)->status, CALL_BOARDED);
    CHECK_EQ(get_call(2)->status, CALL_BOARDED);
    CHECK_EQ(request_add_normal(0, 3, 5, 3), 3);
    CHECK_EQ(request_add_normal(0, 2, 4, 1), 4);
    sim_step(); /* 第 2 tick：到达 2 层，报警剩余 1 tick */
    CHECK_EQ(get_elev(0)->floor, 2);
    CHECK_EQ(get_elev(0)->load, 5);
    CHECK_EQ(get_elev(0)->fullAlarmTicks, 1);
    CHECK_EQ(get_call(1)->status, CALL_DONE);
    CHECK_EQ(get_call(1)->finishTick, 2);
    CHECK_EQ(get_call(4)->status, CALL_WAITING);
    CHECK_EQ(get_call(4)->assignedElev, -1);
    CHECK_EQ(get_call(3)->status, CALL_WAITING);
    sim_step(); /* 第 3 tick：到达 3 层，报警已结束 */
    CHECK_EQ(get_elev(0)->floor, 3);
    CHECK_EQ(get_elev(0)->fullAlarmTicks, 0);
    CHECK_EQ(get_call(2)->status, CALL_DONE);
    CHECK_EQ(get_call(2)->finishTick, 3);
    CHECK_EQ(get_call(3)->status, CALL_BOARDED);
    CHECK_EQ(get_call(3)->assignedElev, 0);
    CHECK_EQ(get_call(3)->pickupTick, 3);
    CHECK_EQ(get_elev(0)->load, 3);
    CHECK_EQ(get_call(4)->status, CALL_WAITING);
    CHECK_EQ(get_call(4)->assignedElev, -1);
    sim_step();
    sim_step(); /* 第 5 tick：到达 5 层，3 号请求已送达 */
    CHECK_EQ(g_sim.nowTick, 5);
    CHECK_EQ(get_elev(0)->floor, 5);
    CHECK_EQ(get_elev(0)->state, ELEV_IDLE);
    CHECK_EQ(get_call(3)->status, CALL_DONE);
    CHECK_EQ(get_call(3)->finishTick, 5);
    CHECK_EQ(g_sim.fullAlarmCount, 1);
    CHECK_EQ(get_call(4)->status, CALL_WAITING);
    sim_step(); /* 第 6 tick：A1 空载从 5 层前往 2 层 */
    CHECK_EQ(get_elev(0)->state, ELEV_TO_PICKUP);
    CHECK_EQ(get_elev(0)->pickupFloor, 2);
    CHECK_EQ(get_elev(0)->floor, 4);
    CHECK_EQ(get_elev(0)->tripDir, 1);
    CHECK_EQ(get_call(4)->assignedElev, 0);
    CHECK_EQ(g_sim.emptyRuns, 1);
    CHECK_EQ(g_sim.emptyFloors, 3);
}

/* ---------- 7. 高峰 30 秒保持，首批乘客上车后续期 ---------- */
static void test_peak_hold(void)
{
    int i;
    long id;

    reset_state();
    CHECK_EQ(sim_advance_seconds(25200L), 1); /* 时间 7:00:00 */
    CHECK_EQ(g_sim.nowTick, 5040);
    for (i = 0; i < 18; i++) {
        id = request_add_normal(0, 5, 6, 1);
        CHECK_EQ(id, i + 1);
    }
    CHECK_EQ(g_sim.callCount, 18);
    sim_step(); /* 第 5041 tick：07:00:05 首次设置保持 */
    CHECK_EQ(g_sim.nowTick, 5041);
    CHECK_EQ(g_sim.holdUntil[0][5][DIR_INDEX(1)], 5047);
    CHECK_EQ(dispatch_hold_active(0, 5, 1), 1);
    CHECK_EQ(get_elev(0)->state, ELEV_IDLE);
    CHECK_EQ(g_sim.emptyRuns, 0);
    CHECK_EQ(get_call(1)->assignedElev, -1);
    CHECK_EQ(get_call(18)->assignedElev, -1);
    CHECK_EQ(get_call(18)->status, CALL_WAITING);
    for (i = 0; i < 5; i++) {
        sim_step(); /* 第 5042 .. 5046 tick：30 秒保持生效 */
    }
    CHECK_EQ(g_sim.nowTick, 5046);
    CHECK_EQ(dispatch_hold_active(0, 5, 1), 1);
    CHECK_EQ(get_elev(0)->state, ELEV_IDLE);
    CHECK_EQ(g_sim.emptyRuns, 0);
    CHECK_EQ(get_call(18)->assignedElev, -1);
    sim_step(); /* 第 5047 tick：保持到期，A1 接走前 10 条请求 */
    CHECK_EQ(g_sim.nowTick, 5047);
    CHECK_EQ(g_sim.holdUntil[0][5][1], 5053);
    CHECK_EQ(dispatch_hold_active(0, 5, 1), 1);
    CHECK_EQ(get_elev(0)->state, ELEV_TO_PICKUP);
    CHECK_EQ(get_elev(0)->pickupFloor, 5);
    CHECK_EQ(get_elev(0)->floor, 2);
    CHECK_EQ(g_sim.emptyRuns, 1);
    CHECK_EQ(g_sim.emptyFloors, 4);
    CHECK_EQ(get_call(10)->assignedElev, 0);
    CHECK_EQ(get_call(10)->status, CALL_WAITING);
    CHECK_EQ(get_call(11)->assignedElev, -1);
    CHECK_EQ(get_call(18)->assignedElev, -1);
    for (i = 0; i < 3; i++) {
        sim_step(); /* 第 5048 .. 5050 tick */
    }
    CHECK_EQ(g_sim.nowTick, 5050);
    CHECK_EQ(get_elev(0)->floor, 5);
    CHECK_EQ(get_elev(0)->state, ELEV_IN_SERVICE);
    CHECK_EQ(get_elev(0)->load, 10);
    CHECK_EQ(get_elev(0)->fullAlarmTicks, FULL_ALARM_TICKS);
    CHECK_EQ(g_sim.fullAlarmCount, 1);
    CHECK_EQ(get_call(1)->status, CALL_BOARDED);
    CHECK_EQ(get_call(1)->pickupTick, 5050);
    CHECK_EQ(get_call(10)->status, CALL_BOARDED);
    CHECK_EQ(get_call(11)->status, CALL_WAITING);
    CHECK_EQ(get_call(11)->assignedElev, -1);
    sim_step(); /* 第 5051 tick：第一批送达 */
    CHECK_EQ(g_sim.nowTick, 5051);
    CHECK_EQ(get_elev(0)->state, ELEV_IDLE);
    CHECK_EQ(get_elev(0)->floor, 6);
    CHECK_EQ(get_call(1)->status, CALL_DONE);
    CHECK_EQ(get_call(1)->finishTick, 5051);
    CHECK_EQ(get_call(10)->status, CALL_DONE);
    CHECK_EQ(get_call(11)->status, CALL_WAITING);
    CHECK_EQ(get_call(11)->assignedElev, -1);
    sim_step(); /* 第 5052 tick：仍处于保持期，空闲的 A1 等待 */
    CHECK_EQ(g_sim.nowTick, 5052);
    CHECK_EQ(dispatch_hold_active(0, 5, 1), 1);
    CHECK_EQ(get_elev(0)->state, ELEV_IDLE);
    CHECK_EQ(get_call(11)->status, CALL_WAITING);
    CHECK_EQ(get_call(11)->assignedElev, -1);
    CHECK_EQ(get_call(18)->assignedElev, -1);
    sim_step(); /* 第 5053 tick：保持到期；A1 最近（6 层对 1 层） */
    CHECK_EQ(g_sim.nowTick, 5053);
    CHECK_EQ(g_sim.holdUntil[0][5][1], 0);
    CHECK_EQ(get_elev(0)->pickupFloor, 5);
    CHECK_EQ(get_elev(0)->floor, 5);
    CHECK_EQ(get_elev(0)->state, ELEV_IN_SERVICE);
    CHECK_EQ(get_elev(0)->load, 8);
    CHECK_EQ(get_call(11)->status, CALL_BOARDED);
    CHECK_EQ(get_call(11)->pickupTick, 5053);
    CHECK_EQ(get_call(18)->status, CALL_BOARDED);
    CHECK_EQ(get_call(18)->assignedElev, 0);
    CHECK_EQ(g_sim.emptyRuns, 2);
    CHECK_EQ(g_sim.emptyFloors, 5);
    CHECK_EQ(g_sim.fullAlarmCount, 1);
    sim_step(); /* 第 5054 tick：全部 18 条请求送达 */
    for (i = 1; i <= 18; i++) {
        CHECK_EQ(get_call(i)->status, CALL_DONE);
    }
    CHECK_EQ(get_call(11)->finishTick, 5054);
    CHECK_EQ(get_elev(0)->state, ELEV_IDLE);
    CHECK_EQ(get_elev(0)->floor, 6);
    CHECK_EQ(g_sim.emptyRuns, 2);
    CHECK_EQ(g_sim.emptyFloors, 5);
    CHECK_EQ(g_sim.fullAlarmCount, 1);
    CHECK_EQ(dispatch_hold_active(0, 5, 1), 0);
}

/* ---------- 8. 高峰时段边界与非高峰清除 ---------- */
static void test_hold_boundaries(void)
{
    reset_state();
    g_sim.holdUntil[0][5][DIR_INDEX(1)] = 100L;
    CHECK_EQ(dispatch_hold_active(0, 5, 1), 0); /* 00:00 不是高峰时段 */
    sim_step();
    CHECK_EQ(g_sim.holdUntil[0][5][DIR_INDEX(1)], 0);
    CHECK_EQ(dispatch_hold_active(-1, 5, 1), 0);
    CHECK_EQ(dispatch_hold_active(0, 0, 1), 0);
    CHECK_EQ(dispatch_hold_active(0, 5, 0), 0);
    g_sim.nowTick = 5039; /* 06:59:55（高峰前） */
    g_sim.holdUntil[0][5][1] = g_sim.nowTick + HIGH_HOLD_TICKS;
    CHECK_EQ(dispatch_hold_active(0, 5, 1), 0);
    g_sim.nowTick = 5040; /* 07:00:00（高峰开始） */
    g_sim.holdUntil[0][5][1] = g_sim.nowTick + HIGH_HOLD_TICKS;
    CHECK_EQ(dispatch_hold_active(0, 5, 1), 1);
    g_sim.nowTick = 5759; /* 07:59:55（高峰结束前） */
    g_sim.holdUntil[0][5][1] = g_sim.nowTick + HIGH_HOLD_TICKS;
    CHECK_EQ(dispatch_hold_active(0, 5, 1), 1);
    g_sim.nowTick = 5760; /* 08:00:00（高峰结束） */
    g_sim.holdUntil[0][5][1] = g_sim.nowTick + HIGH_HOLD_TICKS;
    CHECK_EQ(dispatch_hold_active(0, 5, 1), 0);
    g_sim.nowTick = 8280; /* 11:30:00（午高峰开始） */
    g_sim.holdUntil[0][5][1] = g_sim.nowTick + HIGH_HOLD_TICKS;
    CHECK_EQ(dispatch_hold_active(0, 5, 1), 1);
    g_sim.nowTick = 9719; /* 13:29:55（午高峰结束前） */
    g_sim.holdUntil[0][5][1] = g_sim.nowTick + HIGH_HOLD_TICKS;
    CHECK_EQ(dispatch_hold_active(0, 5, 1), 1);
    g_sim.nowTick = 9720; /* 13:30:00（午高峰结束） */
    g_sim.holdUntil[0][5][1] = g_sim.nowTick + HIGH_HOLD_TICKS;
    CHECK_EQ(dispatch_hold_active(0, 5, 1), 0);
    g_sim.nowTick = 12240; /* 17:00:00（晚高峰开始） */
    g_sim.holdUntil[0][5][1] = g_sim.nowTick + HIGH_HOLD_TICKS;
    CHECK_EQ(dispatch_hold_active(0, 5, 1), 1);
    g_sim.nowTick = 12959; /* 17:59:55（晚高峰结束前） */
    g_sim.holdUntil[0][5][1] = g_sim.nowTick + HIGH_HOLD_TICKS;
    CHECK_EQ(dispatch_hold_active(0, 5, 1), 1);
    g_sim.nowTick = 12960; /* 18:00:00（晚高峰结束） */
    g_sim.holdUntil[0][5][1] = g_sim.nowTick + HIGH_HOLD_TICKS;
    CHECK_EQ(dispatch_hold_active(0, 5, 1), 0);
    reset_state();
}

/* ---------- 9. 检修限制与消防模式规则 ---------- */
static void test_maintenance(void)
{
    int i;

    reset_state();
    CHECK_EQ(rules_enter_maintenance(-1), 0);
    CHECK_EQ(rules_enter_maintenance(20), 0);
    CHECK_EQ(rules_enter_maintenance(0), 1);
    CHECK_EQ(get_elev(0)->state, ELEV_MAINTENANCE);
    CHECK_EQ(rules_enter_maintenance(0), 0);
    CHECK_EQ(get_elev(0)->state, ELEV_MAINTENANCE);
    CHECK_EQ(rules_exit_maintenance(0), 1);
    CHECK_EQ(get_elev(0)->state, ELEV_IDLE);
    CHECK_EQ(rules_exit_maintenance(0), 0);
    reset_state();
    get_elev(1)->state = ELEV_IN_SERVICE;
    get_elev(1)->load = 1;
    get_elev(1)->tripDir = 1;
    CHECK_EQ(rules_enter_maintenance(1), 0);
    CHECK_EQ(get_elev(1)->state, ELEV_IN_SERVICE);
    reset_state();
    get_elev(2)->state = ELEV_TO_PICKUP;
    get_elev(2)->pickupFloor = 3;
    get_elev(2)->tripDir = 1;
    CHECK_EQ(rules_enter_maintenance(2), 0);
    CHECK_EQ(get_elev(2)->state, ELEV_TO_PICKUP);
    reset_state();
    get_elev(3)->load = 1; /* 空闲但载有乘客时必须拒绝 */
    CHECK_EQ(rules_enter_maintenance(3), 0);
    get_elev(3)->load = 0;
    reset_state();
    for (i = 0; i < ELEVATORS_PER_ZONE; i++) {
        CHECK_EQ(rules_enter_maintenance(i), 1);
    }
    CHECK_EQ(request_add_normal(0, 1, 2, 1), 1);
    CHECK_EQ(request_add_normal(1, 1, 2, 1), 2);
    sim_step();
    CHECK_EQ(get_call(1)->status, CALL_WAITING);
    CHECK_EQ(get_call(1)->assignedElev, -1);
    CHECK_EQ(get_elev(0)->state, ELEV_MAINTENANCE);
    CHECK_EQ(get_call(2)->assignedElev, 5);
    CHECK_EQ(get_call(2)->status, CALL_BOARDED);
    CHECK_EQ(get_elev(5)->state, ELEV_IN_SERVICE);
    reset_state();
    CHECK_EQ(rules_fire_start(), 1);
    CHECK_EQ(rules_enter_maintenance(FIRE_ELEVATOR_ID), 0);
    CHECK_EQ(get_elev(FIRE_ELEVATOR_ID)->state, ELEV_IDLE);
    CHECK_EQ(rules_enter_maintenance(0), 1);
    reset_state();
    CHECK_EQ(rules_enter_maintenance(FIRE_ELEVATOR_ID), 1);
    CHECK_EQ(rules_fire_start(), 0);
    CHECK_EQ(g_sim.fireMode, 0);
    CHECK_EQ(rules_exit_maintenance(FIRE_ELEVATOR_ID), 1);
    CHECK_EQ(rules_fire_start(), 1);
    CHECK_EQ(g_sim.fireMode, 1);
}

/* ---------- 10. 消防模式：救援批次调度 ---------- */
static void test_fire_mode(void)
{
    int i;

    reset_state();
    CHECK_EQ(request_add_rescue(3, 1, 2), -1);
    CHECK_EQ(g_sim.callCount, 0);
    CHECK_EQ(g_sim.nextCallId, 1);
    CHECK_EQ(rules_fire_start(), 1);
    CHECK_EQ(g_sim.fireMode, 1);
    CHECK_EQ(rules_fire_start(), 0);
    CHECK_EQ(request_add_rescue(3, 1, 4), 1);
    CHECK_EQ(request_add_normal(0, 2, 3, 1), 2);
    CHECK_EQ(request_add_rescue(3, 1, 5), 3);
    CHECK_EQ(request_add_rescue(3, 1, 2), 4);
    CHECK_EQ(request_add_rescue(5, 1, 1), 5);
    CHECK_EQ(request_add_normal(2, 1, 2, 1), 6);
    CHECK_EQ(get_call(1)->kind, CALL_RESCUE);
    CHECK_EQ(get_call(1)->zone, ZONE_TAG_C);
    CHECK_EQ(get_call(1)->direction, -1);
    CHECK_EQ(get_call(2)->kind, CALL_NORMAL);
    sim_step(); /* 第 1 tick */
    CHECK_EQ(g_sim.nowTick, 1);
    CHECK_EQ(get_elev(14)->state, ELEV_TO_PICKUP);
    CHECK_EQ(get_elev(14)->pickupFloor, 3);
    CHECK_EQ(get_elev(14)->floor, 2);
    CHECK_EQ(get_elev(14)->tripDir, -1);
    CHECK_EQ(get_call(1)->assignedElev, 14);
    CHECK_EQ(get_call(1)->status, CALL_WAITING);
    CHECK_EQ(get_call(3)->assignedElev, 14);
    CHECK_EQ(get_call(4)->assignedElev, -1);
    CHECK_EQ(get_call(2)->assignedElev, 0);
    CHECK_EQ(get_call(6)->assignedElev, 10);
    CHECK_EQ(get_elev(0)->state, ELEV_IN_SERVICE);
    CHECK_EQ(get_call(2)->status, CALL_BOARDED);
    CHECK_EQ(get_call(6)->status, CALL_BOARDED);
    CHECK_EQ(get_elev(10)->state, ELEV_IN_SERVICE);
    CHECK_EQ(g_sim.emptyRuns, 2);
    CHECK_EQ(g_sim.emptyFloors, 3);
    sim_step(); /* 第 2 tick */
    CHECK_EQ(get_elev(14)->floor, 3);
    CHECK_EQ(get_elev(14)->state, ELEV_IN_SERVICE);
    CHECK_EQ(get_elev(14)->load, 9);
    CHECK_EQ(get_elev(14)->tripDir, -1);
    CHECK_EQ(get_call(1)->status, CALL_BOARDED);
    CHECK_EQ(get_call(1)->pickupTick, 2);
    CHECK_EQ(get_call(3)->status, CALL_BOARDED);
    CHECK_EQ(get_call(3)->pickupTick, 2);
    CHECK_EQ(get_call(2)->status, CALL_DONE);
    CHECK_EQ(get_call(2)->finishTick, 2);
    CHECK_EQ(get_call(6)->status, CALL_DONE);
    CHECK_EQ(get_call(6)->finishTick, 2);
    CHECK_EQ(get_call(4)->status, CALL_WAITING);
    CHECK_EQ(get_call(5)->status, CALL_WAITING);
    CHECK_EQ(get_elev(0)->state, ELEV_IDLE);
    CHECK_EQ(get_elev(10)->state, ELEV_IDLE);
    sim_step(); /* 第 3 tick */
    CHECK_EQ(get_elev(14)->floor, 2);
    CHECK_EQ(get_elev(14)->state, ELEV_IN_SERVICE);
    CHECK_EQ(get_call(1)->status, CALL_BOARDED);
    sim_step(); /* 第 4 tick：第一批救援送达 */
    CHECK_EQ(get_elev(14)->floor, 1);
    CHECK_EQ(get_elev(14)->state, ELEV_IDLE);
    CHECK_EQ(get_call(1)->status, CALL_DONE);
    CHECK_EQ(get_call(1)->finishTick, 4);
    CHECK_EQ(get_call(3)->status, CALL_DONE);
    CHECK_EQ(rules_fire_end(), 0);
    CHECK_EQ(g_sim.fireMode, 1);
    for (i = 0; i < 4; i++) {
        sim_step(); /* 第 5 .. 8 tick：第二批救援 */
    }
    CHECK_EQ(g_sim.nowTick, 8);
    CHECK_EQ(get_elev(14)->state, ELEV_IDLE);
    CHECK_EQ(get_elev(14)->floor, 1);
    CHECK_EQ(get_call(4)->status, CALL_DONE);
    CHECK_EQ(get_call(4)->finishTick, 8);
    CHECK_EQ(get_call(5)->status, CALL_WAITING);
    CHECK_EQ(rules_fire_end(), 0);
    CHECK_EQ(g_sim.fireMode, 1);
    CHECK_EQ(g_sim.emptyRuns, 3);
    CHECK_EQ(g_sim.emptyFloors, 5);
    for (i = 0; i < 8; i++) {
        sim_step(); /* 第 9 .. 16 tick：最后一批救援 */
    }
    CHECK_EQ(g_sim.nowTick, 16);
    CHECK_EQ(get_elev(14)->state, ELEV_IDLE);
    CHECK_EQ(get_elev(14)->floor, 1);
    CHECK_EQ(get_call(5)->status, CALL_DONE);
    CHECK_EQ(get_call(5)->finishTick, 16);
    CHECK_EQ(g_sim.emptyRuns, 4);
    CHECK_EQ(g_sim.emptyFloors, 9);
    CHECK_EQ(rules_fire_end(), 1);
    CHECK_EQ(g_sim.fireMode, 0);
    for (i = 10; i <= 13; i++) {
        CHECK_EQ(rules_enter_maintenance(i), 1);
    }
    CHECK_EQ(request_add_normal(2, 1, 2, 1), 7);
    sim_step(); /* 第 17 tick：C5 恢复为普通电梯 */
    CHECK_EQ(get_call(7)->assignedElev, 14);
    CHECK_EQ(get_call(7)->status, CALL_BOARDED);
    CHECK_EQ(get_call(7)->pickupTick, 17);
    CHECK_EQ(get_elev(14)->state, ELEV_IN_SERVICE);
    CHECK_EQ(get_elev(14)->load, 1);
}

/* ---------- 10b. 消防模式下普通派梯跳过空闲消防梯 ---------- */
static void test_fire_idle_skips_normal(void)
{
    reset_state();
    CHECK_EQ(rules_fire_start(), 1);
    CHECK_EQ(request_add_normal(2, 1, 2, 1), 1);
    sim_step(); /* 第 1 tick */
    CHECK_EQ(get_call(1)->assignedElev, 10);
    CHECK_EQ(get_elev(10)->state, ELEV_IN_SERVICE);
    CHECK_EQ(get_elev(14)->state, ELEV_IDLE);
    CHECK_EQ(get_elev(14)->load, 0);
}

/* ---------- 10c. 消防梯在途中绝不接普通乘客 ---------- */
static void test_fire_route_and_normal_after(void)
{
    int i;

    reset_state();
    for (i = 10; i <= 13; i++) {
        force_maintenance(i);
    }
    CHECK_EQ(rules_fire_start(), 1);
    CHECK_EQ(request_add_rescue(3, 1, 1), 1);
    CHECK_EQ(request_add_normal(2, 2, 1, 1), 2);
    sim_step(); /* 第 1 tick */
    CHECK_EQ(get_call(1)->assignedElev, 14);
    CHECK_EQ(get_elev(14)->state, ELEV_TO_PICKUP);
    CHECK_EQ(get_call(2)->assignedElev, -1);
    sim_step(); /* 第 2 tick */
    CHECK_EQ(get_elev(14)->floor, 3);
    CHECK_EQ(get_elev(14)->state, ELEV_IN_SERVICE);
    CHECK_EQ(get_elev(14)->load, 1);
    CHECK_EQ(get_call(1)->pickupTick, 2);
    CHECK_EQ(get_call(2)->status, CALL_WAITING);
    CHECK_EQ(get_call(2)->assignedElev, -1);
    sim_step(); /* 第 3 tick：搭载救援请求下行经过 2 层 */
    CHECK_EQ(get_elev(14)->floor, 2);
    CHECK_EQ(get_elev(14)->state, ELEV_IN_SERVICE);
    CHECK_EQ(get_elev(14)->load, 1);
    CHECK_EQ(get_call(2)->status, CALL_WAITING);
    CHECK_EQ(get_call(2)->assignedElev, -1);
    sim_step(); /* 第 4 tick：救援已送达，普通请求仍在等待 */
    CHECK_EQ(get_elev(14)->floor, 1);
    CHECK_EQ(get_elev(14)->state, ELEV_IDLE);
    CHECK_EQ(get_call(1)->status, CALL_DONE);
    CHECK_EQ(get_call(1)->finishTick, 4);
    CHECK_EQ(get_call(2)->status, CALL_WAITING);
    CHECK_EQ(get_call(2)->assignedElev, -1);
    CHECK_EQ(g_sim.fireMode, 1);
    CHECK_EQ(rules_fire_end(), 1);
    CHECK_EQ(g_sim.fireMode, 0);
    CHECK_EQ(get_call(2)->status, CALL_WAITING);
    sim_step(); /* 第 5 tick：C5 执行普通派梯 */
    CHECK_EQ(get_call(2)->assignedElev, 14);
    CHECK_EQ(get_elev(14)->state, ELEV_IN_SERVICE);
    CHECK_EQ(get_elev(14)->load, 1);
    CHECK_EQ(get_call(2)->status, CALL_BOARDED);
    CHECK_EQ(get_call(2)->pickupTick, 5);
    CHECK_EQ(g_sim.emptyRuns, 2);
    CHECK_EQ(g_sim.emptyFloors, 3);
    sim_step(); /* 第 6 tick */
    CHECK_EQ(get_call(2)->status, CALL_DONE);
    CHECK_EQ(get_call(2)->finishTick, 6);
    CHECK_EQ(get_elev(14)->state, ELEV_IDLE);
}

/* ---------- 10d. C5 仍忙碌时拒绝结束消防模式 ---------- */
static void test_fire_busy_end_denied(void)
{
    int i;

    reset_state();
    for (i = 10; i <= 13; i++) {
        force_maintenance(i);
    }
    CHECK_EQ(request_add_normal(2, 1, 4, 1), 1);
    sim_step(); /* 第 1 tick：C5 接上一条 C 区普通请求 */
    CHECK_EQ(get_call(1)->assignedElev, 14);
    CHECK_EQ(get_elev(14)->state, ELEV_IN_SERVICE);
    CHECK_EQ(get_elev(14)->load, 1);
    CHECK_EQ(rules_fire_start(), 1);
    CHECK_EQ(rules_fire_end(), 0);
    CHECK_EQ(g_sim.fireMode, 1);
}

/* ---------- 11. 快照保存/读取、损坏拒绝与文件不存在 ---------- */
static void test_storage(void)
{
    SimState saved;
    FILE *file;
    int result;

    reset_state();
    CHECK_EQ(rules_fire_start(), 1);
    CHECK_EQ(request_add_normal(0, 5, 7, 1), 1);
    CHECK_EQ(request_add_rescue(3, 1, 1), 2);
    CHECK_EQ(request_add_normal(2, 2, 4, 1), 3);
    sim_step();
    sim_step();
    sim_step(); /* 第 3 tick */
    CHECK_EQ(g_sim.nowTick, 3);
    CHECK_EQ(get_elev(0)->floor, 4);
    CHECK_EQ(get_elev(0)->state, ELEV_TO_PICKUP);
    CHECK_EQ(get_elev(0)->pickupFloor, 5);
    CHECK_EQ(get_elev(0)->load, 0);
    CHECK_EQ(get_elev(10)->floor, 4);
    CHECK_EQ(get_elev(10)->state, ELEV_IDLE);
    CHECK_EQ(get_elev(14)->floor, 2);
    CHECK_EQ(get_elev(14)->state, ELEV_IN_SERVICE);
    CHECK_EQ(get_elev(14)->load, 1);
    CHECK_EQ(get_call(1)->status, CALL_WAITING);
    CHECK_EQ(get_call(1)->assignedElev, 0);
    CHECK_EQ(get_call(2)->status, CALL_BOARDED);
    CHECK_EQ(get_call(2)->pickupTick, 2);
    CHECK_EQ(get_call(2)->assignedElev, 14);
    CHECK_EQ(get_call(3)->status, CALL_DONE);
    CHECK_EQ(get_call(3)->pickupTick, 1);
    CHECK_EQ(get_call(3)->finishTick, 3);
    CHECK_EQ(get_call(3)->assignedElev, 10);
    saved = g_sim;
    CHECK_EQ(storage_save(), 1);
    file = fopen(DATA_FILE, "rb");
    CHECK(file != NULL);
    if (file != NULL) {
        fclose(file);
    }
    file = fopen(LOG_FILE, "r");
    CHECK(file != NULL);
    if (file != NULL) {
        fclose(file);
    }
    CHECK(file_contains(LOG_FILE, "SAVE_OK"));
    g_sim.nowTick = 777L; /* 故意修改当前运行状态 */
    CHECK_EQ(storage_load(), 1);
    CHECK(memcmp(&g_sim, &saved, sizeof(saved)) == 0);
    CHECK_EQ(g_sim.nowTick, 3);
    CHECK(file_contains(LOG_FILE, "LOAD_OK"));
    file = fopen(DATA_FILE, "wb");
    CHECK(file != NULL);
    if (file != NULL) {
        CHECK_EQ(fwrite("not a snapshot", 1, 14, file), 14);
        fclose(file);
    }
    g_sim.nowTick = 42L;
    result = storage_load();
    CHECK_EQ(result, -1);
    CHECK_EQ(g_sim.nowTick, 42);
    CHECK(file_contains(LOG_FILE, "LOAD_FAIL magic"));
    CHECK_EQ(remove(DATA_FILE), 0);
    g_sim.nowTick = 55L;
    result = storage_load();
    CHECK_EQ(result, 0);
    CHECK_EQ(g_sim.nowTick, 55);
    reset_state();
}

/* ---------- 12. 请求参数校验、计数及更多边界情况 ---------- */
static void test_request_validation_and_counts(void)
{
    int waiting;
    int onboard;
    int done;

    reset_state();
    CHECK_EQ(request_add_normal(-1, 1, 2, 1), -1);
    CHECK_EQ(request_add_normal(4, 1, 2, 1), -1);
    CHECK_EQ(request_add_normal(0, 0, 2, 1), -1);
    CHECK_EQ(request_add_normal(0, 17, 2, 1), -1);
    CHECK_EQ(request_add_normal(0, 1, 0, 1), -1);
    CHECK_EQ(request_add_normal(0, 1, 17, 1), -1);
    CHECK_EQ(request_add_normal(0, 2, 2, 1), -1);
    CHECK_EQ(request_add_normal(0, 1, 2, 0), -1);
    CHECK_EQ(request_add_normal(0, 1, 2, 11), -1);
    CHECK_EQ(g_sim.callCount, 0);
    CHECK_EQ(g_sim.nextCallId, 1);
    CHECK_EQ(request_add_normal(3, 16, 1, 10), 1);
    CHECK_EQ(get_call(1)->kind, CALL_NORMAL);
    CHECK_EQ(get_call(1)->zone, 3);
    CHECK_EQ(get_call(1)->origin, 16);
    CHECK_EQ(get_call(1)->dest, 1);
    CHECK_EQ(get_call(1)->direction, -1);
    CHECK_EQ(get_call(1)->passengers, 10);
    CHECK_EQ(get_call(1)->arriveTick, 0);
    CHECK_EQ(get_call(1)->pickupTick, 0);
    CHECK_EQ(get_call(1)->finishTick, 0);
    CHECK_EQ(get_call(1)->status, CALL_WAITING);
    CHECK_EQ(get_call(1)->assignedElev, -1);
    CHECK_EQ(request_add_normal(1, 1, 16, 1), 2);
    CHECK_EQ(get_call(2)->direction, 1);
    CHECK_EQ(request_add_rescue(1, 16, 1), -1); /* 消防模式关闭 */
    CHECK_EQ(g_sim.callCount, 2);
    CHECK_EQ(rules_fire_start(), 1);
    CHECK_EQ(request_add_rescue(1, 16, 1), 3);
    CHECK_EQ(get_call(3)->kind, CALL_RESCUE);
    CHECK_EQ(get_call(3)->zone, 2);
    CHECK_EQ(get_call(3)->direction, 1);
    CHECK_EQ(g_sim.callCount, 3);
    CHECK_EQ(request_add_rescue(1, 1, 1), -1);
    CHECK_EQ(g_sim.callCount, 3);
    reset_state();
    CHECK_EQ(request_add_normal(0, 1, 2, 1), 1);
    request_get_counts(&waiting, &onboard, &done);
    CHECK_EQ(waiting, 1);
    CHECK_EQ(onboard, 0);
    CHECK_EQ(done, 0);
    sim_step(); /* 第 1 tick：在接客楼层上车 */
    request_get_counts(&waiting, &onboard, &done);
    CHECK_EQ(waiting, 0);
    CHECK_EQ(onboard, 1);
    CHECK_EQ(done, 0);
    sim_step(); /* 第 2 tick：送达 */
    request_get_counts(&waiting, &onboard, &done);
    CHECK_EQ(waiting, 0);
    CHECK_EQ(onboard, 0);
    CHECK_EQ(done, 1);
    reset_state();
    g_sim.callCount = MAX_CALLS;
    g_sim.nextCallId = MAX_CALLS + 1;
    CHECK_EQ(request_add_normal(0, 1, 2, 1), -1);
    CHECK_EQ(g_sim.callCount, MAX_CALLS);
    CHECK_EQ(g_sim.nextCallId, MAX_CALLS + 1);
    reset_state();
}

int main(void)
{
    RUN_TEST(test_init_and_time);
    RUN_TEST(test_single_trip);
    RUN_TEST(test_nearest_elevator);
    RUN_TEST(test_tie_more_passengers);
    RUN_TEST(test_fifo_batch);
    RUN_TEST(test_full_alarm_blocks_boarding);
    RUN_TEST(test_peak_hold);
    RUN_TEST(test_hold_boundaries);
    RUN_TEST(test_maintenance);
    RUN_TEST(test_fire_mode);
    RUN_TEST(test_fire_idle_skips_normal);
    RUN_TEST(test_fire_route_and_normal_after);
    RUN_TEST(test_fire_busy_end_denied);
    RUN_TEST(test_storage);
    RUN_TEST(test_request_validation_and_counts);
    printf("\nSummary: %d checks, %d failures\n", g_checks, g_failures);
    if (g_failures == 0) {
        printf("ALL TESTS PASSED\n");
    } else {
        printf("SOME TESTS FAILED\n");
    }
    return (g_failures == 0) ? 0 : 1;
}
