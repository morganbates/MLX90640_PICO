// main.cpp — Pico W + MLX90640: print TA, TMIN, TMAX per frame over USB CDC
#include <stdio.h>
#include "pico/stdlib.h"
#include "pico/stdio_usb.h"
#include "hardware/i2c.h"

extern "C" {
  #include "MLX90640_API.h"
  #include "MLX90640_I2C_Driver.h"
}

// ---------------- configuration ----------------
#define I2C_PORT        i2c0
#define I2C_SDA_PIN     0      // adjust if you wired to GP16/17, etc.
#define I2C_SCL_PIN     1
#define I2C_HZ          1000000

#define MLX_ADDR        0x33
#define MLX_W           32
#define MLX_H           24
#define MLX_PIX         (MLX_W * MLX_H)

#define EMISSIVITY            1.0f
#define TA_OPEN_AIR_SHIFT    -8.0f   // tweak if you like
// ------------------------------------------------

// Wait (up to timeout_ms) for host to open USB CDC
static inline void wait_usb_connected(uint32_t timeout_ms) {
    absolute_time_t until = make_timeout_time_ms(timeout_ms);
    while (!stdio_usb_connected() && absolute_time_diff_us(get_absolute_time(), until) > 0) {
        tight_loop_contents();
    }
}

int main() {
    // ----- USB stdio -----
    stdio_init_all();
    setvbuf(stdout, NULL, _IONBF, 0);    // unbuffered so lines leave immediately
    wait_usb_connected(3000);
    printf("seq,TA_C,Tmin_C,Tmax_C\n");  // CSV header for easy parsing

    // ----- I2C pins & bus -----
    i2c_init(I2C_PORT, I2C_HZ);
    gpio_set_function(I2C_SDA_PIN, GPIO_FUNC_I2C);
    gpio_set_function(I2C_SCL_PIN, GPIO_FUNC_I2C);
    gpio_pull_up(I2C_SDA_PIN);
    gpio_pull_up(I2C_SCL_PIN);

    // MLX90640 driver init (I2C is our i2c0)
    MLX90640_I2CInit();

    // Sensor configuration (matches your working example) :contentReference[oaicite:1]{index=1}
    MLX90640_SetResolution(MLX_ADDR, 3);   // 19-bit
    MLX90640_SetRefreshRate(MLX_ADDR, 3);  // 4 Hz nominal
    MLX90640_SetChessMode(MLX_ADDR);       // chess mode

    // Read & extract EEPROM parameters (once)  :contentReference[oaicite:2]{index=2}
    static uint16_t ee[832];
    static paramsMLX90640 params;
    if (MLX90640_DumpEE(MLX_ADDR, ee) < 0) { printf("ERR DumpEE\n"); }
    if (MLX90640_ExtractParameters(ee, &params) < 0) { printf("ERR ExtractParameters\n"); }

    // Per-frame buffers
    static uint16_t frame_raw[834];
    static float    temps[MLX_PIX];

    uint32_t seq = 0;

    while (true) {
        // Grab one full frame (API handles subpage sequencing)  :contentReference[oaicite:3]{index=3}
        int st = MLX90640_GetFrameData(MLX_ADDR, frame_raw);
        if (st < 0) {
            // transient I2C hiccup at 1 MHz is possible — skip this loop  :contentReference[oaicite:4]{index=4}
            printf("I2C_retry\n");
            continue;
        }

        // Compute ambient and object temps (per-pixel) using the API
        // Ta and CalculateTo per MLX90640 driver docs §3.4  :contentReference[oaicite:5]{index=5}
        float ta = MLX90640_GetTa(frame_raw, &params); // + TA_OPEN_AIR_SHIFT;
        MLX90640_CalculateTo(frame_raw, &params, EMISSIVITY, ta, temps);

        // Optional: correct broken/outlier pixels (API helper)  :contentReference[oaicite:6]{index=6}
        int mode = MLX90640_GetCurMode(MLX_ADDR);
        MLX90640_BadPixelsCorrection(params.brokenPixels, temps, mode, &params);
        MLX90640_BadPixelsCorrection(params.outlierPixels, temps, mode, &params);

        // Find min / max across the 32×24 field
        float tmin = temps[0], tmax = temps[0];
        for (int i = 1; i < MLX_PIX; ++i) {
            float v = temps[i];
            if (v < tmin) tmin = v;
            if (v > tmax) tmax = v;
        }

        // Print one CSV line; easy to read with any serial monitor
        // Use CRLF so VS Code Serial (with CRLF) shows clean lines
        printf("%lu,%.2f,%.2f,%.2f\r\n", (unsigned long)seq++, ta, tmin, tmax);
        // no sleep needed; the device’s refresh rate governs the loop
    }
}
