#include <stdio.h>
#include "pico/stdlib.h"
#include "hardware/i2c.h"

// Force C linkage for MLX prototypes
extern "C" {
#include "MLX90640_I2C_Driver.h"
}

// ---- Pins / bus ----
// Use your wiring; 0/1 is fine (SDA=GP0, SCL=GP1). Many examples use 16/17.
#ifndef MLX_I2C
#define MLX_I2C  i2c0
#endif
#ifndef SDA_PIN
#define SDA_PIN  0   // change to 16 if you wired SDA on GP16
#endif
#ifndef SCL_PIN
#define SCL_PIN  1   // change to 17 if you wired SCL on GP17
#endif

static int i2c_khz = 800; // try 1000 (1 MHz). If flaky, use 400.

extern "C" void MLX90640_I2CInit(void) {
    i2c_init(MLX_I2C, i2c_khz * 1000);
    gpio_set_function(SDA_PIN, GPIO_FUNC_I2C);
    gpio_set_function(SCL_PIN, GPIO_FUNC_I2C);
    gpio_pull_up(SDA_PIN);
    gpio_pull_up(SCL_PIN);
}

extern "C" void MLX90640_I2CFreqSet(int freq_khz) {
    i2c_khz = freq_khz;
    i2c_set_baudrate(MLX_I2C, freq_khz * 1000);
}

extern "C" int MLX90640_I2CRead(uint8_t slaveAddr,
                                uint16_t startAddress,
                                uint16_t nWords,
                                uint16_t *data) {
    // Set 16-bit register pointer (big-endian), hold bus (no STOP)
    uint8_t cmd[2] = {
        (uint8_t)(startAddress >> 8),
        (uint8_t)(startAddress & 0xFF)
    };
    int w = i2c_write_blocking(MLX_I2C, slaveAddr, cmd, 2, /*nostop*/ true);
    if (w != 2) return -1;

    // Single bulk read of 2*nWords bytes, then byte-swap each word
    int r = i2c_read_blocking(MLX_I2C, slaveAddr, (uint8_t*)data, 2 * nWords, /*nostop*/ false);
    if (r != (int)(2 * nWords)) return -1;

    for (uint16_t i = 0; i < nWords; ++i) {
        data[i] = __builtin_bswap16(data[i]); // device is big-endian
    }
    return 0;
}

extern "C" int MLX90640_I2CWrite(uint8_t slaveAddr,
                                 uint16_t writeAddress,
                                 uint16_t value) {
    uint8_t buf[4] = {
        (uint8_t)(writeAddress >> 8),
        (uint8_t)(writeAddress & 0xFF),
        (uint8_t)(value >> 8),
        (uint8_t)(value & 0xFF)
    };
    int w = i2c_write_blocking(MLX_I2C, slaveAddr, buf, 4, /*nostop*/ false);
    return (w == 4) ? 0 : -1;
}

extern "C" int MLX90640_I2CGeneralReset(void) {
    // Most reference drivers do nothing here; return success.
    return 0;
}
