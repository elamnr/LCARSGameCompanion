#pragma once

#include "i2c_bsp.h"

void Custom_PmicPortInit(I2cMasterBus *i2cbus,uint8_t dev_addr);
void Custom_PmicRegisterInit(void);
void Axp2101_isChargingTask(void *arg);

void Axp2101_SetAldo2(uint8_t vol);

typedef struct {
    bool present;     // a battery is connected
    bool charging;
    bool full;        // charger reports done
    bool usb;         // USB power is plugged in
    int percent;      // 0..100, or -1 if unknown
    int millivolts;   // battery voltage
} battery_info_t;

void Pmic_ReadBattery(battery_info_t *out);
void Axp2101_SetAldo3(uint8_t vol);


