"""Shared real database CTest relay, restricted to the disposable loopback server.

Forward opaque TCP bytes. Only the native test host controls one dedicated
fault session over a private Unix socket. Never parse SQL/RESP, terminate
TLS, invent server replies or log payload/credentials. Redis additionally
qualifies exact byte-count evidence before cancellation/disconnect.
"""
import asyncio
import contextlib
import os
from pathlib import Path
import sys
import tempfile


class Session:
    def __init__(self):
        self.forwarded = 0
        self.discarded = 0
        self.direction = None
        self.closed = asyncio.Event()
        self.changed = asyncio.Event()
        self.cut = asyncio.Event()
        self.expected = 0


class Relay:
    def __init__(self, service, host, port):
        self.service = service
        self.host = host
        self.port = port
        self.active = set()
        self.target = None
        self.completed = {"reply": 0, "request": 0}
        self.unexpected = 0
        self.errors = []
        self.handlers = set()

    async def data(self, reader, writer):
        task = asyncio.current_task()
        self.handlers.add(task)
        session = Session()
        upstream = None
        pumps = []
        try:
            if self.target is not None or self.active:
                # Only one dedicated native session at a time. A new
                # connection during the gate would invalidate no-replay evidence.
                if self.target is not None:
                    self.unexpected += 1
                    return
                # A completed admission ping can still be retiring locally.
                await asyncio.wait_for(
                    asyncio.gather(*(s.closed.wait() for s in tuple(self.active))), 2)
            upstream_reader, upstream = await asyncio.open_connection(self.host, self.port)
            self.active.add(session)

            async def pump(src, dst, downstream):
                while data := await src.read(65536):
                    if self.target is session:
                        if downstream == (session.direction == "reply"):
                            session.discarded += len(data)
                            session.changed.set()
                            continue
                        if not downstream:
                            session.forwarded += len(data)
                    dst.write(data)
                    await dst.drain()
                    if self.target is session:
                        session.changed.set()

            pumps = [asyncio.create_task(pump(reader, upstream, False)),
                     asyncio.create_task(pump(upstream_reader, writer, True)),
                     asyncio.create_task(session.cut.wait())]
            done, _ = await asyncio.wait(pumps, return_when=asyncio.FIRST_COMPLETED)
            for p in done:
                p.result()
        except (ConnectionResetError, BrokenPipeError):
            # Native peers may close/reset on a real failed transport.
            pass
        except Exception as exc:
            self.errors.append(repr(exc))
        finally:
            for p in pumps:
                p.cancel()
            if pumps:
                await asyncio.gather(*pumps, return_exceptions=True)
            for stream in (writer, upstream):
                if stream is not None:
                    stream.close()
                    with contextlib.suppress(ConnectionResetError, BrokenPipeError):
                        await stream.wait_closed()
            self.active.discard(session)
            session.closed.set()
            session.changed.set()
            self.handlers.discard(task)

    def exact_counts(self, target):
        if target.direction == "reply":
            return target.forwarded == target.expected and target.discarded == 5
        return target.forwarded == 0 and target.discarded == target.expected

    async def observed(self, target):
        # One SET frame, or that frame plus the server's five-byte OK reply.
        # The expected frame length is supplied by the trusted test host.
        # The event loop serializes these counter updates and observations.
        while not self.exact_counts(target):
            if target.closed.is_set():
                raise RuntimeError("fault session closed before exact evidence")
            if (target.forwarded > target.expected
                    or target.discarded > (5 if target.direction == "reply" else target.expected)
                    or (target.direction == "request" and target.forwarded)):
                raise RuntimeError("unexpected extra command/reply bytes")
            target.changed.clear()
            await target.changed.wait()

    async def control(self, reader, writer):
        try:
            command = await asyncio.wait_for(reader.readexactly(1), 3)
            if command in (b"A", b"B"):
                if self.target is not None or len(self.active) != 1:
                    raise RuntimeError("arm requires exactly one active transaction")
                self.target = next(iter(self.active))
                self.target.direction = "reply" if command == b"A" else "request"
                if self.service == "redis":
                    self.target.expected = int.from_bytes(
                        await asyncio.wait_for(reader.readexactly(4), 3), "little")
                    if not 0 < self.target.expected <= 1024:
                        raise RuntimeError("invalid expected command size")
            elif command in (b"W", b"D") and self.service == "redis":
                target = self.target
                if target is None or target.closed.is_set():
                    raise RuntimeError("no active fault command")
                await asyncio.wait_for(self.observed(target), 3)
                if command == b"D":
                    # Force genuine EOF after observing the selected loss.
                    target.cut.set()
                    await asyncio.wait_for(target.closed.wait(), 3)
            elif command == b"V":
                target = self.target
                if target is None:
                    raise RuntimeError("no armed transaction")
                await asyncio.wait_for(target.closed.wait(), 3)
                if (not target.discarded or self.unexpected
                        or (target.direction == "reply" and not target.forwarded)
                        or (target.direction == "request" and target.forwarded)):
                    raise RuntimeError("invalid loss direction evidence or unexpected reconnect")
                if self.service == "redis" and not self.exact_counts(target):
                    raise RuntimeError("Redis command/reply byte counts differ from one admitted SET")
                label = "MySQL lost-COMMIT" if self.service == "mysql" else "Redis lost-SET"
                print(f"{label} {target.direction} relay: forwarded={target.forwarded} "
                      f"discarded={target.discarded} session retired", flush=True)
                self.completed[target.direction] += 1
                self.target = None
            else:
                raise RuntimeError("invalid relay control")
            writer.write(b"K")
            await writer.drain()
        except Exception as exc:
            self.errors.append(repr(exc))
        finally:
            writer.close()
            await writer.wait_closed()


async def main():
    if len(sys.argv) < 3 or sys.argv[1] not in ("mysql", "redis"):
        raise SystemExit("usage: database-live-fault.py mysql|redis ctest [args...]")
    service = sys.argv[1]
    prefix = "TW_" + service.upper()
    host = os.environ["TW_MYSQL_HOST"] if service == "mysql" else "127.0.0.1"
    relay = Relay(service, host, int(os.environ[prefix + "_PORT"]))
    if relay.host != "127.0.0.1":
        raise ValueError("fault fixture requires the disposable loopback database")
    with tempfile.TemporaryDirectory(prefix="tw-db-", dir="/tmp") as tmp:
        control_path = str(Path(tmp) / "control.sock")
        server = await asyncio.start_server(relay.data, "127.0.0.1", 0)
        control = await asyncio.start_unix_server(relay.control, control_path)
        try:
            env = dict(os.environ)
            env[prefix + "_FAULT_PORT"] = str(server.sockets[0].getsockname()[1])
            env[prefix + "_FAULT_CONTROL"] = control_path
            child = await asyncio.create_subprocess_exec(*sys.argv[2:], env=env)
            status = await child.wait()
            if status:
                return status
            expected = {"reply": 2 if service == "mysql" else 10, "request": 2}
            if (relay.completed != expected
                    or relay.target is not None or relay.errors or relay.unexpected):
                raise RuntimeError(f"invalid relay evidence: completed={relay.completed} "
                                   f"unexpected={relay.unexpected} errors={relay.errors}")
            return 0
        finally:
            server.close()
            control.close()
            await server.wait_closed()
            await control.wait_closed()
            for task in tuple(relay.handlers):
                task.cancel()
            if relay.handlers:
                await asyncio.gather(*tuple(relay.handlers), return_exceptions=True)


if __name__ == "__main__":
    sys.exit(asyncio.run(main()))
