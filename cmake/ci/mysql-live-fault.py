"""Run the existing live MySQL CTests with one-connection request/reply loss gates.

All data is forwarded as opaque TCP bytes. Only the native test host can
arm the gate over a private local Unix socket. No TLS termination, SQL
parser, production credentials or synthetic database response.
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


class Relay:
    def __init__(self, host, port):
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
                            continue
                        if not downstream:
                            session.forwarded += len(data)
                    dst.write(data)
                    await dst.drain()

            pumps = [asyncio.create_task(pump(reader, upstream, False)),
                     asyncio.create_task(pump(upstream_reader, writer, True))]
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
            self.handlers.discard(task)

    async def control(self, reader, writer):
        try:
            command = await asyncio.wait_for(reader.readexactly(1), 3)
            if command in (b"A", b"B"):
                if self.target is not None or len(self.active) != 1:
                    raise RuntimeError("arm requires exactly one active transaction")
                self.target = next(iter(self.active))
                self.target.direction = "reply" if command == b"A" else "request"
            elif command == b"V":
                target = self.target
                if target is None:
                    raise RuntimeError("no armed transaction")
                await asyncio.wait_for(target.closed.wait(), 3)
                if (not target.discarded or self.unexpected
                        or (target.direction == "reply" and not target.forwarded)
                        or (target.direction == "request" and target.forwarded)):
                    raise RuntimeError("invalid loss direction evidence or unexpected reconnect")
                print(f"MySQL lost-COMMIT {target.direction} relay: forwarded={target.forwarded} "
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
    if len(sys.argv) < 2:
        raise SystemExit("usage: mysql-live-fault.py ctest [args...]")
    relay = Relay(os.environ["TW_MYSQL_HOST"], int(os.environ["TW_MYSQL_PORT"]))
    if relay.host != "127.0.0.1":
        raise ValueError("fault fixture requires the disposable loopback MySQL service")
    with tempfile.TemporaryDirectory(prefix="tw-mysql-", dir="/tmp") as tmp:
        control_path = str(Path(tmp) / "control.sock")
        server = await asyncio.start_server(relay.data, "127.0.0.1", 0)
        control = await asyncio.start_unix_server(relay.control, control_path)
        try:
            env = dict(os.environ, TW_MYSQL_FAULT_PORT=str(server.sockets[0].getsockname()[1]),
                       TW_MYSQL_FAULT_CONTROL=control_path)
            child = await asyncio.create_subprocess_exec(*sys.argv[1:], env=env)
            status = await child.wait()
            if status:
                return status
            if (relay.completed != {"reply": 2, "request": 2}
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
