# Orbitals PC Recomp, a work based on SwitchRecomp by MZ Labs. GNU AGPL v3.0 with the additional terms of NOTICE.txt (LICENSE.txt).
"""LAN lobbies for the launcher: open a game or find one, compare the pairing number, check the connection, start together. It speaks the
protocol of tools/native_lan/orbitals_lobby.py. The work runs on a thread that tells the window what happens through `events`:

    ("open", name)            the host's game can be found, nobody joined yet
    ("rooms", [Room])         the games found, again after each search
    ("connecting",)           the joiner reaches the chosen game
    ("code", number, who)     both see this number; the host calls accept() or decline()
    ("checking",)             both said yes, the game's own connection is tried
    ("count", seconds)        both games start in this many seconds
    ("ready", lan.Session)    start the game now
    ("retry", text)           this player is gone: the host waits for another, the joiner searches again
    ("failed", text)          it cannot work: the thread has ended"""

import logging
import os
import queue
import secrets
import select
import socket
import subprocess
import threading
import time
from contextlib import ExitStack
from dataclasses import dataclass

from tools.native_lan import orbitals_lobby as wire
from tools.native_lan.launch import addresses

from . import lan

LOG = logging.getLogger("launcher")
ANSWER_TIME = 90      # the other side waits this long for the host's answer (orbitals_lobby.Session.approve)
CHECK_TIME = 40


class Stopped(Exception):
    """The player closed the lobby."""


class Gone(Exception):
    """The other player left or could not be reached. Its text is for the player."""


@dataclass(frozen=True)
class Room:
    id: bytes
    name: str
    local: str
    peer: str

    @property
    def route(self):
        return wire.route_name(self.peer)


def machine_name():
    try:
        return wire.clean_name(socket.gethostname().split(".")[0]) or "Player"
    except OSError:
        return "Player"


def check_connection(exe, session):
    """The runtime's own round trip on the game's port: it goes through the firewall rules the game itself will meet."""
    flags = getattr(subprocess, "CREATE_NO_WINDOW", 0)
    return subprocess.run([str(exe), "--check-lan"], cwd=exe.parent, env=os.environ | session.environment(), timeout=CHECK_TIME, stdin=subprocess.DEVNULL,
                          stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, creationflags=flags).returncode == 0


