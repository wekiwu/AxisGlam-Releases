#!/usr/bin/env python3
"""
serial_tcp_proxy.py
Simple TCP proxy that logs bidirectional traffic between a client and a target host:port.
Usage:
  python serial_tcp_proxy.py --listen-port 9000 --target-host 192.168.4.1 --target-port 23 --logfile vendor.log
Point the vendor app (or LaserApp) to localhost:9000 while the proxy runs.
"""
import argparse
import asyncio
import datetime

async def relay(reader, writer, log_f, direction):
    try:
        while True:
            data = await reader.read(4096)
            if not data:
                break
            ts = datetime.datetime.utcnow().isoformat() + 'Z'
            log_f.write(f"{ts} {direction} {len(data)} bytes\n")
            # Try text, fall back to hex
            try:
                log_f.write(data.decode('utf-8', errors='replace') + "\n")
            except Exception:
                log_f.write(data.hex() + "\n")
            log_f.flush()
            writer.write(data)
            await writer.drain()
    except Exception as e:
        log_f.write(f"ERROR in relay {direction}: {e}\n")
    finally:
        try:
            writer.close()
            await writer.wait_closed()
        except Exception:
            pass

async def handle_client(client_reader, client_writer, target_host, target_port, logfile_prefix):
    addr = client_writer.get_extra_info('peername')
    logfile = logfile_prefix
    with open(logfile, 'a', buffering=1, encoding='utf-8') as log_f:
        log_f.write(f"\n=== New connection from {addr} to {target_host}:{target_port} at {datetime.datetime.utcnow().isoformat()}Z ===\n")
        try:
            target_reader, target_writer = await asyncio.open_connection(target_host, target_port)
        except Exception as e:
            log_f.write(f"Failed to connect to target: {e}\n")
            client_writer.close()
            await client_writer.wait_closed()
            return
        t1 = asyncio.create_task(relay(client_reader, target_writer, log_f, "CLIENT->TARGET"))
        t2 = asyncio.create_task(relay(target_reader, client_writer, log_f, "TARGET->CLIENT"))
        await asyncio.wait([t1, t2], return_when=asyncio.FIRST_COMPLETED)
        t1.cancel(); t2.cancel()

def parse_args():
    p = argparse.ArgumentParser(description='Simple TCP proxy for logging serial-like traffic')
    p.add_argument('--listen-port', type=int, required=True)
    p.add_argument('--target-host', required=True)
    p.add_argument('--target-port', type=int, required=True)
    p.add_argument('--logfile', default='serial_proxy.log', help='log file path')
    p.add_argument('--bind', default='0.0.0.0', help='bind address for proxy')
    return p.parse_args()

async def start_server(args):
    server = await asyncio.start_server(
        lambda r,w: handle_client(r,w,args.target_host,args.target_port,args.logfile),
        host=args.bind, port=args.listen_port)
    addrs = ','.join(str(sock.getsockname()) for sock in server.sockets)
    print(f"Proxy listening on {addrs} -> {args.target_host}:{args.target_port}, logging to {args.logfile}")
    async with server:
        await server.serve_forever()

def main():
    args = parse_args()
    try:
        asyncio.run(start_server(args))
    except KeyboardInterrupt:
        print('\nProxy stopped')

if __name__ == '__main__':
    main()
