// bsp_i2c.h —— 全机唯一 I2C 总线（触摸 FT6336 共用）
#pragma once
#include "driver/i2c_master.h"

i2c_master_bus_handle_t bsp_i2c_bus(void);
