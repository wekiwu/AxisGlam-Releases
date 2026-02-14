#!/usr/bin/env python3
"""
serial_logger.py
Simple serial port logger using pyserial. Saves incoming bytes (and decoded lines when possible) to a logfile.
Usage:
  python serial_logger.py COM5 115200 vendor_usb.log
Options:
  python serial_logger.py --help

Install dependency:
  python -m pip install pyserial
"""
import sys
import argparse
import datetime

try:
    import serial
except Exception as e:
    print("Missing dependency: install with 'python -m pip install pyserial'")
    raise


def parse_args():
    p = argparse.ArgumentParser(description='Serial port logger')
    p.add_argument('port', help='COM port, e.g., COM5')
    p.add_argument('baud', type=int, nargs='?', default=115200, help='Baud rate (default 115200)')
    p.add_argument('logfile', nargs='?', default='serial_usb.log')
    p.add_argument('--timeout', type=float, default=1.0)
    return p.parse_args()


def main():
    args = parse_args()
    print(f"Opening {args.port} @ {args.baud}, logging to {args.logfile}")
    try:
        ser = serial.Serial(args.port, args.baud, timeout=args.timeout)
    except Exception as e:
        print(f"Failed to open serial port: {e}")
        sys.exit(2)

    with open(args.logfile, 'a', encoding='utf-8', errors='replace', buffering=1) as f:
        f.write(f"\n=== Serial log start: {datetime.datetime.utcnow().isoformat()}Z - {args.port} {args.baud} ===\n")
        try:
            while True:
                data = ser.read(4096)
                if not data:
                    continue
                ts = datetime.datetime.utcnow().isoformat() + 'Z'
                # write raw hex line
                f.write(f"{ts} RAW {len(data)} bytes: {data.hex()}\n")
                # try to decode as UTF-8 text and write decoded lines
                try:
                    text = data.decode('utf-8', errors='replace')
                    for line in text.splitlines():
                        f.write(f"{ts} TXT: {line}\n")
                except Exception:
                    pass
        except KeyboardInterrupt:
            print('\nStopped by user')
        finally:
            ser.close()

if __name__ == '__main__':
    main()
