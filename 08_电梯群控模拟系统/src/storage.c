/*
 * storage.c - 追加式运行日志与二进制快照
 * 负责人：成员 C
 */
#include "elevator.h"
#include <stdio.h>
#include <stdarg.h>
#include <errno.h>

/* 按模拟时间 HH:MM:SS 向运行日志追加一行。 */
void log_event(const char *format, ...)
{
    static int warning_shown = 0;
    FILE *file;
    va_list ap;
    char stamp[16];

    sim_format_clock(g_sim.nowTick, stamp, sizeof(stamp));
    file = fopen(LOG_FILE, "a");
    if (file == NULL) {
        if (!warning_shown) {
            fprintf(stderr, "Warning: cannot append to log file %s.\n", LOG_FILE);
            warning_shown = 1;
        }
        return;
    }
    fprintf(file, "[%s] ", stamp);
    va_start(ap, format);
    vfprintf(file, format, ap);
    va_end(ap);
    fputc('\n', file);
    fclose(file);
}

/* 替换当前模拟状态前，先校验读取到的状态。 */
static int validate_snapshot(const SimState *s)
{
    int i;
    int z;
    int f;
    int d;

    if (s->callCount < 0 || s->callCount > MAX_CALLS) {
        return 0;
    }
    if (s->nextCallId < 1 || s->nowTick < 0) {
        return 0;
    }
    if (s->fireMode != 0 && s->fireMode != 1) {
        return 0;
    }
    if (s->emptyRuns < 0 || s->emptyFloors < 0 || s->fullAlarmCount < 0) {
        return 0;
    }
    for (z = 0; z < ZONE_COUNT; z++) {
        for (f = 0; f <= FLOOR_COUNT; f++) {
            for (d = 0; d < 2; d++) {
                if (s->holdUntil[z][f][d] < 0) {
                    return 0;
                }
            }
        }
    }
    for (i = 0; i < ELEVATOR_COUNT; i++) {
        const Elevator *e = &s->elevators[i];
        if (e->id != i || e->zone != i / ELEVATORS_PER_ZONE ||
            e->number != i % ELEVATORS_PER_ZONE + 1) {
            return 0;
        }
        if (e->isFire != (i == FIRE_ELEVATOR_ID ? 1 : 0)) {
            return 0;
        }
        if (e->capacity != ELEVATOR_CAPACITY || e->load < 0 || e->load > e->capacity) {
            return 0;
        }
        if (e->floor < 1 || e->floor > FLOOR_COUNT) {
            return 0;
        }
        if (e->state < ELEV_IDLE || e->state > ELEV_MAINTENANCE) {
            return 0;
        }
        if (e->fullAlarmTicks < 0 || e->fullAlarmTicks > FULL_ALARM_TICKS) {
            return 0;
        }
        if (e->pickupFloor < 0 || e->pickupFloor > FLOOR_COUNT) {
            return 0;
        }
        if (e->tripDir < -1 || e->tripDir > 1 || e->busyTicks < 0) {
            return 0;
        }
        if (e->state == ELEV_IDLE || e->state == ELEV_MAINTENANCE) {
            if (e->load != 0 || e->tripDir != 0) {
                return 0;
            }
        }
        if (e->state == ELEV_TO_PICKUP) {
            if (e->pickupFloor < 1 || e->pickupFloor > FLOOR_COUNT ||
                (e->tripDir != 1 && e->tripDir != -1)) {
                return 0;
            }
        }
        if (e->state == ELEV_IN_SERVICE) {
            if (e->load <= 0 || (e->tripDir != 1 && e->tripDir != -1)) {
                return 0;
            }
        }
    }
    if (s->fireMode && s->elevators[FIRE_ELEVATOR_ID].state == ELEV_MAINTENANCE) {
        return 0;
    }
    for (i = 0; i < s->callCount; i++) {
        const Call *c = &s->calls[i];
        if (c->id < 1 || c->id >= s->nextCallId) {
            return 0;
        }
        if (c->kind != CALL_NORMAL && c->kind != CALL_RESCUE) {
            return 0;
        }
        if (c->zone < 0 || c->zone >= ZONE_COUNT) {
            return 0;
        }
        if (c->origin < 1 || c->origin > FLOOR_COUNT ||
            c->dest < 1 || c->dest > FLOOR_COUNT || c->origin == c->dest) {
            return 0;
        }
        if (c->direction != (c->dest > c->origin ? 1 : -1)) {
            return 0;
        }
        if (c->passengers < 1 || c->passengers > ELEVATOR_CAPACITY) {
            return 0;
        }
        if (c->arriveTick < 0 || c->pickupTick < 0 || c->finishTick < 0) {
            return 0;
        }
        if (c->assignedElev < -1 || c->assignedElev >= ELEVATOR_COUNT) {
            return 0;
        }
        if (c->status == CALL_WAITING) {
            if (c->pickupTick != 0 || c->finishTick != 0) {
                return 0;
            }
        } else if (c->status == CALL_BOARDED) {
            if (c->assignedElev < 0 || c->pickupTick < c->arriveTick || c->finishTick != 0) {
                return 0;
            }
        } else if (c->status == CALL_DONE) {
            if (c->assignedElev < 0 || c->pickupTick < c->arriveTick ||
                c->finishTick < c->pickupTick) {
                return 0;
            }
        } else {
            return 0;
        }
    }
    return 1;
}

