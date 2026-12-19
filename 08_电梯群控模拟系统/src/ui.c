/*
 * ui.c - 菜单打印、输入辅助函数与模块 A 的菜单
 * 负责人：成员 A
 */
#include "elevator.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>

static int g_input_eof = 0;

int ui_eof(void)
{
    return g_input_eof;
}

/* 读取一行：有效行返回 1，遇到 EOF 返回 0，输入过长返回 -1。 */
static int read_input_line(char *buf, size_t size)
{
    size_t length;
    int c;

    if (fgets(buf, (int)size, stdin) == NULL) {
        g_input_eof = 1;
        return 0;
    }
    length = strlen(buf);
    if (length > 0 && buf[length - 1] == '\n') {
        buf[length - 1] = '\0';
    } else {
        c = getchar();
        if (c != '\n' && c != EOF) {
            while (c != '\n' && c != EOF) {
                c = getchar();
            }
            return -1;
        }
    }
    length = strlen(buf);
    if (length > 0 && buf[length - 1] == '\r') {
        buf[length - 1] = '\0';
    }
    return 1;
}

/* 读取 [min, max] 范围内的整数；非法输入会给出说明并要求重试。 */
int ui_read_int(const char *prompt, long min_value, long max_value, long *value)
{
    char buf[128];
    char *p;
    char *end;
    long number;
    int rc;

    for (;;) {
        printf("%s", prompt);
        fflush(stdout);
        rc = read_input_line(buf, sizeof(buf));
        if (rc == 0) {
            return 0;
        }
        if (rc < 0) {
            printf("Input line is too long. Please try again.\n");
            continue;
        }
        p = buf;
        while (*p == ' ' || *p == '\t') {
            p++;
        }
        if (*p == '\0') {
            printf("Input cannot be empty. Please try again.\n");
            continue;
        }
        errno = 0;
        number = strtol(p, &end, 10);
        while (*end == ' ' || *end == '\t' || *end == '\r') {
            end++;
        }
        if (end == p || *end != '\0' || errno == ERANGE) {
            printf("Please enter a whole number.\n");
            continue;
        }
        if (number < min_value || number > max_value) {
            printf("Value must be between %ld and %ld. Please try again.\n", min_value, max_value);
            continue;
        }
        *value = number;
        return 1;
    }
}

/* 将电梯编号转换为 A1 或 C5 这样的名称。 */
void ui_elevator_name(int elevator_id, char *buffer, size_t size)
{
    if (size == 0) {
        return;
    }
    if (elevator_id < 0 || elevator_id >= ELEVATOR_COUNT) {
        snprintf(buffer, size, "?");
        return;
    }
    snprintf(buffer, size, "%c%d",
             'A' + elevator_id / ELEVATORS_PER_ZONE,
             elevator_id % ELEVATORS_PER_ZONE + 1);
}

const char *ui_zone_name(int zone)
{
    static const char names[] = "ABCD";

    if (zone < 0 || zone >= ZONE_COUNT) {
        return "?";
    }
    return &names[zone];
}

void ui_main_menu(void)
{
    int waiting;
    int onboard;
    int done;
    char clock_text[16];

    request_get_counts(&waiting, &onboard, &done);
    sim_format_clock(g_sim.nowTick, clock_text, sizeof(clock_text));
    printf("\n================ Apartment Elevator Group Control ================\n");
    printf("Time: %s | Fire mode: %s | Waiting: %d | Onboard: %d | Done: %d\n",
           clock_text, g_sim.fireMode ? "ON" : "OFF", waiting, onboard, done);
    printf("1. Request management (normal calls, rescue calls, list)\n");
    printf("2. Advance simulation time\n");
    printf("3. Elevator status\n");
    printf("4. Maintenance management\n");
    printf("5. Fire emergency management\n");
    printf("6. Statistics\n");
    printf("7. Save / load data\n");
    printf("8. Rules summary\n");
    printf("0. Save and exit\n");
}

void ui_request_menu(void)
{
    long choice;
    long zone;
    long origin;
    long dest;
    long passengers;
    int id;

    while (!ui_eof()) {
        printf("\n---------- Request management ----------\n");
        printf("1. Add normal call\n");
        printf("2. Add fire rescue call (fire mode only)\n");
        printf("3. List active calls\n");
        printf("4. List all calls\n");
        printf("0. Back\n");
        if (!ui_read_int("Select: ", 0, 4, &choice)) {
            return;
        }
        switch ((int)choice) {
            case 0:
                return;
            case 1:
                if (!ui_read_int("Zone (1=A, 2=B, 3=C, 4=D): ", 1, ZONE_COUNT, &zone)) {
                    return;
                }
                if (!ui_read_int("Origin floor (1-16): ", 1, FLOOR_COUNT, &origin)) {
                    return;
                }
                if (!ui_read_int("Destination floor (1-16): ", 1, FLOOR_COUNT, &dest)) {
                    return;
                }
                if (!ui_read_int("Passengers (1-10): ", 1, ELEVATOR_CAPACITY, &passengers)) {
                    return;
                }
                id = request_add_normal((int)zone - 1, (int)origin, (int)dest, (int)passengers);
                if (id > 0) {
                    printf("Normal call #%d created.\n", id);
                }
                break;
            case 2:
                if (!g_sim.fireMode) {
                    printf("Fire mode is OFF. Start it from the fire emergency menu first.\n");
                    break;
                }
                printf("Rescue calls are served only by the fire elevator C5.\n");
                if (!ui_read_int("Origin floor (1-16): ", 1, FLOOR_COUNT, &origin)) {
                    return;
                }
                if (!ui_read_int("Destination floor (1-16): ", 1, FLOOR_COUNT, &dest)) {
                    return;
                }
                if (!ui_read_int("Passengers (1-10): ", 1, ELEVATOR_CAPACITY, &passengers)) {
                    return;
                }
                id = request_add_rescue((int)origin, (int)dest, (int)passengers);
                if (id > 0) {
                    printf("Rescue call #%d created.\n", id);
                }
                break;
            case 3:
                request_print_list(0);
                break;
            case 4:
                request_print_list(1);
                break;
            default:
                break;
        }
    }
}

