# Portable Serial Proxy (LaserApp tools)

This folder contains a small TCP proxy and a log-diff helper intended to be copied to another Windows machine for network/USB serial capture.

Files:
- `serial_tcp_proxy.py` — TCP proxy that logs bidirectional traffic.
- `diff_serial_logs.py` — Extracts G/M commands from proxy logs and diffs them.
- `run_proxy.bat` / `run_proxy.ps1` — Launchers that create a local venv and run the proxy.

Quick usage (Windows):
1. Copy the entire `tools/portable` folder to the target PC.
2. Open PowerShell in that folder and run:

```powershell
# Example: proxy listening locally on port 9000 forwarding to device 192.168.4.1:23
.\run_proxy.ps1 --listen-port 9000 --target-host 192.168.4.1 --target-port 23 --logfile vendor.log
```

3. Point the vendor app to `localhost:9000` and reproduce the laser-fire action.
4. Repeat for `LaserApp` to collect a second log.
5. Run the diff tool:

```powershell
python diff_serial_logs.py vendor.log laserapp.log
```

Packaging as a single executable (optional):
- Install PyInstaller on a machine with Python and run:

```powershell
python -m pip install pyinstaller
pyinstaller --onefile serial_tcp_proxy.py
```

- Copy the produced `dist/serial_tcp_proxy.exe` to the target machine; it will run without Python installed.

Notes:
- The launchers create a `.venv` in the same folder; that keeps the portable bundle self-contained.
- For USB captures prefer `USBPcap` and `Wireshark` or a serial port monitor if you need RX/TX capture over virtual COM ports.

If you want, I can produce a PyInstaller build here and attach the EXE (requires network access to download build tools), or provide exact packaging commands for Linux/macOS.
