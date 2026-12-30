#!/usr/bin/env python3
"""A UDP proxy that delays datagrams, for testing play over a slow link on
one machine: each datagram a client sends to a listening port goes on to
its forward port, and each answer comes back, after a delay and a jitter.

    python3 tools/udp_delay_proxy.py --map 48400:48300 --map 48410:48310 \\
        --delay-ms 40 --jitter-ms 5

The delay is one way: 40 there and 40 back is a round trip of 80 ms. Each
datagram's delay is the delay plus a random jitter in [-jitter, +jitter],
drawn per datagram; a flow keeps its order (a datagram never overtakes the
one before it, as on most links) unless --reorder. --loss drops that share
of the datagrams, each way.

Every client address (its own port) gets its own socket toward the forward
port, so the host sees each client at a port of its own and answers there.
Everything stays on 127.0.0.1. --tcp relays TCP on the same ports too, with
no delay (the game's TCP is for files, not play).

Stats go to --log every --stats seconds: datagrams and bytes each way and
the delays applied. Stops on SIGTERM or Ctrl-C.

tools/h2_loopback_match.py --latency-ms starts one between its clients and
its server.
"""
import argparse
import asyncio
import random
import signal
import sys
import time


class Stats:
    def __init__(self):
        self.up = self.down = self.up_bytes = self.down_bytes = self.dropped = 0
        self.delays = []

    def line(self):
        delays = sorted(self.delays)
        self.delays = []
        middle = delays[len(delays) // 2] if delays else 0.0
        return (f"up {self.up} ({self.up_bytes} B) down {self.down} ({self.down_bytes} B) dropped {self.dropped} "
                f"one-way delay ms: min {delays[0] if delays else 0:.1f} median {middle:.1f} "
                f"max {delays[-1] if delays else 0:.1f}")


class Link:
    """one direction's delay, jitter, loss and order"""

    def __init__(self, args, rng, stats):
        self.args, self.rng, self.stats = args, rng, stats
        self.last = {}

    def schedule(self, loop, key, send):
        if self.args.loss > 0 and self.rng.random() < self.args.loss:
            self.stats.dropped += 1
            return
        delay = max(0.0, self.args.delay_ms + self.rng.uniform(-self.args.jitter_ms, self.args.jitter_ms)) / 1000.0
        due = loop.time() + delay
        if not self.args.reorder:
            due = max(due, self.last.get(key, 0.0))
            self.last[key] = due
        self.stats.delays.append((due - loop.time()) * 1000.0)
        loop.call_at(due, send)


class Upstream(asyncio.DatagramProtocol):
    """one client's socket toward the forward port"""

    def __init__(self, proxy, client):
        self.proxy, self.client, self.transport = proxy, client, None
        self.used = time.time()

    def connection_made(self, transport):
        self.transport = transport

    def datagram_received(self, data, _):
        self.used = time.time()
        self.proxy.stats.down += 1
        self.proxy.stats.down_bytes += len(data)
        self.proxy.down.schedule(self.proxy.loop, self.client,
                                 lambda: self.proxy.transport and self.proxy.transport.sendto(data, self.client))


class Listener(asyncio.DatagramProtocol):
    """a listening port: what clients send it goes to the forward port"""

    def __init__(self, loop, host, forward, up, down, stats):
        self.loop, self.host, self.forward = loop, host, forward
        self.up, self.down, self.stats = up, down, stats
        self.transport = None
        self.upstreams = {}

    def connection_made(self, transport):
        self.transport = transport

    def datagram_received(self, data, client):
        self.stats.up += 1
        self.stats.up_bytes += len(data)
        upstream = self.upstreams.get(client)
        if upstream is None:
            upstream = Upstream(self, client)
            self.upstreams[client] = upstream
            self.loop.create_task(self.open(upstream))
        self.up.schedule(self.loop, client, lambda: self.send_up(upstream, data))

    async def open(self, upstream):
        await self.loop.create_datagram_endpoint(lambda: upstream, local_addr=(self.host, 0))

    def send_up(self, upstream, data):
        if upstream.transport:
            upstream.transport.sendto(data, (self.host, self.forward))
        else:
            # (its socket not open yet: a moment later)
            self.loop.call_later(0.001, self.send_up, upstream, data)


async def relay_tcp(host, forward, reader, writer):
    try:
        upstream_reader, upstream_writer = await asyncio.open_connection(host, forward)
    except OSError:
        writer.close()
        return

    async def pipe(source, sink):
        try:
            while data := await source.read(65536):
                sink.write(data)
                await sink.drain()
        except OSError:
            pass
        finally:
            sink.close()

    await asyncio.gather(pipe(reader, upstream_writer), pipe(upstream_reader, writer))


async def main_async(args):
    loop = asyncio.get_running_loop()
    rng = random.Random(args.seed)
    stats = Stats()
    up, down = Link(args, rng, stats), Link(args, rng, stats)
    log = open(args.log, "a", buffering=1) if args.log else sys.stdout
    opened = []
    for pair in args.map:
        listen, forward = (int(value) for value in pair.split(":"))
        try:
            await loop.create_datagram_endpoint(lambda forward=forward: Listener(loop, args.host, forward, up, down, stats),
                                                local_addr=(args.host, listen))
            opened.append(f"udp {listen}->{forward}")
        except OSError as error:
            print(f"udp_delay_proxy: udp {listen}: {error}", file=log)
        if args.tcp:
            try:
                await asyncio.start_server(lambda r, w, forward=forward: relay_tcp(args.host, forward, r, w),
                                           args.host, listen)
                opened.append(f"tcp {listen}->{forward}")
            except OSError as error:
                print(f"udp_delay_proxy: tcp {listen}: {error}", file=log)
    print(f"udp_delay_proxy: {args.host}, one-way delay {args.delay_ms} ms, jitter +-{args.jitter_ms} ms, "
          f"loss {args.loss}, {'reordering' if args.reorder else 'in order'}: {', '.join(opened)}", file=log)
    stop = asyncio.Event()
    for sig in (signal.SIGINT, signal.SIGTERM):
        loop.add_signal_handler(sig, stop.set)
    while not stop.is_set():
        try:
            await asyncio.wait_for(stop.wait(), timeout=args.stats)
        except asyncio.TimeoutError:
            pass
        print(f"udp_delay_proxy: {time.strftime('%H:%M:%S')} {stats.line()}", file=log)


def main():
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    parser.add_argument("--map", action="append", required=True, metavar="LISTEN:FORWARD",
                        help="a listening port and the port it forwards to (repeatable)")
    parser.add_argument("--host", default="127.0.0.1", help="the address listened on and forwarded to")
    parser.add_argument("--delay-ms", type=float, default=0.0, help="each way's delay")
    parser.add_argument("--jitter-ms", type=float, default=0.0, help="each datagram's delay +- up to this")
    parser.add_argument("--loss", type=float, default=0.0, help="the share of datagrams dropped each way (0 to 1)")
    parser.add_argument("--reorder", action="store_true", help="let a later datagram overtake an earlier one")
    parser.add_argument("--tcp", action="store_true", help="relay TCP on the same ports too (no delay)")
    parser.add_argument("--seed", type=int, default=1)
    parser.add_argument("--stats", type=float, default=10.0, help="seconds between stats lines")
    parser.add_argument("--log", default="", help="a file for the stats (default stdout)")
    args = parser.parse_args()
    asyncio.run(main_async(args))
    return 0


if __name__ == "__main__":
    sys.exit(main())
