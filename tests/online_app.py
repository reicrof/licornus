#!/usr/bin/env python3
"""Run two actual Licornus applications offscreen through two online rounds."""
import argparse
import os
from pathlib import Path
import re
import socket
import subprocess
import tempfile
import time
from network import Relay

ROOT = Path(__file__).resolve().parents[1]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--render', action='store_true', help='Use offscreen Vulkan instead of rendererless apps')
    parser.add_argument('--reconnect', action='store_true', help='Interrupt the guest path for six seconds during play')
    parser.add_argument('--build', type=Path, default=ROOT/'build/linux-x64-release')
    args = parser.parse_args()
    executable = args.build.resolve()/'app'/('licornus.exe' if os.name == 'nt' else 'licornus')
    logs = ROOT/'build/test-logs/multiplayer'
    logs.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix='licornus-online-app-') as tmp:
        tmp = Path(tmp)
        subprocess.run(['openssl', 'req', '-x509', '-newkey', 'rsa:2048', '-nodes', '-days', '1',
                        '-subj', '/CN=localhost', '-addext', 'subjectAltName=DNS:localhost,IP:127.0.0.1',
                        '-keyout', str(tmp/'key.pem'), '-out', str(tmp/'cert.pem')],
                       check=True, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as reserve:
            reserve.bind(('127.0.0.1', 0))
            port = reserve.getsockname()[1]
        relay = Relay(port)
        env = {k: v for k, v in os.environ.items() if not k.startswith(('LC_', 'LICORNUS_'))}
        env.update(FW_TEST_OFFSCREEN='1', SDL_AUDIO_DRIVER='dummy')
        if args.reconnect: env['LC_NET_REALTIME'] = '1'
        common = [str(executable), '--players', '20', '--address', '127.0.0.1',
                  '--roots', str(tmp/'cert.pem'), '--net-test-render' if args.render else '--net-test']
        processes, streams = [], []
        try:
            for role in ('host', 'join'):
                log = logs/f'online-app-{role}{"-render" if args.render else ""}.log'
                stream = log.open('w'); streams.append(stream)
                command = common + ['--'+role, 'quick_tap', '--name', 'Host' if role == 'host' else 'Guest',
                                    '--port', str(port if role == 'host' else relay.port)]
                if role == 'host':
                    command += ['--cert', str(tmp/'cert.pem'), '--key', str(tmp/'key.pem')]
                captures = logs/'online-captures'/role
                captures.mkdir(parents=True, exist_ok=True)
                process = subprocess.Popen(command, env=dict(env, LICORNUS_PROFILE=str(tmp/(role+'.sav')),
                                            LC_CAPTURE_DIR=str(captures)),
                                           stdout=stream, stderr=subprocess.STDOUT)
                processes.append((process, log))
                if role == 'host':
                    time.sleep(.5)
            deadline = time.monotonic() + (220 if args.render or args.reconnect else 150)
            blackout = None
            while any(p.poll() is None for p, _ in processes):
                if args.reconnect:
                    guest_log = processes[1][1].read_text()
                    if blackout is None and 'ONLINE_PHASE run=1 phase=3' in guest_log:
                        blackout = time.monotonic()
                        relay.blocked.set()
                    if blackout and time.monotonic() - blackout >= 6:
                        relay.blocked.clear()
                for p, log in processes:
                    if p.poll() not in (None, 0):
                        raise AssertionError(f'{log}\n{log.read_text()}')
                if time.monotonic() > deadline:
                    raise TimeoutError('\n'.join(f'{log}\n{log.read_text()}' for _, log in processes))
                time.sleep(.1)
            rounds = []
            for process, log in processes:
                assert process.returncode == 0, log.read_text()
                text = log.read_text()
                assert 'PASS online application' in text, text
                matches = re.findall(r'ONLINE_RESULT run=(\d+) winner=(-?\d+) tick=(\d+) badges=(\d+) local=(\d+) count=(\d+).*hud=(.*)', text)
                assert len(matches) == 2, text
                assert re.findall(r'wins=(\d+) hud=', text) == ['1', '2'], text
                rounds.append(matches)
                if args.reconnect and log == processes[1][1]:
                    links = re.findall(r'ONLINE_LINK state=(\d+) id=(\d+)', text)
                    assert any(state == '2' for state, _ in links), text
                    resumed = [identity for state, identity in links if state == '1' and identity != '0']
                    assert len(resumed) >= 2 and len(set(resumed)) == 1, text
            for host, guest in zip(*rounds):
                assert host[:4] == guest[:4] and host[5:] == guest[5:], (host, guest)
                assert host[4] == '0' and guest[4] == '1', (host, guest)
                assert host[1] == '1', 'Only the remote guest presses the button'
            assert relay.dropped and relay.reordered
            print('PASS actual online apps: two matching results, local slots, rematch, TLS and impaired guest path')
            print(f'PASS offscreen={args.render}; dropped={relay.dropped}, reordered={relay.reordered}')
        finally:
            for process, _ in processes:
                if process.poll() is None: process.terminate()
            for process, _ in processes:
                try: process.wait(timeout=5)
                except subprocess.TimeoutExpired:
                    process.kill(); process.wait(timeout=5)
            for stream in streams: stream.close()
            relay.close()


if __name__ == '__main__':
    main()
