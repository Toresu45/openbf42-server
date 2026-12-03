from pathlib import Path
import select
import socket
import subprocess
import unittest

SERVER = Path(__file__).resolve().parents[1] / "bin/openbf42-server"
# Output of the public OpenBF42 NetworkPlayerActions143::transmit, 308f7a38.
# Each tuple is a real, retained manager body after adding one numbered action.
BODIES = [bytes.fromhex(x) for x in (
    "010000000000fff7ff5fc000da1700000000",
    "02000000f07ffff77ffff77fff070000000000fff7ff5fc000db2700000000",
    "230000000000fff7ff5fc000db27000000f07ffff77ffff77fff070000000000fff7ff5fc000dc4700000000",
    "03000000f07ffff77ffff77fff070000000000fff7ff5fc000dc470000000000fff7ff5fc000dd8700000000",
    "430000000000fff7ff5fc000dc470000000000fff7ff5fc000dd870000000000fff7ff5fc000de0701000000",
    "630000000000fff7ff5fc000dd870000000000fff7ff5fc000de070100000000fff7ff5fc000df0702000000",
)]


class InputHost(unittest.TestCase):
    def setUp(self):
        self.host = subprocess.Popen([SERVER, "input-host"], stdout=subprocess.PIPE,
                                     stderr=subprocess.PIPE, text=True)
        self.addCleanup(self.stop)
        ready, _, _ = select.select([self.host.stdout], [], [], 5)
        self.assertTrue(ready, "input host startup timed out")
        header = self.host.stdout.readline().strip()
        self.assertTrue(header.startswith("input_port="), header)
        self.endpoint = ("127.0.0.1", int(header.partition("=")[2]))

    def stop(self):
        self.host.terminate()
        self.host.communicate(timeout=5)

    def join(self):
        conn = socket.create_connection(self.endpoint, timeout=3)
        self.addCleanup(conn.close)
        return conn

    def test_two_connections_use_independent_paced_inputs(self):
        a, b = self.join(), self.join()
        body = b"".join(BODIES)
        a.sendall(body[:9])
        a.sendall(body[9:] + BODIES[-1])
        b.sendall(BODIES[0])
        # Half-close models clean EOF. The host finishes accepted actions.
        for sock in (a, b):
            sock.shutdown(socket.SHUT_WR)
        def actions(sock):
            with sock.makefile("r") as lines:
                return [list(map(int, line.split()[1:])) for line in lines if line.startswith("action ")]
        rows = actions(a)
        self.assertEqual([r[1] for r in rows], list(range(6)))
        self.assertTrue(all(r[0] < s[0] for r, s in zip(rows, rows[1:])))
        # During warm-up the client shifts an initialized neutral slot through
        # its redundancy buffer. These are the FIRST payloads seen on the wire
        # for each index, including sequence 2's neutral sample.
        self.assertEqual([r[-1] for r in rows], [1,2,0,4,16,32])
        self.assertEqual(rows[0][2:5], [-1599,0,1600])
        self.assertEqual([r[1:] for r in actions(b)], [rows[0][1:]])

    def test_gap_releases_controls_and_new_binding_starts_fresh(self):
        for _ in range(2):
            with self.join() as sock, sock.makefile("r") as events:
                sock.sendall(BODIES[0])
                action = events.readline().split()
                neutral = events.readline().split()
                self.assertEqual((action[0], action[2]), ("action", "0"))
                self.assertEqual(neutral, ["neutral", str(int(action[1]) + 1)])
