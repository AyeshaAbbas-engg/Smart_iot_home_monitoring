// BH1750 Light Sensor Simulation for Wokwi
// Responds to I2C commands and returns lux value from slider

#include "wokwi-api.h"
#include <stdio.h>
#include <stdlib.h>

typedef struct {
  pin_t pin_sda;
  pin_t pin_scl;
  uint8_t address;
  uint16_t lux;
  bool measuring;
} chip_state_t;

static bool on_i2c_connect(void *user_data, uint32_t address, bool connect) {
  return true;
}

static uint8_t on_i2c_read(void *user_data) {
  chip_state_t *chip = (chip_state_t *)user_data;
  uint16_t raw = (uint16_t)(chip->lux * 1.2);  // BH1750 raw = lux * 1.2
  static int byte_index = 0;
  uint8_t result;
  if (byte_index == 0) {
    result = (raw >> 8) & 0xFF;
    byte_index = 1;
  } else {
    result = raw & 0xFF;
    byte_index = 0;
  }
  return result;
}

static bool on_i2c_write(void *user_data, uint8_t data) {
  chip_state_t *chip = (chip_state_t *)user_data;
  // Handle BH1750 commands
  if (data == 0x10 || data == 0x11 || data == 0x20) {
    chip->measuring = true;
  } else if (data == 0x01) {
    // Power on
  }
  return true;
}

static void on_i2c_disconnect(void *user_data) {
  // nothing needed
}

void chip_init(void) {
  chip_state_t *chip = malloc(sizeof(chip_state_t));
  chip->lux = attr_init_float("lux", 200);
  chip->measuring = false;

  const i2c_config_t i2c_config = {
    .user_data = chip,
    .address = 0x23,
    .scl = pin_init("SCL", INPUT),
    .sda = pin_init("SDA", INPUT),
    .connect = on_i2c_connect,
    .read = on_i2c_read,
    .write = on_i2c_write,
    .disconnect = on_i2c_disconnect,
  };
  i2c_init(&i2c_config);

  printf("BH1750 initialized at address 0x23\n");
}
