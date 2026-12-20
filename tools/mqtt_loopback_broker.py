#!/usr/bin/env python3
"""A small MQTT 3.1.1 broker on 127.0.0.1 alone, for tests (internet play's
signalling and the game list's, tools/h2_loopback_match.py --game-list): CONNECT (MQTT 5 refused,
so clients fall back to 3.1.1), PUBLISH QoS 0/1 with retain, SUBSCRIBE with
+ and # wildcards (granted QoS 0), UNSUBSCRIBE, PINGREQ, DISCONNECT."""
import argparse, asyncio, sys

subs = {}      # writer -> set(filters)
retained = {}  # topic -> payload
log = None

def match(filt, topic):
    f, t = filt.split("/"), topic.split("/")
    for i, part in enumerate(f):
        if part == "#":
            return True
        if i >= len(t) or (part != "+" and part != t[i]):
            return False
    return len(f) == len(t)

def varint(n):
    out = bytearray()
    while True:
        b = n % 128; n //= 128
        out.append(b | (0x80 if n else 0))
        if not n:
            return bytes(out)

def publish_packet(topic, payload, retain=False):
    t = topic.encode()
    body = len(t).to_bytes(2, "big") + t + payload
    return bytes([0x30 | (1 if retain else 0)]) + varint(len(body)) + body

async def read_packet(reader):
    first = await reader.readexactly(1)
    mult, length = 1, 0
    while True:
        b = (await reader.readexactly(1))[0]
        length += (b & 127) * mult; mult *= 128
        if not b & 128:
            break
    return first[0], await reader.readexactly(length)

def say(*args):
    if log:
        print(*args, file=log, flush=True)

async def client(reader, writer):
    try:
        kind, body = await read_packet(reader)
        if kind >> 4 != 1:
            return
        nlen = int.from_bytes(body[0:2], "big")
        level = body[2 + nlen]
        if level != 4:
            writer.write(b"\x20\x02\x00\x01"); await writer.drain(); say("refused level", level); return
        writer.write(b"\x20\x02\x00\x00"); await writer.drain()
        subs[writer] = set()
        say("connect", writer.get_extra_info("peername"))
        while True:
            kind, body = await read_packet(reader)
            t, flags = kind >> 4, kind & 15
            if t == 3:
                qos, retain = (flags >> 1) & 3, flags & 1
                tl = int.from_bytes(body[0:2], "big"); topic = body[2:2 + tl].decode(errors="replace"); p = 2 + tl
                if qos:
                    pid = body[p:p + 2]; p += 2
                    writer.write(b"\x40\x02" + pid)
                payload = body[p:]
                if retain:
                    if payload: retained[topic] = payload
                    else: retained.pop(topic, None)
                packet = publish_packet(topic, payload)
                targets = [w for w, fs in list(subs.items()) if any(match(f, topic) for f in fs)]

                def deliver(targets=targets, packet=packet):
                    for w in targets:
                        try: w.write(packet)
                        except Exception: pass

                # (--delay: a slow internet's signalling, for tests of a join
                # that takes its time)
                if delay > 0:
                    asyncio.get_running_loop().call_later(delay, deliver)
                else:
                    deliver()
                say("publish", topic[:40], len(payload), "to", len(targets))
            elif t == 8:
                pid = body[0:2]; p = 2; codes = bytearray(); new = []
                while p < len(body):
                    fl = int.from_bytes(body[p:p + 2], "big"); f = body[p + 2:p + 2 + fl].decode(errors="replace"); p += 2 + fl + 1
                    subs[writer].add(f); new.append(f); codes.append(0)
                writer.write(bytes([0x90]) + varint(2 + len(codes)) + pid + bytes(codes))
                for topic, payload in retained.items():
                    if any(match(f, topic) for f in new):
                        writer.write(publish_packet(topic, payload, True))
                say("subscribe", [f[:40] for f in new])
            elif t == 10:
                pid = body[0:2]; p = 2
                while p < len(body):
                    fl = int.from_bytes(body[p:p + 2], "big"); subs[writer].discard(body[p + 2:p + 2 + fl].decode(errors="replace")); p += 2 + fl
                writer.write(b"\xb0\x02" + pid)
            elif t == 12:
                writer.write(b"\xd0\x00")
            elif t == 14:
                return
            await writer.drain()
    except (asyncio.IncompleteReadError, ConnectionError):
        pass
    finally:
        subs.pop(writer, None)
        try: writer.close()
        except Exception: pass

delay = 0.0

async def main():
    global log, delay
    ap = argparse.ArgumentParser()
    ap.add_argument("--port", type=int, default=18830)
    ap.add_argument("--log", default="")
    ap.add_argument("--delay", type=float, default=0.0, help="seconds each message waits before it is passed on")
    a = ap.parse_args()
    delay = a.delay
    log = open(a.log, "a") if a.log else None
    server = await asyncio.start_server(client, "127.0.0.1", a.port)
    async with server:
        await server.serve_forever()

asyncio.run(main())
