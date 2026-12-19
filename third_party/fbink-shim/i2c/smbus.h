#pragma once
#include <linux/i2c.h>
#include <linux/i2c-dev.h>
#include <sys/ioctl.h>
#include <stdint.h>
static inline int32_t i2c_smbus_read_byte_data(int file, uint8_t command) {
	union i2c_smbus_data data;
	struct i2c_smbus_ioctl_data args = { .read_write = I2C_SMBUS_READ, .command = command, .size = I2C_SMBUS_BYTE_DATA, .data = &data };
	if (ioctl(file, I2C_SMBUS, &args) < 0) return -1;
	return 0x0FF & data.byte;
}
