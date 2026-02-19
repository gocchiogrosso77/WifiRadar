# ESP32 CSI Streamer

This project captures Wi-Fi Channel State Information (CSI) in promiscuous mode and streams it over high-speed UART.

## Features

- **Promiscuous Mode**: Captures all Wi-Fi packets on the current channel.
- **CSI Parsing**: Extracts timestamp, RSSI, channel, magnitude, and phase per subcarrier.
- **High Performance**:
  - Uses 2,000,000 baud UART for high data throughput.
  - Computes Magnitude and Phase on-chip (ESP32).
  - Minimal allocation in critical path.
- **Binary Output**: Efficient binary format for high-rate capture.

## Build Instructions

### Prerequisites

- **ESP-IDF**: Version 4.4 or later recommended (Tested with v5.x).
- **Hardware**: ESP32 DevKit or similar.

### Compilation

1.  **Set the Target**:
    ```bash
    idf.py set-target esp32
    ```

2.  **Configuration**:
    The project uses `sdkconfig.defaults` to pre-configure high-performance settings.
    - Default UART Baud Rate: 2,000,000
    - Compiler Optimization: Release (Performance)
    - Logging: Disabled (Level 0) to avoid binary stream corruption.

3.  **Build**:
    ```bash
    idf.py build
    ```

### Flashing

Flash the firmware to your ESP32 board. Replace `COMx` with your actual serial port.

```bash
idf.py -p COMx -b 2000000 flash
```

**Note**: Since the default console baud rate is set to 2,000,000 in `sdkconfig.defaults`, the flasher will try to sync at that speed or lower. 

### Output Capture

Use a tool capable of reading high-speed binary data from the serial port.

**Example Python Script (Receiver)**:

```python
import serial
import struct
import numpy as np

# Configure port
ser = serial.Serial('COMx', 2000000, timeout=1)

while True:
    # Read Sync/Header if implemented (we use raw stream here or look for patterns)
    # The current firmware sends raw packets. You might need to add a sync byte in main.c if stream desyncs.
    # Structure: 
    # [0-3] Timestamp (uint32)
    # [4]   RSSI (int8)
    # [5]   Channel (uint8)
    # [6-7] Count (uint16)
    # [8...] Mag (float * Count)
    # [...] Phase (float * Count)
    
    header = ser.read(8)
    if len(header) < 8: continue
    
    ts, rssi, ch, n_sub = struct.unpack('<IbBH', header)
    
    # Read Payload
    payload_len = n_sub * 4 * 2 # 4 bytes mag + 4 bytes phase per subcarrier
    payload = ser.read(payload_len)
    
    if len(payload) == payload_len:
        floats = struct.unpack(f'<{n_sub*2}f', payload)
        mags = floats[:n_sub]
        phases = floats[n_sub:]
        print(f"Time: {ts}, RSSI: {rssi}, Ch: {ch}, Count: {n_sub}")
```

### Troubleshooting

- **Garbage Output**: Ensure your receiver (monitor) is set to **2,000,000 baud**. 
  - `idf.py monitor -b 2000000`
- **Missing Packets**: If the UART buffer overflows, increase `TX_BUF_SIZE` in `main.c` or reduce packet rate by filtering specific frame types (requires modifying callback).
