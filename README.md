# Model Rocket Telemetry System

An Arduino Nano reads a BMP085 pressure sensor and an MPU9250 inertial sensor on a breadboard. The firmware sends timestamped readings to a laptop over USB. A standalone C++ viewer displays the MPU9250 readings live in the terminal.

## Prototype layout

```mermaid
flowchart TB
    subgraph Board["Breadboard"]
        IMU["MPU9250 · upper left<br/>Acceleration and rotation rate"]
        BMP["BMP085 · upper right<br/>Temperature and pressure"]
        IMU --- BUS["Shared I²C bus · SDA and SCL"]
        BMP --- BUS
        BUS --- NANO["Arduino Nano · lower center"]
    end
    NANO -->|"USB serial · 115200 baud"| MAC["Laptop · C++ live viewer"]
```

The layout follows the prototype photo. Verify power, ground, and voltage requirements against the specific sensor breakout boards before wiring.

## What the firmware measures

- **MPU9250** supplies X, Y, and Z acceleration in g and X, Y, and Z rotation rates in degrees per second.
- **BMP085** supplies temperature and pressure. The Nano averages 30 pressure readings at startup to set the zero-height reference, then estimates relative height from changes in pressure.
- **Arduino Nano** timestamps each sample in milliseconds since startup and sends up to about 10 rows per second over USB. The laptop viewer extracts the timestamp and six MPU9250 values and prints each sample as it arrives. It creates no CSV file.

The project firmware is in [Model-Rocket-Telemetry-System](https://github.com/PanthT/Model-Rocket-Telemetry-System). `BMP.cpp` contains Arduino setup, sampling, and USB output. `RF.cpp` and `RF.h` contain the separate radio transmit path. The live viewer uses USB and requires no radio hardware.

## Run the live viewer on macOS

1. Connect the Nano over USB and run the project firmware. In Arduino IDE, use **Tools → Port** to identify the board's serial device. Close Serial Monitor before opening that port with the viewer.
2. From the folder containing [analyze_mpu9250.cpp](analyze_mpu9250.cpp), compile it with a C++17 compiler.

   ```sh
   c++ -std=c++17 -Wall -Wextra -pedantic analyze_mpu9250.cpp -o mpu9250_stream
   ```

3. Run the viewer, replacing the example path with your Arduino's port.

   ```sh
   ./mpu9250_stream /dev/cu.usbserial-...
   ```

   One example line from simulated input:

   ```text
   100 ms | acceleration (g) X=0 Y=0 Z=1 | rotation rate (deg/s) X=3 Y=4 Z=12
   ```

4. Press **Ctrl+C** to stop.

## Bench check

Start with the board flat and still. The combined acceleration magnitude should be near 1 g and the three gyro readings should be near zero. Slowly tilt the board, then hold it still again. The acceleration components should redistribute across axes, and the gyro should respond during the tilt and settle when rotation stops.

The C++ viewer has been compiled and its output checked with simulated serial input. The live USB connection has yet to be verified with the physical prototype.
