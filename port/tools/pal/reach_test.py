"""Testing (PAL port): reach_test.py <reach_test.exe>: the lying routers for reach_test.c. The first 12 cases are written by hand, the rest is a good description damaged at random."""
import random, socket, subprocess, sys, threading, time
GOOD = ('<root><serviceList><service><serviceType>urn:schemas-upnp-org:service:WANIPConnection:1</serviceType><controlURL>%s</controlURL></service></serviceList></root>')
head = lambda b, code=200: b"HTTP/1.1 %d X\r\nContent-Length: %d\r\n\r\n" % (code, len(b)) + b
rng = random.Random(5); COUNT = 400


def desc(k, c):
    g = (GOOD % "/ctl").encode()
    if k == 0: return head(g)
    if k == 1: return b""  # closes without a word
    if k == 2: c.sendall(b"HTTP/1.1 200 OK\r\n"); time.sleep(4); return b""  # begins and says no more
    if k == 3: return head(b"<service>" * 9000)
    if k == 4: return head(g * 60)  # sixty doors
    if k == 5: return head((GOOD % "http://8.8.8.8/ctl").encode())
    if k == 6: return head((GOOD % "/ctl\r\nX-Evil: 1").encode())
    if k == 7: return head((GOOD % ("/" + "a" * 5000)).encode())
    if k == 8: return b"HTTP/1.1 200 OK\r\nContent-Length: -5\r\n\r\n" + g
    if k == 9: return b"HTTP/1.1 200 OK\r\n\r\n" + b"x" * 300000  # more than there is room for
    if k == 10: return head(g)  # and the answer to the request says no (718)
    if k == 11: return b"\0" * 2000
    b = bytearray(head(g if k % 2 else g * 3))
    for _ in range(rng.randrange(1, 12)):
        i = rng.randrange(len(b)); w = rng.randrange(3)
        if w == 0: b[i] = rng.randrange(256)
        elif w == 1: del b[i:i + rng.randrange(1, 60)]
        else: b[i:i] = bytes(rng.randrange(256) for _ in range(rng.randrange(1, 40)))
    return bytes(b)


def serve(c):
    try:
        c.settimeout(5); d = c.recv(8192); line = d.split(b"\r\n")[0].decode(errors="replace").split(" ")
        if line[0] == "GET": c.sendall(desc(int(line[1].split("/")[1]), c))
        else: c.sendall(rng.choice([head(b"<ok/>"), head(b"<errorCode>718</errorCode>", 500), b"HTTP/1.1 500", b"", b"\xff" * 5000, b"HTTP/1.1 200 OK\r\n\r\n"]))
    except OSError: pass
    finally: c.close()


s = socket.socket(); s.bind(("127.0.0.1", 0)); s.listen(64)
def loop():
    while True: threading.Thread(target=serve, args=(s.accept()[0],), daemon=True).start()
threading.Thread(target=loop, daemon=True).start()
r = subprocess.run([sys.argv[1], str(s.getsockname()[1]), str(COUNT)], capture_output=True, text=True, timeout=100)
print(r.stdout[-1800:], r.stderr[-1500:]); print("salida", r.returncode)
