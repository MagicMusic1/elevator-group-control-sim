/*
 * elevator.h - 共享数据类型与模块接口
 *
 * 项目：公寓楼电梯群控与应急调度模拟
 * 课程：计算思维与问题求解 A
 * 标准：C99（代码还避免了在 for 循环内声明变量这类仅 C99 支持的写法）
 */

#ifndef ELEVATOR_H
#define ELEVATOR_H

#include <stddef.h>

/* ---------- 楼宇与模拟常量 ---------- */
#define ZONE_COUNT 4
#define ELEVATORS_PER_ZONE 5
#define ELEVATOR_COUNT (ZONE_COUNT * ELEVATORS_PER_ZONE)
#define FLOOR_COUNT 16
#define ELEVATOR_CAPACITY 10
#define MAX_CALLS 512

/* 一个模拟 tick 代表 5 秒。 */
#define TICK_SECONDS 5

/* 满载报警持续 10 秒。 */
#define FULL_ALARM_TICKS 2

/* 高峰高强度规则：同层同向至少 8 人候梯时触发 30 秒保持。 */
#define HIGH_LOAD_THRESHOLD 8
#define HIGH_HOLD_TICKS 6

/* 消防电梯：C 区 5 号梯（从 0 开始的编号为 14）。 */
#define FIRE_ELEVATOR_ZONE 2
#define FIRE_ELEVATOR_ID (FIRE_ELEVATOR_ZONE * ELEVATORS_PER_ZONE + 4)

/* 单次菜单操作最多推进的秒数。 */
#define MAX_ADVANCE_SECONDS 86400L

/* 消防电梯服务所有楼层，但救援请求统一使用 C 区标记。 */
#define ZONE_TAG_C 2

/* 数据文件按当前工作目录的相对路径打开。 */
#define DATA_FILE "elevator_data.dat"
#define LOG_FILE "elevator_log.txt"

#define SNAPSHOT_MAGIC 0x454C5654U
#define SNAPSHOT_VERSION 1U

#define DIR_INDEX(direction) ((direction) > 0 ? 1 : 0)

/* ---------- 枚举状态 ---------- */
typedef enum {
    ELEV_IDLE = 0,
    ELEV_TO_PICKUP = 1,
    ELEV_IN_SERVICE = 2,
    ELEV_MAINTENANCE = 3
} ElevatorState;

typedef enum {
    CALL_WAITING = 0,
    CALL_BOARDED = 1,
    CALL_DONE = 2
} CallStatus;

typedef enum {
    CALL_NORMAL = 0,
    CALL_RESCUE = 1
} CallKind;

/* ---------- 核心结构体 ---------- */
typedef struct {
    int id;                 /* 电梯编号，从 0 开始：0 .. 19 */
    int zone;               /* 0=A，1=B，2=C，3=D */
    int number;             /* 区内编号 1 .. 5 */
    int isFire;             /* 仅 C5 为 1 */
    int floor;              /* 楼层 1 .. 16 */
    int state;              /* 电梯状态 ElevatorState */
    int load;               /* 当前在梯乘客人数 */
    int capacity;           /* 始终等于 ELEVATOR_CAPACITY */
    int fullAlarmTicks;     /* 满载报警剩余 tick 数 */
    int pickupFloor;        /* 状态为 TO_PICKUP 时前往的接客楼层 */
    int tripDir;            /* +1 表示上行，-1 表示下行，无行程时为 0 */
    long busyTicks;         /* 按 TO_PICKUP 或 IN_SERVICE 状态累计的 tick 数 */
} Elevator;

typedef struct {
    int id;                 /* 从 1 开始的唯一编号 */
    int kind;               /* 请求类型 CallKind：普通或救援 */
    int zone;               /* A..D；救援请求始终使用 C 区 */
    int origin;             /* 接客楼层 1 .. 16 */
    int dest;               /* 目的楼层 1 .. 16 */
    int direction;          /* +1 表示上行，-1 表示下行 */
    int passengers;         /* 人数 1 .. ELEVATOR_CAPACITY */
    long arriveTick;        /* 创建时刻（tick） */
    long pickupTick;        /* 上车时刻；未上车时为 0 */
    long finishTick;        /* 送达时刻；未送达时为 0 */
    int status;             /* 请求状态 CallStatus */
    int assignedElev;       /* -1 表示未分配；否则为 0 .. 19 */
} Call;

typedef struct {
    Elevator elevators[ELEVATOR_COUNT];
    Call calls[MAX_CALLS];
    int callCount;
    int nextCallId;
    long nowTick;
    int fireMode;           /* 0 表示关闭，1 表示开启 */
    /* 高峰 30 秒保持的结束 tick，下标为 [区][楼层][上行/下行] */
    long holdUntil[ZONE_COUNT][FLOOR_COUNT + 1][2];
    long emptyRuns;         /* 有去程空驶的派梯次数 */
    long emptyFloors;       /* 上述空驶派梯的楼层距离合计 */
    long fullAlarmCount;    /* 触发满载报警的次数 */
} SimState;

/* 唯一的共享模拟状态定义在 sim.c 中 */
extern SimState g_sim;

/* ---------- 模块 A：sim.c 与 ui.c ---------- */
void sim_init(void);
void sim_step(void);
int sim_advance_seconds(long seconds);
void sim_format_clock(long tick, char *buffer, size_t size);

int ui_eof(void);
int ui_read_int(const char *prompt, long min_value, long max_value, long *value);
void ui_elevator_name(int elevator_id, char *buffer, size_t size);
const char *ui_zone_name(int zone);
void ui_main_menu(void);
void ui_request_menu(void);
void ui_sim_menu(void);
void ui_rules_summary(void);

/* ---------- 模块 A：request.c ---------- */
int request_add_normal(int zone, int origin, int dest, int passengers);
int request_add_rescue(int origin, int dest, int passengers);
void request_get_counts(int *waiting, int *onboard, int *done);
void request_print_list(int include_done);

/* ---------- 模块 B：elevator.c 与 dispatch.c ---------- */
void elevator_update_all(void);
void elevator_print_status(void);
const char *elevator_state_name(int state);
void dispatch_update_peak_holds(void);
void dispatch_tick(void);
int dispatch_hold_active(int zone, int floor, int direction);
void dispatch_note_normal_boarding(int zone, int floor, int direction);

/* ---------- 模块 C：rules.c ---------- */
int rules_enter_maintenance(int elevator_id);
int rules_exit_maintenance(int elevator_id);
int rules_fire_start(void);
int rules_fire_end(void);
void rules_maintenance_menu(void);
void rules_fire_menu(void);

/* ---------- 模块 C：stats.c ---------- */
void stats_print(void);

/* ---------- 模块 C：storage.c ---------- */
void log_event(const char *format, ...);
int storage_save(void);
int storage_load(void);
void storage_menu(void);

#endif /* ELEVATOR_H（头文件保护结束） */
