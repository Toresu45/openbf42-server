from contextlib import ExitStack
from pathlib import Path
import socket
import struct
import subprocess
import time
import unittest

RELAY = Path(__file__).resolve().parents[1] / "build" / "bf42radiod"
MAGIC = 0x44524642
HEADER = struct.Struct("<IBBHII")
HELLO = struct.Struct("<IBBHII24s3fB")
STATE = struct.Struct("<IBBHIIQII6fB3x24s64s")


class Radio(unittest.TestCase):
    def test_v9_two_nearby_players_and_independent_room(self):
        with ExitStack() as stack:
            def local_socket():
                sock = stack.enter_context(socket.socket(socket.AF_INET, socket.SOCK_DGRAM))
                sock.bind(("127.0.0.1", 0))
                sock.settimeout(0.2)
                return sock

            with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as reserved:
                reserved.bind(("127.0.0.1", 0))
                endpoint = reserved.getsockname()
            proc = stack.enter_context(subprocess.Popen(
                [RELAY, str(endpoint[1]), "-b", endpoint[0]],
                stdout=subprocess.DEVNULL))
            stack.callback(proc.terminate)

            def join(client_id, room, x):
                sock = local_socket()
                packet = HELLO.pack(MAGIC, 9, 1, HELLO.size, client_id, room, b"Player", x, 0, 0, 0)
                deadline = time.monotonic() + 3
                while time.monotonic() < deadline and proc.poll() is None:
                    sock.sendto(packet, endpoint)
                    try:
                        reply, source = sock.recvfrom(512)
                    except socket.timeout:
                        continue
                    self.assertEqual(source, endpoint)
                    self.assertEqual(HEADER.unpack_from(reply), (MAGIC, 9, 12, len(reply), client_id, room))
                    return sock
                self.fail("Relay did not acknowledge a v9 listener")

            sender = join(1, 42, 0)
            nearby = join(2, 42, 3)
            other_room = join(3, 43, 0)
            far = join(4, 42, 10000)
            packet = STATE.pack(MAGIC, 9, 2, STATE.size, 1, 42, 123, 500, 90000,
                                0, 0, 0, 0, 0, 0, 3, b"Player", b"Local track")
            sender.sendto(packet, endpoint)
            self.assertEqual(nearby.recvfrom(512), (packet, endpoint))
            for listener in (other_room, far):
                with self.assertRaises(socket.timeout):
                    listener.recvfrom(512)
