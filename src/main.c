/*
 * Copyright (c) 2016 Intel Corporation
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include <stdio.h>
#include <zephyr/kernel.h>
#include <zephyr/devicetree.h>
#include <zephyr/drivers/gpio.h>
#include <zephyr/drivers/i2c.h>
#include <zephyr/drivers/sensor.h>
#include <zephyr/logging/log.h>

/* 1000 msec = 1 sec */
#define SLEEP_TIME_MS   2000

/* The devicetree node identifier for the "led0" alias. */
#define LED0_NODE DT_ALIAS(led0)
#define IMU_NODE DT_ALIAS(imu0)

#if !DT_NODE_EXISTS(IMU_NODE)
#error "imu0 alias is not defined in the devicetree"
#endif

static const struct gpio_dt_spec led = GPIO_DT_SPEC_GET(LED0_NODE, gpios);
static const struct device *imu = DEVICE_DT_GET(IMU_NODE);
static const struct device *i2c_bus = DEVICE_DT_GET(DT_NODELABEL(i2c30));

#define LSM6DSL_WHO_AM_I_REG 0x0F
#define LSM6DSL_I2C_ADDR 0x6A

LOG_MODULE_REGISTER(imu_app);

int main(void)
{
    int ret;
    bool led_state = true;

    printk("I2C bus ready: %d, IMU ready: %d\n\r",
           device_is_ready(i2c_bus), device_is_ready(imu));

    if (device_is_ready(i2c_bus)) {
        uint8_t who_am_i = 0;
        ret = i2c_reg_read_byte(i2c_bus, LSM6DSL_I2C_ADDR,
                                LSM6DSL_WHO_AM_I_REG, &who_am_i);
        if (ret == 0) {
            printk("Raw WHO_AM_I = 0x%02x\n\r", who_am_i);
        } else {
            printk("Raw WHO_AM_I read failed: %d\n\r", ret);
        }
    } else {
        printk("I2C bus not ready, skipping WHO_AM_I probe\n\r");
    }

    printk("Starting app\n\r");

    if (!gpio_is_ready_dt(&led)) {
        printk("LED GPIO not ready\n\r");
        return 0;
    }

    ret = gpio_pin_configure_dt(&led, GPIO_OUTPUT_ACTIVE);
    if (ret < 0) {
        printk("Failed to configure LED GPIO: %d\n\r", ret);
        return 0;
    }

    if (!device_is_ready(imu)) {
        printk("IMU device not ready, continuing without IMU\n\r");
    }

    /* Bluetooth removed: firmware now prints IMU data to console only */

    while (1) {
        struct sensor_value accel_x, accel_y, accel_z;
        struct sensor_value gyro_x, gyro_y, gyro_z;

        if (device_is_ready(imu)) {
            ret = sensor_sample_fetch(imu);
            if (ret < 0) {
                printk("Failed to fetch IMU sample: %d\n\r", ret);
            } else {
                sensor_channel_get(imu, SENSOR_CHAN_ACCEL_X, &accel_x);
                sensor_channel_get(imu, SENSOR_CHAN_ACCEL_Y, &accel_y);
                sensor_channel_get(imu, SENSOR_CHAN_ACCEL_Z, &accel_z);
                sensor_channel_get(imu, SENSOR_CHAN_GYRO_X, &gyro_x);
                sensor_channel_get(imu, SENSOR_CHAN_GYRO_Y, &gyro_y);
                sensor_channel_get(imu, SENSOR_CHAN_GYRO_Z, &gyro_z);

                printk("accel: %d.%06d, %d.%06d, %d.%06d; gyro: %d.%06d, %d.%06d, %d.%06d\n\r",
                       accel_x.val1, accel_x.val2,
                       accel_y.val1, accel_y.val2,
                       accel_z.val1, accel_z.val2,
                       gyro_x.val1, gyro_x.val2,
                       gyro_y.val1, gyro_y.val2,
                       gyro_z.val1, gyro_z.val2);

                /* IMU data already printed to console above */
            }
        } else {
            printk("Skipping IMU read because IMU is not ready\n\r");
        }

        ret = gpio_pin_toggle_dt(&led);
        if (ret < 0) {
            return 0;
        }

        led_state = !led_state;
        k_msleep(SLEEP_TIME_MS);
    }

    return 0;
}
