# MLX90640 Pico Thermal Camera

A Raspberry Pi Pico project that streams thermal imaging data from an MLX90640 infrared sensor over USB, with a Python-based live viewer.

## Overview

This project interfaces a **MLX90640 32x24 pixel thermal sensor** with a **Raspberry Pi Pico** (or Pico W) via I2C. Temperature data for all 768 pixels is streamed as CSV over USB CDC at 4 Hz, which can be visualized in real-time using the included Python viewer.

## Hardware Requirements

- Raspberry Pi Pico or Pico W
- MLX90640 thermal sensor (32x24 FIR array)
- I2C connections:
  - SDA: GP0
  - SCL: GP1
  - VCC: 3.3V
  - GND: GND

## Firmware

The Pico firmware (`main.cpp`) handles:

- I2C communication with the MLX90640 at 400 kHz
- Sensor configuration (19-bit resolution, 4 Hz refresh, chess mode)
- Per-pixel temperature calculation with emissivity correction (default: 0.87)
- Bad/outlier pixel correction
- CSV streaming over USB: `seq,Ta_C,t0,t1,...,t767`

### Building

Requires the [Pico SDK](https://github.com/raspberrypi/pico-sdk).

```bash
mkdir build && cd build
cmake ..
make
```

Flash the resulting `mlx90640_pico.uf2` to your Pico.

## Python Viewer

[viewer.py](viewer.py) provides a real-time matplotlib visualization of the thermal data.

### Dependencies

```bash
pip install numpy matplotlib pyserial
```

### Usage

```bash
python3 viewer.py --port /dev/tty.usbmodem2101
```

### Hotkeys

| Key | Action |
|-----|--------|
| `a` | Toggle autoscale (5-95% percentile clipping) |
| `f` | Freeze/unfreeze display |
| `s` | Save current frame to CSV and PNG |
| `q` | Quit |

### Options

```
--port PORT       Serial device path (default: /dev/tty.usbmodem2101)
--baud BAUD       Baud rate (default: 921600)
--no-autoscale    Disable percentile autoscaling
--vmin VMIN       Fixed minimum temperature (°C)
--vmax VMAX       Fixed maximum temperature (°C)
```

## Files

| File | Description |
|------|-------------|
| `main.cpp` | Pico firmware - sensor init and CSV streaming |
| `mlx_i2c_pico.cpp` | I2C driver implementation for Pico SDK |
| `MLX90640_API.c/h` | Melexis sensor API library |
| `MLX90640_I2C_Driver.h` | I2C driver interface header |
| `viewer.py` | Python live thermal viewer |
| `CMakeLists.txt` | CMake build configuration |

## Configuration

Key parameters in `main.cpp`:

```cpp
#define EMISSIVITY        0.87f   // Surface emissivity (adjust for material)
#define OPEN_AIR_TA_SHIFT 8.0f    // Reflected temp offset for open air
#define FRAME_DECIMATION  1       // Stream every Nth frame
```

## License

MLX90640 API files are licensed under Apache 2.0 by Melexis N.V.
