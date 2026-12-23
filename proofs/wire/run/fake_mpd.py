#!/usr/bin/env python3
"""A fake Music Player Daemon on a unix socket (a build machine's tool): fake_mpd.py SOCKET"""
import os, socketserver, sys

state = {'state': 'stop', 'elapsed': 0}

class Conn(socketserver.StreamRequestHandler):
    def handle(self):
        self.wfile.write(b'OK MPD 0.24.0\n')
        cmds = []
        for raw in self.rfile:
            line = raw.decode().rstrip('\n')
            if line == 'command_list_begin':
                cmds = []
                continue
            if line != 'command_list_end':
                cmds.append(line)
                continue
            out = ''
            for c in cmds:
                if c.startswith('play'):
                    state.update(state='play')
                elif c == 'stop':
                    state.update(state='stop')
                elif c == 'status':
                    state['elapsed'] += 1
                    out += f"state: {state['state']}\n" + (f"bitrate: 128\nelapsed: {state['elapsed']}.0\n" if state['state'] == 'play' else '')
            self.wfile.write((out + 'OK\n').encode())

class Server(socketserver.ThreadingMixIn, socketserver.UnixStreamServer):
    daemon_threads = True

if os.path.exists(sys.argv[1]):
    os.unlink(sys.argv[1])
Server(sys.argv[1], Conn).serve_forever()
