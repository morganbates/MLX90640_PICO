// main.cpp — Pico W + MLX90640 framed USB streamer (I2C0 on GPIO0/1)
#include <stdio.h>
#include "pico/stdlib.h"
#include "pico/stdio_usb.h"
#include "hardware/i2c.h"

extern "C" {
  #include "MLX90640_API.h"
  #include "MLX90640_I2C_Driver.h"   // implemented by your mlx_i2c_pico.cpp
}

// ---------------- configuration ----------------
#define I2C_PORT        i2c0
#define I2C_SDA_PIN     0      // << your wiring
#define I2C_SCL_PIN     1      // << your wiring
#define I2C_HZ          1000000

#define MLX_ADDR        0x33
#define MLX_W           32
#define MLX_H           24
#define MLX_PIX         (MLX_W * MLX_H)

#define EMISSIVITY            0.95f
#define TA_OPEN_AIR_SHIFT    -8.0f   // tweak if you like
// ------------------------------------------------

// Framed stream header (must match the C# viewer)
struct __attribute__((packed)) FrameHeader {
    uint32_t magic;   // 0x46304630 ("F0F0" LE)
    uint16_t w;       // 32
    uint16_t h;       // 24
    uint32_t seq;     // frame counter
    float t_min;      // frame min
    float t_max;      // frame max
    float ta;         // ambient
};
static const uint32_t HDR_MAGIC = 0x46304630;
static const uint8_t  END_TAG[4] = { 'E','N','D','\n' };
static_assert(sizeof(FrameHeader) == 24, "FrameHeader must be 24 bytes");

// Tiny helper: wait (up to timeout_ms) for host to open USB CDC
static inline void wait_usb_connected(uint32_t timeout_ms) {
    absolute_time_t until = make_timeout_time_ms(timeout_ms);
    while (!stdio_usb_connected() && absolute_time_diff_us(get_absolute_time(), until) > 0) {
        tight_loop_contents();
    }
}

int main() {
    // ----- USB stdio -----
    stdio_init_all();
    setvbuf(stdout, NULL, _IONBF, 0);    // unbuffered so bytes leave immediately
    wait_usb_connected(3000);
    printf("HELLO (MLX90640 streamer starting)\n");

    // ----- I2C pins & bus -----
    i2c_init(I2C_PORT, I2C_HZ);
    gpio_set_function(I2C_SDA_PIN, GPIO_FUNC_I2C);
    gpio_set_function(I2C_SCL_PIN, GPIO_FUNC_I2C);
    gpio_pull_up(I2C_SDA_PIN);
    gpio_pull_up(I2C_SCL_PIN);

    // MLX90640 driver init (this just sets internal state; bus is our i2c0)
    MLX90640_I2CInit();

    // Sensor configuration (mirrors the working examples)
    MLX90640_SetResolution(MLX_ADDR, 3);   // 19-bit
    MLX90640_SetRefreshRate(MLX_ADDR, 6);  // 32 Hz nominal
    MLX90640_SetChessMode(MLX_ADDR);       // chess mode

    // Read & extract EEPROM parameters (once)
    static uint16_t ee[832];
    static paramsMLX90640 params;
    if (MLX90640_DumpEE(MLX_ADDR, ee) < 0) { printf("ERR DumpEE\n"); }
    if (MLX90640_ExtractParameters(ee, &params) < 0) { printf("ERR ExtractParameters\n"); }

    // Per-frame buffers
    static uint16_t frame_raw[834];
    static float    temps[MLX_PIX];

    uint32_t seq = 0;

    while (true) {
        // Grab one frame (API handles subpage sequencing)
        int st = MLX90640_GetFrameData(MLX_ADDR, frame_raw);
        if (st < 0) {
            // transient I2C hiccup at 1 MHz is possible — skip this loop
            printf("I2C retry\n");
            continue;
        }

        float ta = MLX90640_GetTa(frame_raw, &params) + TA_OPEN_AIR_SHIFT;
        MLX90640_CalculateTo(frame_raw, &params, EMISSIVITY, ta, temps);

        int mode = MLX90640_GetCurMode(MLX_ADDR);
        MLX90640_BadPixelsCorrection(params.brokenPixels, temps, mode, &params);
        MLX90640_BadPixelsCorrection(params.outlierPixels, temps, mode, &params);

        // Min/max for the frame
        float tmin = temps[0], tmax = temps[0];
        for (int i = 1; i < MLX_PIX; ++i) {
            float v = temps[i];
            if (v < tmin) tmin = v;
            if (v > tmax) tmax = v;
        }

        // Build & send header + payload + trailer
        FrameHeader hdr { HDR_MAGIC, MLX_W, MLX_H, seq++, tmin, tmax, ta };
        fwrite(&hdr, 1, sizeof(hdr), stdout);
        fwrite(temps, sizeof(float), MLX_PIX, stdout);
        fwrite(END_TAG, 1, sizeof(END_TAG), stdout);
        fflush(stdout);
    }
}