class Lobby(threading.Thread):
    """`check(session)`: whether the game's connection works with this lan.Session; None leaves the test out. `listen`: a joiner that the
    host can call when its own firewall keeps callers out. Not on Windows, whose firewall would ask the joiner for a permission too."""

    def __init__(self, host, name=None, check=None, *, port=wire.PORT, bind="", targets=None, listen=os.name != "nt"):
        super().__init__(daemon=True, name="lan-lobby")
        self.host, self.player, self.check = host, wire.clean_name(name or "") or machine_name(), check
        self.port, self.bind, self.targets, self.listen = port, bind, targets, listen
        self.events = queue.SimpleQueue()
        self.stopping, self.answered, self.search_again = threading.Event(), threading.Event(), threading.Event()
        self.answer, self.wanted, self.sock = False, None, None

    # what the window calls

    def stop(self):
        self.stopping.set()
        self.answered.set()
        self.search_again.set()
        sock = self.sock
        if sock is not None:
            try:
                sock.shutdown(socket.SHUT_RDWR)   # wakes a wait on it; closed by its own thread
            except OSError:
                pass

    def accept(self):
        self.answer = True
        self.answered.set()

    def decline(self):
        self.answer = False
        self.answered.set()

    def join_room(self, room):
        self.wanted = room
        self.search_again.set()

    def join_address(self, text):
        """The host's address typed by the player, for networks without broadcasts (Tailscale). ValueError: not one that can work."""
        local, peer = addresses(text.strip(), None, self.port)
        self.join_room(Room(wire.EMPTY, peer, local, peer))

    # the thread

    def tell(self, *event):
        if self.stopping.is_set():
            raise Stopped
        self.events.put(event)

    def run(self):
        try:
            self.serve() if self.host else self.search()
        except Stopped:
            pass
        except wire.PairingUnavailable:
            self.events.put(("failed", "This Python has no OpenSSL 3, which LAN games need."))
        except OSError as error:
            LOG.warning("event=lobby_failed host=%s errno=%s", self.host, error.errno)
            self.events.put(("failed", "Another program, or another Liftoff, already uses the LAN lobby. Close it and try again."
                             if self.host else "The network could not be used. Check that this machine is connected."))
        except Exception:
            LOG.exception("event=lobby_failed host=%s", self.host)
            self.events.put(("failed", "The lobby stopped unexpectedly. The launcher's log has the details."))

    def serve(self):
        with wire.listener(self.bind, self.port) as (tcp, udp):
            udp.setsockopt(socket.SOL_SOCKET, socket.SO_BROADCAST, 1)
            room, names, again = secrets.token_bytes(8), {}, 0
            self.tell("open", self.player)
            while not self.stopping.is_set():
                if time.monotonic() >= again:
                    self.announce(udp, room)
                    again = time.monotonic() + 1
                ready = select.select([tcp, udp], [], [], 0.3)[0]
                caller = self.reply(udp, room, names) if udp in ready else None
                try:
                    if tcp in ready:
                        sock, (peer, _) = tcp.accept()
                    elif caller:
                        sock, peer = socket.create_connection((caller, self.port), timeout=4), caller
                    else:
                        continue
                except OSError:
                    continue
                with sock:
                    self.sock = sock
                    try:
                        addresses(peer, sock.getsockname()[0], self.port)
                        while peer not in names and select.select([udp], [], [], 0.3)[0]:   # sent before the connection, but it can be read after
                            self.reply(udp, room, names)
                        if self.pair(sock, room, names.get(peer, peer)):
                            return
                    except (Gone, ValueError, OSError) as error:
                        if self.stopping.is_set():
                            return
                        if isinstance(error, Gone):
                            self.tell("retry", str(error))
                        room = secrets.token_bytes(8)   # a player who was refused has to find the game again
                        self.tell("open", self.player)
                    finally:
                        self.sock = None

    def announce(self, udp, room):
        for target in set((wire.networks() if self.targets is None else self.targets).values()):
            try:
                udp.sendto(wire.BEACON + room + self.player.encode("utf-8"), (target, self.port))
            except OSError:
                pass

    def reply(self, udp, room, names):
        """Answer one datagram. Returns the address of a joiner who asks to be called."""
        try:
            data, source = udp.recvfrom(192)
            addresses(source[0], self.bind or None, self.port)
            if len(data) == len(wire.QUERY) + 12 and data.startswith(wire.QUERY):
                token = data[-12:]
                udp.sendto(wire.OFFER + token + room, source)
                udp.sendto(wire.name_packet(token, room, self.player), source)
            elif data == wire.CALL + room:
                return source[0]
            elif (named := wire.read_name(data)) and len(names) < 64:
                names[source[0]] = named[1]   # shown beside the pairing number, which is what identifies a player
        except (ValueError, OSError):
            pass

    def search(self):
        with ExitStack() as stack:
            tcp = udp = None
            if self.listen:
                try:
                    tcp, udp = stack.enter_context(wire.listener(self.bind, self.port))
                except OSError:
                    LOG.info("event=lobby_not_listening")
            heard = {}
            while True:
                self.search_again.clear()
                room, self.wanted = self.wanted, None
                if room is not None:
                    if self.reach(room, tcp, udp):
                        return
                    continue
                names = {}
                found = {(key, peer): Room(key, names.get(key, wire.label(key)), local, peer)
                         for key, local, peer in wire.discover(addresses, self.targets, self.port, 1.2, names)}
                found = {key: Room(one.id, names.get(one.id, one.name), one.local, one.peer) for key, one in found.items()}
                self.hear(udp, heard)
                rooms = {key: one for key, (one, _) in heard.items()} | found
                if self.wanted is None:
                    self.tell("rooms", sorted(rooms.values(), key=lambda one: (one.name, one.route, one.peer)))
                    self.search_again.wait(1.0)
                elif self.stopping.is_set():
                    raise Stopped

    def hear(self, udp, heard):
        """The announcements that arrived; a game that is silent for four seconds is gone."""
        now = time.monotonic()
        while udp is not None and select.select([udp], [], [], 0)[0]:
            try:
                data, (peer, port) = udp.recvfrom(192)
                if port != self.port or not data.startswith(wire.BEACON) or len(data) < len(wire.BEACON) + 8 or len(heard) >= 32:
                    continue
                local, peer = addresses(peer, self.bind or None, self.port)
            except (ValueError, OSError):
                continue
            room = data[len(wire.BEACON):][:8]
            name = wire.clean_name(data[len(wire.BEACON) + 8:].decode("utf-8", errors="replace"))
            heard[room, peer] = Room(room, name or wire.label(room), local, peer), now
        for key in [key for key, (_, when) in heard.items() if now - when > 4]:
            del heard[key]

    def reach(self, room, tcp, udp):
        """Connect to the chosen game, or have it connect to us, then pair. True: the game starts."""
        self.tell("connecting")
        try:
            with ExitStack() as stack:
                sock = self.connect(room, tcp, udp)
                stack.enter_context(sock)
                self.sock = sock
                return self.pair(sock, room.id, room.name)
        except (Gone, ValueError, OSError) as error:
            if self.stopping.is_set():
                raise Stopped from error
            self.tell("retry", str(error) if isinstance(error, Gone) else "The two launchers could not be paired. Use the same Liftoff version on both.")
        finally:
            self.sock = None
        return False

    def connect(self, room, tcp, udp):
        sock = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
        try:
            sock.settimeout(3 if tcp is not None and room.id != wire.EMPTY else 6)
            sock.bind((room.local, 0))
            with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as out:
                out.bind((room.local, 0))
                out.sendto(wire.name_packet(bytes(12), room.id, self.player), (room.peer, self.port))
            sock.connect((room.peer, self.port))
            return sock
        except OSError as error:
            sock.close()
            end = time.monotonic() + 8
            while tcp is not None and room.id != wire.EMPTY and time.monotonic() < end and not self.stopping.is_set():
                try:   # from the lobby's port: it answers the host's announcement, which its firewall lets through
                    udp.sendto(wire.name_packet(bytes(12), room.id, self.player), (room.peer, self.port))
                    udp.sendto(wire.CALL + room.id, (room.peer, self.port))
                except OSError:
                    pass
                if select.select([tcp], [], [], 0.7)[0]:
                    call, (peer, _) = tcp.accept()
                    if peer == room.peer:
                        return call
                    call.close()
            raise Gone("That game does not answer. Check that the host's lobby is open and that its firewall allows Liftoff.") from error

    def pair(self, sock, room, who):
        """From the connection to the start. True: both start."""
        try:
            session = wire.Session(sock, self.host, room)
            session.barrier(b"identity")
        except ConnectionError as error:
            raise Gone("The other player left.") from error
        self.answered.clear()
        self.tell("code", f"{int.from_bytes(session.value(b'compare')[:4], 'big') % 1000000:06d}", who)
        sock.settimeout(ANSWER_TIME)
        try:
            if self.host:
                proof = self.wait_answer(sock)
                sock.sendall(session.value(b"Happroved"))   # Session.barrier, with the joiner's half already read
                wire.check(proof + wire.receive(sock, 32 - len(proof)), session.value(b"Japproved"))
            else:
                session.barrier(b"approved")
            self.tell("checking")
            sock.settimeout(CHECK_TIME + 5)
            role = "host" if self.host else "join"
            if self.check is not None:
                probe = lan.Session(role, session.local, session.peer, session.value(b"probe")[:16].hex())
                try:
                    works = self.check(probe)
                except (subprocess.TimeoutExpired, OSError):
                    works = False
                if not works:
                    raise Gone("The two games cannot reach each other. Allow Orbitals in the firewall of both machines (UDP 47015), then try again.")
            session.barrier(b"udp-passed")
            sock.settimeout(5)
            for left in (3, 2, 1):
                self.tell("count", left)
                time.sleep(1)
                session.barrier(b"count" + bytes([left]))   # the last one finds out whether the other player is still there
            self.tell("ready", lan.Session(role, session.local, session.peer, session.value(b"game")[:16].hex()))
            return True
        except TimeoutError as error:
            raise Gone("The other player did not answer in time.") from error
        except ConnectionError as error:
            raise Gone("The other player left." if self.host else "The host left or said no.") from error

    def wait_answer(self, sock):
        """Until the host's player answers. A joiner sends its proof at once: reading it here is what lets a departure behind it be seen."""
        end, proof = time.monotonic() + ANSWER_TIME - 5, b""
        while not self.answered.wait(0.2):
            if len(proof) <= 32 and select.select([sock], [], [], 0)[0]:
                data = sock.recv(33 - len(proof))
                if not data:
                    raise Gone("The other player left.")
                proof += data
            if time.monotonic() > end:
                raise Gone("The player waited too long for an answer.")
        if self.stopping.is_set():
            raise Stopped
        if not self.answer:
            raise Gone("You declined this player.")
        if len(proof) > 32:
            raise ValueError("unexpected data")
        return proof
