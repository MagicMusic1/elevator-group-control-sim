/*
 * main.c - 程序入口与主菜单循环
 * 负责人：成员 A
 */
#include "elevator.h"
#include <stdio.h>

int main(void)
{
    long choice;
    int load_result;
    int running = 1;

    sim_init();
    load_result = storage_load();
    if (load_result == 1) {
        printf("Loaded snapshot from %s.\n", DATA_FILE);
        log_event("STARTUP loaded snapshot");
    } else if (load_result == 0) {
        printf("No saved snapshot found. A new simulation was initialized.\n");
        log_event("STARTUP new simulation");
    } else {
        printf("Warning: %s could not be loaded. A new simulation was initialized.\n", DATA_FILE);
        sim_init();
        log_event("STARTUP load failed; new simulation");
    }

    while (running && !ui_eof()) {
        ui_main_menu();
        if (!ui_read_int("Select: ", 0, 8, &choice)) {
            break;
        }
        switch ((int)choice) {
            case 0:
                running = 0;
                break;
            case 1:
                ui_request_menu();
                break;
            case 2:
                ui_sim_menu();
                break;
            case 3:
                elevator_print_status();
                break;
            case 4:
                rules_maintenance_menu();
                break;
            case 5:
                rules_fire_menu();
                break;
            case 6:
                stats_print();
                break;
            case 7:
                storage_menu();
                break;
            case 8:
                ui_rules_summary();
                break;
            default:
                break;
        }
    }

    printf("\n");
    if (storage_save()) {
        printf("Snapshot saved to %s.\n", DATA_FILE);
        log_event("EXIT snapshot saved");
    } else {
        printf("Warning: snapshot could not be saved to %s.\n", DATA_FILE);
        log_event("EXIT snapshot save failed");
    }
    return 0;
}