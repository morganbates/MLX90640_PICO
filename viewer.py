#!/usr/bin/env python3
"""
MLX90640 CSV Viewer (live over USB CDC)

Expected serial line per frame:
  seq,Ta_C,t0,t1,...,t767

Usage:
  python3 mlx90640_viewer.py

Hotkeys:
  a : toggle autoscale (percentile clip 5-95%)
  f : freeze/unfreeze updates
  s : save current frame to CSV and PNG
  q : quit
"""

import sys
import csv
import time
import queue
import threading
import argparse
from dataclasses import dataclass

import numpy as np
import matplotlib
import matplotlib.pyplot as plt

try:
    import serial
except ImportError as e:
    print("pyserial not installed. Try: pip install pyserial", file=sys.stderr)
    raise

# --------- CONFIG ---------
DEFAULT_PORT = "/dev/tty.usbmodem2101"  # Morgan's device path
DEFAULT_BAUD = 921600                   # CDC ignores, but some libs require a value
HEIGHT, WIDTH = 24, 32                  # MLX90640 native layout
READ_TIMEOUT = 1.0                      # seconds
MAX_QUEUE = 5                           # frames to buffer
# --------------------------

@dataclass
class Frame:
    seq: int
    Ta: float
    data: np.ndarray  # shape (HEIGHT, WIDTH)


def serial_reader(port: str, baud: int, out_q: queue.Queue, stop_event: threading.Event):
    ser = None
    last_err = 0.0
    while not stop_event.is_set():
        try:
            if ser is None:
                ser = serial.Serial(port, baudrate=baud, timeout=READ_TIMEOUT)
                # give the device a breath after opening
                time.sleep(0.2)

            line = ser.readline()
            if not line:
                continue

            try:
                text = line.decode(errors="ignore").strip()
            except UnicodeDecodeError:
                continue

            if not text or text.startswith("#"):
                continue

            # Parse CSV
            parts = next(csv.reader([text]))
            if len(parts) < 2 + HEIGHT * WIDTH:
                # Might be the header (seq,Ta_C,t0,...)
                # or a truncated line; skip quietly
                continue

            seq = int(parts[0])
            Ta = float(parts[1])
            pixels = np.array(parts[2:2 + HEIGHT * WIDTH], dtype=np.float32).reshape(HEIGHT, WIDTH)

            fr = Frame(seq=seq, Ta=Ta, data=pixels)
            try:
                out_q.put_nowait(fr)
                # keep queue short
                while out_q.qsize() > MAX_QUEUE:
                    out_q.get_nowait()
            except queue.Full:
                pass

        except serial.SerialException as e:
            # Device unplugged / path wrong. Back off a bit.
            now = time.time()
            if now - last_err > 2.0:
                print(f"[serial] {e}. Retrying...", file=sys.stderr)
                last_err = now
            time.sleep(0.5)
            if ser is not None:
                try:
                    ser.close()
                except Exception:
                    pass
                ser = None
        except Exception as e:
            now = time.time()
            if now - last_err > 2.0:
                print(f"[reader] {e}", file=sys.stderr)
                last_err = now
            # continue reading


def main():
    parser = argparse.ArgumentParser(description="Live viewer for MLX90640 CSV stream over USB CDC")
    parser.add_argument("--port", default=DEFAULT_PORT, help="Serial device path (default: %(default)s)")
    parser.add_argument("--baud", type=int, default=DEFAULT_BAUD, help="Baud rate (default: %(default)s)")
    parser.add_argument("--no-autoscale", action="store_true", help="Disable percentile autoscaling")
    parser.add_argument("--vmin", type=float, default=None, help="Fixed vmin (°C) if autoscale is off")
    parser.add_argument("--vmax", type=float, default=None, help="Fixed vmax (°C) if autoscale is off")
    args = parser.parse_args()

    q_frames: queue.Queue[Frame] = queue.Queue(maxsize=MAX_QUEUE)
    stop = threading.Event()
    t = threading.Thread(target=serial_reader, args=(args.port, args.baud, q_frames, stop), daemon=True)
    t.start()

    # Matplotlib fig
    plt.ion()
    fig, ax = plt.subplots(figsize=(6, 4))
    fig.canvas.manager.set_window_title("MLX90640 Live Viewer")
    im = ax.imshow(np.zeros((HEIGHT, WIDTH), dtype=np.float32), origin="upper", interpolation="nearest")
    cbar = fig.colorbar(im, ax=ax)
    ax.set_title("Waiting for frames...")
    ax.set_xlabel("X")
    ax.set_ylabel("Y")

    autoscale = not args.no_autoscale
    frozen = False
    last_frame: Frame | None = None

    def on_key(event):
        nonlocal autoscale, frozen, last_frame
        if event.key == "a":
            autoscale = not autoscale
            print(f"[viewer] autoscale={'ON' if autoscale else 'OFF'}")
        elif event.key == "f":
            frozen = not frozen
            print(f"[viewer] frozen={'ON' if frozen else 'OFF'}")
        elif event.key == "s" and last_frame is not None:
            ts = time.strftime("%Y%m%d-%H%M%S")
            np.savetxt(f"mlx90640_frame_{ts}.csv", last_frame.data, delimiter=",", fmt="%.2f")
            fig.savefig(f"mlx90640_frame_{ts}.png", dpi=150)
            print(f"[viewer] saved CSV+PNG @ {ts}")
        elif event.key == "q":
            print("[viewer] quitting...")
            plt.close(fig)

    fig.canvas.mpl_connect("key_press_event", on_key)

    try:
        while plt.fignum_exists(fig.number):
            try:
                if not frozen:
                    last_frame = q_frames.get(timeout=0.1)
                else:
                    time.sleep(0.05)
                    continue
            except queue.Empty:
                # no new frame yet
                plt.pause(0.01)
                continue

            frame = last_frame
            data = frame.data

            if autoscale:
                # Robust per-frame scaling (clip 5–95% to avoid single-pixel outliers)
                vmin, vmax = np.nanpercentile(data, [5, 95])
                if vmin == vmax:
                    vmin, vmax = vmin - 1, vmax + 1
            else:
                vmin = args.vmin if args.vmin is not None else np.nanmin(data)
                vmax = args.vmax if args.vmax is not None else np.nanmax(data)
                if vmin == vmax:
                    vmin, vmax = vmin - 1, vmax + 1

            im.set_data(data)
            im.set_clim(vmin=vmin, vmax=vmax)
            cbar.update_normal(im)
            tmin = np.nanmin(data)
            tmax = np.nanmax(data)
            ax.set_title(
            f"seq={frame.seq}  Ta={frame.Ta:.2f}°C  "
            f"Tmin={tmin:.2f}°C  Tmax={tmax:.2f}°C  "
            f"[vmin={vmin:.2f}, vmax={vmax:.2f}]  autoscale={'ON' if autoscale else 'OFF'}"
            )

            plt.pause(0.001)

    finally:
        stop.set()
        t.join(timeout=1.0)


if __name__ == "__main__":
    main()
