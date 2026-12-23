#!/usr/bin/env python3
"""The module host against modules that misbehave (a build machine's test):  hostile.py DRIVER

Each module is made here, byte by byte: it starts well and one export does wrong. After each fault the same host
loads the module again and it answers."""
import subprocess, sys, tempfile, time

def v(n):
    out = b''
    while n > 127:
        out, n = out + bytes([n & 127 | 128]), n >> 7
    return out + bytes([n])
section = lambda i, b: bytes([i]) + v(len(b)) + b
vec = lambda items: v(len(items)) + b''.join(items)
text = lambda s: v(len(s)) + s.encode()

def module(tick=b'', start=b'\x42\x00', tool=b'\x42\x00', imports=()):
    """tick: () body; start, tool: bodies that leave an i64."""
    types = [b'\x60\x00\x00', b'\x60\x00\x01\x7e', b'\x60\x01\x7e\x00', b'\x60\x01\x7f\x01\x7f', b'\x60\x02\x7f\x7f\x01\x7e']
    bodies = [('_initialize', 0, b''), ('nina_start', 1, start), ('nina_tick', 2, tick), ('nina_in', 3, b'\x41\x10'), ('nina_tool', 4, tool)]
    n = len(imports)
    out = b'\0asm\1\0\0\0' + section(1, vec(types))
    if imports:
        out += section(2, vec([text(m) + text(f) + b'\x00\x00' for m, f in imports]))
    out += section(3, vec([v(t) for _, t, _ in bodies])) + section(5, b'\x01\x00\x01')
    out += section(7, vec([text(name) + b'\x00' + v(n + i) for i, (name, _, _) in enumerate(bodies)] + [text('memory') + b'\x02\x00']))
    return out + section(10, vec([v(len(b) + 2) + b'\x00' + b + b'\x0b' for _, _, b in bodies]))

SPIN = b'\x03\x40\x0c\x00\x0b'                                # loop br 0
DEEP = b'\x42\x00\x10\x02'                                    # nina_tick calls itself
OUTSIDE = b'\x41\x7f\x28\x02\x00\x1a'                         # a read at 4 GiB - 1
UNREACHABLE = b'\x00'
GROW = b'\x03\x40\x41\x01\x40\x00\x41\x7f\x47\x0d\x00\x0b'    # memory.grow until it is refused
FAR = b'\x42\x80\x80\x80\x80\x80\x80\x80\x80\x70\x42\x05\x84'  # an answer that points outside the memory

def run(name, wasm, op, want, more=lambda words, ms, pages: True):
    with tempfile.NamedTemporaryFile(suffix='.wasm') as f:
        f.write(wasm)
        f.flush()
        p = subprocess.Popen([sys.argv[1], f.name, '32', '300', 'none'], stdin=subprocess.PIPE, stdout=subprocess.PIPE)
        def ask(line, body=b''):
            p.stdin.write(line.encode() + b'\n' + body)
            p.stdin.flush()
            while True:
                word, number, n = p.stdout.readline().split()
                said = p.stdout.read(int(n)).decode()
                if word not in (b'log', b'tell'):
                    return word.decode(), int(number), said
        first = ask('load 0 0 0 0')
        if op == 'load':
            word, said, ms, again = first[0], first[2], 0, 'done'
        else:
            t = time.monotonic()
            word, _, said = ask('k 1 0 0 0') if op == 'tick' else ask('t 1 1 1 0', b'ab')
            ms = (time.monotonic() - t) * 1000
            again = ask('load 0 0 0 0')[0] if word == 'fault' else 'done'
        pages = ask('pages 0 0 0 0')[1]
        p.stdin.close()
        ended = p.wait(5)
    ok = word == want and again == 'done' and ended == 0 and more(said, ms, pages)
    print(f"{'PASS' if ok else 'FAIL'} {name}: {word} \"{said}\" after {ms:.1f} ms, loaded again: {again}, the host ended with {ended}")
    return ok

good = [
    run('CONTROL: a module that does nothing wrong', module(), 'tick', 'done'),
    run('a loop without an end', module(SPIN), 'tick', 'fault', lambda s, ms, p: 'overran' in s and 300 <= ms < 400),
    run('a call that calls itself', module(DEEP), 'tick', 'fault', lambda s, ms, p: 'overflow' in s),
    run('a read outside its memory', module(OUTSIDE), 'tick', 'fault', lambda s, ms, p: 'out of bounds' in s),
    run('unreachable', module(UNREACHABLE), 'tick', 'fault'),
    run('memory without an end', module(GROW), 'tick', 'done', lambda s, ms, p: p == 32),
    run('an answer outside its memory', module(tool=FAR), 'tool', 'refused', lambda s, ms, p: 'outside' in s),
    run('an import the car does not give', module(imports=[('nina', 'http')]), 'load', 'fault', lambda s, ms, p: 'nina.http' in s),
]
sys.exit(not all(good))
