#!/usr/bin/env python3
# Dev tool: a fake Steam CEF port for running Plus on the desktop without touching the real Steam.
#   tools/fake-steam-cef.py [port]          (default 8091), then run Plus with STEAM_CEF_PORT=<port>
# Answers /json and Runtime.evaluate of Plus's /*op*/ scripts with an in-memory shortcut list, and
# prints each call. Same model as tests/fakecef.h.
import base64, hashlib, json, socket, struct, sys, threading

PORT = int(sys.argv[1]) if len(sys.argv) > 1 else 8091
shortcuts, next_id = {}, [3000000001]

def evaluate(expr):
    op = expr[expr.index('/*') + 2:expr.index('*/')]
    a0 = expr.index('const a=') + 8
    a1 = expr.find(';return (async', a0)
    a1 = a1 if a1 >= 0 else expr.find(';return (()', a0)
    a = json.loads(expr[a0:a1])
    i = int(a.get('id', 0))
    show = {k: (v if k != 'data' else f'<{len(v)} base64 chars>') for k, v in a.items()}
    print(op, show, flush=True)
    if op == 'find':
        for k, s in shortcuts.items():
            e, n = a.get('exe') or '', a.get('name') or ''
            if (e and (s['exe'].startswith(e) if e.endswith('/') else s['exe'] == e)) or (n and s['name'] == n): return k
        return 0
    if op == 'add':
        k = next_id[0]; next_id[0] += 1
        shortcuts[k] = {'name': a['name'], 'exe': a['exe'], 'dir': a['dir']}
        return k
    if op == 'set':
        shortcuts.setdefault(i, {}).update(name=a['name'], exe=a['exe'], dir=a['dir'], vr=a['vr']); return 1
    if op == 'read': return {'name': shortcuts[i]['name']} if i in shortcuts else None
    if op == 'remove': shortcuts.pop(i, None); return 1
    if op == 'tools':
        return [{'name': 'proton_experimental', 'display': 'Proton Experimental'}, {'name': 'proton_10', 'display': 'Proton 10.0-3'}]
    if op == 'compat': shortcuts.setdefault(i, {}).update(tool=a['tool'], opts=a['opts']); return 1
    return 1   # art, icon

def recv_exact(c, n):
    b = b''
    while len(b) < n:
        d = c.recv(n - len(b))
        if not d: raise ConnectionError
        b += d
    return b

def handle(c):
    try:
        head = b''
        while b'\r\n\r\n' not in head: head += c.recv(4096)
        if head.startswith(b'GET /json'):
            body = json.dumps([{'title': 'SharedJSContext', 'webSocketDebuggerUrl': f'ws://127.0.0.1:{PORT}/devtools/page/1'}]).encode()
            c.sendall(b'HTTP/1.1 200 OK\r\nContent-Length: %d\r\nConnection: close\r\n\r\n' % len(body) + body); return
        key = [l.split(b':', 1)[1].strip() for l in head.split(b'\r\n') if l.lower().startswith(b'sec-websocket-key')][0]
        acc = base64.b64encode(hashlib.sha1(key + b'258EAFA5-E914-47DA-95CA-C5AB0DC85B11').digest())
        c.sendall(b'HTTP/1.1 101 Switching Protocols\r\nUpgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Accept: ' + acc + b'\r\n\r\n')
        b0, b1 = recv_exact(c, 2)
        n = b1 & 0x7f
        if n == 126: n = struct.unpack('>H', recv_exact(c, 2))[0]
        elif n == 127: n = struct.unpack('>Q', recv_exact(c, 8))[0]
        mask = recv_exact(c, 4)
        data = bytes(x ^ mask[i % 4] for i, x in enumerate(recv_exact(c, n)))
        req = json.loads(data)
        v = evaluate(req['params']['expression'])
        out = json.dumps({'id': req['id'], 'result': {'result': {'type': 'object', 'value': v}}}).encode()
        hdr = bytes([0x81, len(out)]) if len(out) < 126 else bytes([0x81, 126]) + struct.pack('>H', len(out))
        c.sendall(hdr + out)
    except Exception as e:
        print('error:', e, flush=True)
    finally:
        c.close()

s = socket.socket()
s.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
s.bind(('127.0.0.1', PORT)); s.listen()
print(f'fake Steam CEF on 127.0.0.1:{PORT}', flush=True)
while True:
    conn, _ = s.accept()
    threading.Thread(target=handle, args=(conn,), daemon=True).start()
