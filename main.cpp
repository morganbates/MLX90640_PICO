// main.cpp — Pico W + MLX90640: stream full 32x24 temps as CSV over USB CDC
#include <stdio.h>
#include "pico/stdlib.h"
#include "pico/stdio_usb.h"
#include "hardware/i2c.h"

extern "C" {
  #include "MLX90640_API.h"
  #include "MLX90640_I2C_Driver.h"
}

// ---------------- user knobs ----------------
#define I2C_PORT        i2c0
#define I2C_SDA_PIN     0
#define I2C_SCL_PIN     1
#define I2C_HZ          400000   // 400000 is also fine

#define MLX_ADDR        0x33
#define MLX_W           32
#define MLX_H           24
#define MLX_PIX         (MLX_W * MLX_H)

// scene model
#define EMISSIVITY           0.87f // somewhat arbitrary. Matches HFSTools Thermal Camera. Lower values increase Tmax.
#define OPEN_AIR_TA_SHIFT     8.0f   // tr = Ta - 8°C for open air
// optional: stream every Nth frame if you want less data
#define FRAME_DECIMATION      1      // 1 = every frame

static inline void wait_usb_connected(uint32_t timeout_ms) {
    absolute_time_t until = make_timeout_time_ms(timeout_ms);
    while (!stdio_usb_connected() && absolute_time_diff_us(get_absolute_time(), until) > 0) {
        tight_loop_contents();
    }
}

int main() {
    // ----- stdio over USB -----
    stdio_init_all();
    setvbuf(stdout, NULL, _IONBF, 0);
    wait_usb_connected(3000);

    // ----- I2C -----
    i2c_init(I2C_PORT, I2C_HZ);
    gpio_set_function(I2C_SDA_PIN, GPIO_FUNC_I2C);
    gpio_set_function(I2C_SCL_PIN, GPIO_FUNC_I2C);
    gpio_pull_up(I2C_SDA_PIN);
    gpio_pull_up(I2C_SCL_PIN);

    // MLX init
    MLX90640_I2CInit();
    MLX90640_SetResolution(MLX_ADDR, 3);   // 19-bit
    MLX90640_SetRefreshRate(MLX_ADDR, 3);  // 4 Hz
    MLX90640_SetChessMode(MLX_ADDR);

    static uint16_t ee[832];
    static paramsMLX90640 params;
    if (MLX90640_DumpEE(MLX_ADDR, ee) < 0) { printf("# ERR DumpEE\r\n"); }
    if (MLX90640_ExtractParameters(ee, &params) < 0) { printf("# ERR ExtractParameters\r\n"); }

    static uint16_t frame_raw[834];
    static float temps[MLX_PIX];

    // CSV header
    printf("seq,Ta_C");
    for (int i = 0; i < MLX_PIX; ++i) printf(",t%d", i);
    printf("\r\n");

    uint32_t seq = 0;
    uint32_t decim = 0;

    while (true) {
        if (MLX90640_GetFrameData(MLX_ADDR, frame_raw) < 0) {
            // transient read hiccup; skip frame
            continue;
        }

        // ambient & reflected temp
        float Ta = MLX90640_GetTa(frame_raw, &params);
        float tr = Ta - OPEN_AIR_TA_SHIFT;

        // per-pixel temps
        MLX90640_CalculateTo(frame_raw, &params, EMISSIVITY, tr, temps); 

        // bad/outlier pixel correction in active mode
        int mode = MLX90640_GetCurMode(MLX_ADDR);
        MLX90640_BadPixelsCorrection(params.brokenPixels, temps, mode, &params);
        MLX90640_BadPixelsCorrection(params.outlierPixels, temps, mode, &params);

        if ((decim++ % FRAME_DECIMATION) == 0) {
            // one CSV line: seq,Ta,t0,...,t767
            printf("%lu,%.2f", (unsigned long)seq++, Ta);
            for (int i = 0; i < MLX_PIX; ++i) {
                printf(",%.2f", temps[i]);
            }
            printf("\r\n"); // CRLF for VS Code Serial
        }
        // loop cadence is governed by sensor refresh rate
    }
}