static int load_fail(FILE *file, const char *reason, const char *message)
{
    if (file != NULL) {
        fclose(file);
    }
    printf("%s\n", message);
    log_event("LOAD_FAIL %s", reason);
    return -1;
}

int storage_save(void)
{
    FILE *file;
    unsigned int magic = SNAPSHOT_MAGIC;
    unsigned int version = SNAPSHOT_VERSION;
    unsigned long state_size = (unsigned long)sizeof(SimState);
    int ok = 1;

    file = fopen(DATA_FILE, "wb");
    if (file == NULL) {
        log_event("SAVE_FAIL open");
        return 0;
    }
    if (fwrite(&magic, sizeof(magic), 1, file) != 1 ||
        fwrite(&version, sizeof(version), 1, file) != 1 ||
        fwrite(&state_size, sizeof(state_size), 1, file) != 1 ||
        fwrite(&g_sim, sizeof(g_sim), 1, file) != 1) {
        ok = 0;
    }
    if (fclose(file) != 0) {
        ok = 0;
    }
    if (!ok) {
        log_event("SAVE_FAIL write");
        return 0;
    }
    log_event("SAVE_OK tick=%ld calls=%d", g_sim.nowTick, g_sim.callCount);
    return 1;
}

int storage_load(void)
{
    FILE *file;
    SimState temp;
    unsigned int magic = 0;
    unsigned int version = 0;
    unsigned long state_size = 0;

    errno = 0;
    file = fopen(DATA_FILE, "rb");
    if (file == NULL) {
        if (errno == ENOENT) {
            return 0;
        }
        printf("Could not open %s for reading.\n", DATA_FILE);
        log_event("LOAD_FAIL open");
        return -1;
    }
    if (fread(&magic, sizeof(magic), 1, file) != 1 ||
        fread(&version, sizeof(version), 1, file) != 1 ||
        fread(&state_size, sizeof(state_size), 1, file) != 1) {
        return load_fail(file, "header", "Snapshot file is truncated or unreadable.");
    }
    if (magic != SNAPSHOT_MAGIC) {
        return load_fail(file, "magic", "This file is not an elevator snapshot.");
    }
    if (version != SNAPSHOT_VERSION) {
        return load_fail(file, "version", "The snapshot version is not supported.");
    }
    if (state_size != (unsigned long)sizeof(SimState)) {
        return load_fail(file, "layout", "The snapshot layout differs from this build.");
    }
    if (fread(&temp, sizeof(temp), 1, file) != 1) {
        return load_fail(file, "read", "Snapshot data is incomplete.");
    }
    fclose(file);
    file = NULL;
    if (!validate_snapshot(&temp)) {
        return load_fail(file, "validation", "Snapshot content failed validation.");
    }
    g_sim = temp;
    log_event("LOAD_OK tick=%ld calls=%d", g_sim.nowTick, g_sim.callCount);
    return 1;
}

void storage_menu(void)
{
    long choice;
    int result;
    char clock_text[16];

    while (!ui_eof()) {
        sim_format_clock(g_sim.nowTick, clock_text, sizeof(clock_text));
        printf("\n---------- File and log management ----------\n");
        printf("Time: %s | Calls: %d | Ticks: %ld\n",
               clock_text, g_sim.callCount, g_sim.nowTick);
        printf("1. Save snapshot (%s)\n", DATA_FILE);
        printf("2. Load snapshot (%s) - replaces current state\n", DATA_FILE);
        printf("0. Back\n");
        printf("The run log is appended to %s.\n", LOG_FILE);
        if (!ui_read_int("Select: ", 0, 2, &choice)) {
            return;
        }
        switch ((int)choice) {
            case 0:
                return;
            case 1:
                if (storage_save()) {
                    printf("Snapshot saved to %s.\n", DATA_FILE);
                } else {
                    printf("Snapshot could not be saved to %s.\n", DATA_FILE);
                }
                break;
            case 2:
                result = storage_load();
                if (result == 1) {
                    printf("Snapshot loaded from %s.\n", DATA_FILE);
                } else if (result == 0) {
                    printf("No saved snapshot found. The current state is unchanged.\n");
                } else {
                    printf("Load failed. The current state is unchanged.\n");
                }
                break;
            default:
                break;
        }
    }
}