void ui_sim_menu(void)
{
    long choice;
    long seconds;
    long minutes;
    char clock_text[16];

    while (!ui_eof()) {
        sim_format_clock(g_sim.nowTick, clock_text, sizeof(clock_text));
        printf("\n---------- Advance simulation ----------\n");
        printf("Current time: %s\n", clock_text);
        printf("1. Step 5 seconds\n");
        printf("2. Advance N seconds (multiple of 5)\n");
        printf("3. Advance N minutes\n");
        printf("0. Back\n");
        if (!ui_read_int("Select: ", 0, 3, &choice)) {
            return;
        }
        switch ((int)choice) {
            case 0:
                return;
            case 1:
                sim_advance_seconds(TICK_SECONDS);
                break;
            case 2:
                if (!ui_read_int("Seconds (5-86400, multiple of 5): ", 5, MAX_ADVANCE_SECONDS, &seconds)) {
                    return;
                }
                if (seconds % TICK_SECONDS != 0) {
                    printf("Seconds must be a multiple of %d.\n", TICK_SECONDS);
                    break;
                }
                if (!sim_advance_seconds(seconds)) {
                    printf("Advance was rejected by the simulation.\n");
                }
                break;
            case 3:
                if (!ui_read_int("Minutes (1-1440): ", 1, 1440, &minutes)) {
                    return;
                }
                if (!sim_advance_seconds(minutes * 60L)) {
                    printf("Advance was rejected by the simulation.\n");
                }
                break;
            default:
                break;
        }
        if (!ui_eof()) {
            sim_format_clock(g_sim.nowTick, clock_text, sizeof(clock_text));
            printf("Simulation time is now %s.\n", clock_text);
        }
    }
}

void ui_rules_summary(void)
{
    printf("\n==================== Rules Summary ====================\n");
    printf("Building: %d zones (A-D), %d elevators per zone, %d floors.\n",
           ZONE_COUNT, ELEVATORS_PER_ZONE, FLOOR_COUNT);
    printf("Elevator capacity: %d passengers; speed: 1 floor per 5 s. No door time is modeled.\n",
           ELEVATOR_CAPACITY);
    printf("Fire elevator: C5, the only fire elevator. Normally it is a C-zone elevator.\n");
    printf("Time tick: 5 s. Peak periods: 07:00-08:00, 11:30-13:30, 17:00-18:00.\n");
    printf("\nDispatch of an idle elevator:\n");
    printf("- Serves only its own zone (except rescue duty of the fire elevator).\n");
    printf("- Each dispatch picks the best (idle elevator, waiting floor/direction) pair.\n");
    printf("- Pair order: smaller empty travel distance, more waiting passengers, earlier oldest\n");
    printf("  call, lower floor, up before down, lower elevator number.\n");
    printf("- The chosen elevator reserves calls at that floor and direction, FIFO, up to capacity.\n");
    printf("- While traveling to a pickup floor it does not pick up other calls.\n");
    printf("- While carrying passengers it may pick up compatible waiting calls at floors it passes\n");
    printf("  when load < capacity, the alarm is off, and the floor is not under a peak hold.\n");
    printf("- It serves all onboard destinations in the trip direction, then becomes idle.\n");
    printf("\nPeak high-intensity rule:\n");
    printf("- At least %d unassigned waiting normal passengers at one floor and direction is high intensity.\n",
           HIGH_LOAD_THRESHOLD);
    printf("- During a peak period a 30 s hold starts for that floor and direction.\n");
    printf("- During the hold, idle dispatch and opportunistic boarding ignore that floor/direction.\n");
    printf("- After the hold, the floor is eligible; if a batch still leaves >= %d passengers, a new hold starts.\n",
           HIGH_LOAD_THRESHOLD);
    printf("- Off-peak there is no 30 s hold.\n");
    printf("\nFull load, maintenance, and fire mode:\n");
    printf("- Reaching capacity starts a %d s full-load alarm; no new boarding or dispatch during it.\n",
           FULL_ALARM_TICKS * TICK_SECONDS);
    printf("- Maintenance is allowed only for an idle, empty elevator; it is not dispatched while in maintenance.\n");
    printf("- C5 cannot enter maintenance during fire mode; fire mode cannot start if C5 is in maintenance.\n");
    printf("- In fire mode C5 serves only rescue calls, after finishing any current trip.\n");
    printf("- Rescue calls are served oldest first, batched by pickup floor and direction, up to capacity.\n");
    printf("- Fire mode ends only when C5 is idle and no rescue call is waiting or onboard.\n");
    printf("\nSimplifications: no B/C gate walk, no physical door/acceleration model, no cross-zone transfer.\n");
}