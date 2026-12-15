# firmware-edge-AI

| Folder      | Purpose                                                  |
|-------------|----------------------------------------------------------|
| `data/`     | Datasets: `raw/`, `processed/`, `external/` (not in git) |
| `ml/`       | Notebooks, training code, exported models, tests         |
| `firmware/` | Embedded code and the converted `.tflite` model          |
| `hil/`      | Hardware-in-the-loop test scripts and configs            |
| `infra/`    | Docker, CI, and helper scripts                           |

## Setup (Windows, PowerShell)

The venv lives at a short path outside the repo because Windows long paths are
disabled on this machine and TensorFlow's install tree exceeds 260 characters.

```powershell
py -3.13 -m venv $HOME\.venvs\edge-ai
& $HOME\.venvs\edge-ai\Scripts\Activate.ps1
python -m pip install --upgrade pip
pip install -r requirements.txt          # or requirements.lock.txt for exact versions
python -m ipykernel install --user --name edge-ai --display-name "Python (edge-ai)"
python infra\scripts\check_env.py        # smoke test incl. TFLite conversion
jupyter lab
```

Pick the **Python (edge-ai)** kernel in Jupyter.

## Firmware (ESP32-S3-DevKitC-1, N16R8)

The firmware is a [PlatformIO](https://platformio.org/) project in `firmware/`, built on
**ESP-IDF** (Espressif's native framework with FreeRTOS, no Arduino). Board settings such as
flash size, octal PSRAM and the USB console live in `firmware/sdkconfig.defaults`.
Install the **PlatformIO IDE** extension in VS Code, or the CLI with `pip install platformio`.

| Wiring (MPU-6050 / OLED / INA219) | ESP32-S3 |
|-----------------------------------|----------|
| VCC                               | 3V3      |
| GND                               | GND      |
| SDA                               | GPIO 8   |
| SCL                               | GPIO 9   |

Connect the board through the USB-C port labelled **USB** (the chip's native
USB; no driver needed on Windows), then:

```bash
pio run -d firmware -t upload     # build and flash
pio device monitor -d firmware    # serial output, 115200 baud (Ctrl+C to quit)
```

On Windows, run `pio device monitor` in PowerShell or cmd: Git Bash isn't an
interactive console for it. If `pio` isn't on the PATH, use `py -3.13 -m platformio`.

**First upload only:** the factory firmware can't be switched into flashing mode
automatically. Hold **BOOT**, press and release **RST**, release **BOOT**, then
upload (the board may show up under a new COM port; `pio device list` shows it).

The current firmware is a board check: it verifies 16 MB flash and 8 MB PSRAM,
scans the I2C bus, reads the MPU-6050's WHO_AM_I register and blinks the RGB LED
green (all checks passed) or red. Press the board's **BOOT** button to print the
report again. CI builds the firmware on every pull request.

The firmware also samples an analog input on GPIO 1 (ADC1 channel 0) at 100 Hz
into a 32-sample sliding window (`firmware/lib/sensor_window/`) and prints the
window mean 10 times per second: a walking skeleton for the later model inference.

Logic lives in `firmware/lib/` so it can be unit tested on the host;
`firmware/src/` is the thin hardware layer.

```bash
pio test -d firmware -e native          # host unit tests, no board needed
pio check -d firmware -e esp32s3-n16r8  # static analysis (cppcheck)
```

## Deployment pipeline

`.github/workflows/firmware.yml` is the commit stage: host unit tests, static
analysis and a single build run on every PR that touches `firmware/`. The build
produces one versioned artifact (`firmware-esp32s3-n16r8-<sha>`: binaries, `SHA256SUMS`,
`build-info.json`, size report). Later stages (hardware-in-the-loop, staged OTA)
promote that exact artifact instead of rebuilding.
