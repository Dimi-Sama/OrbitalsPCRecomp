"""The launcher's LAN lobby: two of them on one machine find each other, agree and get the same session."""

import socket
import tempfile
import time
import unittest
from pathlib import Path
from unittest import mock

from launcher import lan, lobby
from tools.native_lan import orbitals_lobby as wire

HOST, JOIN = "127.0.0.1", "127.0.0.2"


def free_port():
    with socket.socket(socket.AF_INET, socket.SOCK_STREAM) as tcp:
        tcp.bind((HOST, 0))
        return tcp.getsockname()[1]


def Firewalled(connect):
    return type("Firewalled", (socket.socket,), {"connect": connect})


class LobbyTest(unittest.TestCase):
    def setUp(self):
        self.port, self.open = free_port(), []
        sleep = mock.patch.object(lobby.time, "sleep")   # the countdown
        sleep.start()
        self.addCleanup(sleep.stop)
        self.addCleanup(self.close)

    def close(self):
        for one in self.open:
            one.stop()
        for one in self.open:
            one.join(8)
            self.assertFalse(one.is_alive())

    def start(self, host, **options):
        options = {"targets": {HOST: JOIN} if host else {JOIN: HOST}, "listen": False} | options
        one = lobby.Lobby(host, "The Deck" if host else "My PC", port=self.port, bind=HOST if host else JOIN, **options)
        one.start()
        self.open.append(one)
        return one

    def wait(self, one, kind, seconds=12):
        end = time.monotonic() + seconds
        while (left := end - time.monotonic()) > 0:
            event = one.events.get(timeout=left)
            if event[0] == kind and (kind != "rooms" or event[1]):
                return event[1:]
        self.fail(f"no {kind}")

    def meet(self, **options):
        host, join = self.start(True, **options), self.start(False, **options)
        self.wait(host, "open")
        rooms, = self.wait(join, "rooms")
        self.assertEqual([(r.name, r.local, r.peer, r.route) for r in rooms], [("The Deck", JOIN, HOST, "LAN")])
        join.join_room(rooms[0])
        return host, join, self.wait(host, "code"), self.wait(join, "code")

    def test_two_players_start_the_same_session(self):
        checked = []
        host, join, (number, who), (other, where) = self.meet(check=lambda s: not checked.append(s))
        self.assertEqual((number, who, where), (other, "My PC", "The Deck"))
        self.assertRegex(number, r"^\d{6}$")
        host.accept()
        (a,), (b,) = self.wait(host, "ready"), self.wait(join, "ready")
        self.assertEqual((a.role, a.local, a.peer), ("host", HOST, JOIN))
        self.assertEqual((b.role, b.local, b.peer), ("join", JOIN, HOST))
        self.assertEqual(a.key, b.key)
        lan.validate_key(a.key)
        self.assertEqual(len(checked), 2)
        self.assertEqual(checked[0].key, checked[1].key)
        self.assertNotEqual(checked[0].key, a.key)   # the test's key is not the game's

    def test_a_refused_player_can_ask_again(self):
        host, join, *_ = self.meet()
        host.decline()
        self.wait(host, "retry")
        self.wait(join, "retry")
        self.wait(host, "open")
        join.join_room(self.wait(join, "rooms")[0][0])
        self.wait(host, "code")
        self.wait(join, "code")
        host.accept()
        self.wait(host, "ready")
        self.wait(join, "ready")

    def test_no_game_starts_when_the_connection_test_fails(self):
        host, join, *_ = self.meet(check=lambda session: False)
        host.accept()
        self.assertIn("firewall", self.wait(host, "retry")[0])
        self.wait(join, "retry")

    def test_the_host_sees_a_player_leave(self):
        host, join, *_ = self.meet()
        join.stop()
        self.assertEqual(self.wait(host, "retry"), ("The other player left.",))
        self.wait(host, "open")

    def test_the_joiner_sees_the_host_close(self):
        host, join, *_ = self.meet()
        host.stop()
        self.wait(join, "retry")

    def test_a_host_behind_a_firewall_calls_the_joiner(self):
        """Nobody reaches the host: neither a search nor a connection."""
        real = socket.socket.connect

        def refused(sock, address):
            if address == (HOST, self.port):
                raise TimeoutError("dropped")
            return real(sock, address)

        with mock.patch.object(wire, "discover", return_value=[]), mock.patch.object(lobby.socket, "socket", Firewalled(refused)):
            host, join = self.start(True), self.start(False, listen=True)
            room = self.wait(join, "rooms")[0][0]
            self.assertEqual((room.name, room.local, room.peer), ("The Deck", JOIN, HOST))
            join.join_room(room)
            number, who = self.wait(host, "code", 20)
            self.assertEqual((number, who), (self.wait(join, "code")[0], "My PC"))
            host.accept()
            self.assertEqual(self.wait(host, "ready")[0].key, self.wait(join, "ready")[0].key)

    def test_the_name_can_come_after_the_connection(self):
        real, first = lobby.select.select, []

        def late(read, write, error, wait):
            ready = real(read, write, error, wait)
            if len(read) == 2 and read[0] in ready[0]:
                first.append(1)
                return [read[0]], [], []   # as if the datagram were not there yet
            return ready

        with mock.patch.object(lobby.select, "select", late):
            _, _, (_, who), _ = self.meet()
        self.assertTrue(first)
        self.assertEqual(who, "My PC")

    def test_an_address_can_be_typed(self):
        host, join = self.start(True), self.start(False)
        self.wait(host, "open")
        with self.assertRaises(ValueError):
            join.join_address("8.8.8.8")
        with mock.patch.object(lobby, "addresses", return_value=(JOIN, HOST)):
            join.join_address(HOST)
            self.assertEqual(self.wait(host, "code")[0], self.wait(join, "code")[0])

    def test_a_second_host_is_told_why(self):
        self.wait(self.start(True), "open")
        self.assertIn("already uses", self.wait(self.start(True), "failed")[0])

    def test_why_the_game_closed(self):
        with tempfile.TemporaryDirectory() as folder:
            run = Path(folder)
            self.assertFalse(lan.host_left(run))
            (run / "Orbitals.log").write_text("x\n" * 50000)
            self.assertFalse(lan.host_left(run))
            with (run / "Orbitals.log").open("a") as log:
                log.write("[  1.00] LAN: returning joiner to launcher\nend\n")
            self.assertTrue(lan.host_left(run))

    def test_names(self):
        self.assertEqual(wire.clean_name("  My\n PC \u200b" + "x" * 40), "My PC " + "x" * 18)
        packet = wire.name_packet(bytes(12), b"room1234", "Élodie")
        self.assertEqual(wire.read_name(packet, bytes(12)), (b"room1234", "Élodie"))
        self.assertIsNone(wire.read_name(packet, b"1" * 12))
        self.assertIsNone(wire.read_name(packet[:-7]))

    def test_a_launcher_without_names_is_still_listed(self):
        with mock.patch.object(wire, "name_packet", return_value=b"?"):
            host, join = self.start(True), self.start(False)
            self.wait(host, "open")
            self.assertTrue(self.wait(join, "rooms")[0][0].name.startswith("Orbitals-"))


if __name__ == "__main__":
    unittest.main()
