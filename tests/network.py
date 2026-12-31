#!/usr/bin/env python3
"""Offscreen native networking checks; all endpoints and credentials are disposable."""
import argparse
import heapq
import os
from pathlib import Path
import select
import socket
import subprocess
import sys
import tempfile
import threading
import time

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT))
from build import DEFAULT_SDK, libs


class Relay:
    """One local guest: delay both directions, drop and reorder after startup."""
    def __init__(self, port):
        self.front = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        self.front.bind(('127.0.0.1', 0))
        self.back = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        self.back.bind(('127.0.0.1', 0))
        self.target = ('127.0.0.1', port)
        self.port = self.front.getsockname()[1]
        self.stopped = threading.Event()
        self.blocked = threading.Event()
        self.count = self.dropped = self.reordered = 0
        self.thread = threading.Thread(target=self.run, daemon=True)
        self.thread.start()

    def run(self):
        client, queue = None, []
        while not self.stopped.is_set():
            readable, _, _ = select.select([self.front, self.back], [], [], .002)
            for source in readable:
                data, address = source.recvfrom(65536)
                if source is self.front:
                    client = address
                    dest, address = self.back, self.target
                else:
                    if client is None:
                        continue
                    dest, address = self.front, client
                self.count += 1
                if self.blocked.is_set():
                    self.dropped += 1
                    queue.clear()
                    continue
                if self.count > 20 and self.count % 11 == 0:
                    self.dropped += 1
                    continue
                delay = .008
                if self.count > 20 and self.count % 7 == 0:
                    delay += .025
                    self.reordered += 1
                heapq.heappush(queue, (time.monotonic() + delay, self.count, dest, address, data))
            while queue and queue[0][0] <= time.monotonic():
                _, _, dest, address, data = heapq.heappop(queue)
                dest.sendto(data, address)

    def close(self):
        self.stopped.set()
        self.thread.join(timeout=2)
        self.front.close()
        self.back.close()


def main():
    if os.name == 'posix':
        import resource
        resource.setrlimit(resource.RLIMIT_CORE, (0, 0))
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--sdk', type=Path, default=DEFAULT_SDK)
    parser.add_argument('--unit', action='store_true', help='Only portable codec tests')
    parser.add_argument('--online', action='store_true', help='Focus on the online round coordinator')
    parser.add_argument('--packets', action='store_true', help='Measure actual 2/20-player replication payloads on direct loopback')
    parser.add_argument('--sanitize', action='store_true', help='ASan/UBSan portable codec checks using cc')
    parser.add_argument('--sanitize-online', action='store_true', help='ASan/UBSan on the online coordinator and adapter (Linux)')
    args = parser.parse_args()
    env = dict(os.environ, FW_TEST_OFFSCREEN='1', SDL_AUDIO_DRIVER='dummy')
    env.setdefault('ZIG_GLOBAL_CACHE_DIR', '/tmp/licornus-net-zig-global')
    env.setdefault('ZIG_LOCAL_CACHE_DIR', '/tmp/licornus-net-zig-local')

    def run(command, timeout=180):
        p = subprocess.run(list(map(str, command)), cwd=ROOT, env=env, text=True,
                           stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=timeout)
        if p.returncode:
            raise RuntimeError(f'{command[0]} exited {p.returncode}\n{p.stdout}')
        if p.stdout.strip() and command[0] != 'openssl':
            print(p.stdout.strip(), flush=True)

    with tempfile.TemporaryDirectory(prefix='licornus-network-') as temp:
        temp = Path(temp)
        sanitized = args.sanitize or args.sanitize_online
        compiler = ['cc', '-fsanitize=address,undefined', '-fno-omit-frame-pointer'] if sanitized else ['zig', 'cc']
        flags = ['-std=c11', '-g', '-Wall', '-Wextra', '-Werror', '-Iinclude']
        run([*compiler, *flags, 'src/network_codec.c', 'tests/network_codec.c', '-lm', '-o', temp/'codec'])
        run([temp/'codec'])
        if args.unit or args.sanitize:
            return
        sdk = args.sdk.resolve()
        targets = ['packets'] if args.packets else ['online'] if args.online or args.sanitize_online else ['live', 'online']
        for target in targets:
            extra = ['src/online.c', 'src/pregame.c', 'src/runtime.c'] if target != 'live' else []
            sources = ['src/network.c', 'src/network_codec.c', *extra,
                       'tests/'+{'online': 'online_live.c', 'live': 'network_live.c', 'packets': 'online_packets.c'}[target]]
            if args.sanitize_online:
                objects = []
                for index, source in enumerate(sources):
                    obj = temp/f'{index}.o'
                    run([*compiler, *flags, '-I'+str(sdk/'include'), '-c', source, '-o', obj])
                    objects.append(obj)
                runtimes = [subprocess.check_output(['cc', '-print-file-name='+name], text=True).strip()
                            for name in ('libasan.so', 'libubsan.so')]
                run(['zig', 'cc', *objects, *runtimes, *libs(sdk, False), '-o', temp/target])
            else:
                run(['zig', 'cc', *flags, '-I'+str(sdk/'include'), *sources,
                     *libs(sdk, False), '-o', temp/target])
        run(['openssl', 'req', '-x509', '-newkey', 'rsa:2048', '-nodes', '-days', '1',
             '-subj', '/CN=localhost', '-addext', 'subjectAltName=DNS:localhost,IP:127.0.0.1',
             '-keyout', temp/'key.pem', '-out', temp/'cert.pem'])
        with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as reserve:
            reserve.bind(('127.0.0.1', 0))
            port = reserve.getsockname()[1]
        for target in targets:
            if target == 'packets':
                for players in (2, 20):
                    run([temp/target, temp/'cert.pem', temp/'key.pem', port, port, players], timeout=180)
                for layout in ('pool', 'reordered'):
                    run([temp/target, temp/'cert.pem', temp/'key.pem', port, port, 2, layout], timeout=180)
                continue
            relay = Relay(port)
            try:
                run([temp/target, temp/'cert.pem', temp/'key.pem', port, relay.port], timeout=180)
                assert relay.dropped and relay.reordered
                print(f'PASS {target} impaired path: {relay.dropped} datagrams dropped, {relay.reordered} delayed for reordering')
            finally:
                relay.close()


if __name__ == '__main__':
    main()
