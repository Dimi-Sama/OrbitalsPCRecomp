# Python 3.10+ | Orbitals.exe | SwitchRecomp 0.4.1 Windows/Linux x64 | UE5 minor unknown
"""Two-seat launcher lobby for the Orbitals 1.0.5 Full world-wait runtime."""
from contextlib import ExitStack, contextmanager
import ctypes as c
import hashlib
import hmac
import ipaddress
import os
from pathlib import Path
import secrets
import select
import socket
import struct
import sys
import time

PORT = 47016
# Require matching first-frame support for both lobby participants.
MAGIC = b"ORB-LAN\x03" + bytes.fromhex("d6efcc0a51c1c792e1a83d986077ce97")
QUERY, OFFER, HELLO = (MAGIC + x for x in (b"?", b"!", b"+"))
# The name of a player's machine, for the launcher's list. A datagram of its own: launchers that do not know it ignore it.
NAME = MAGIC + b"n"
# A firewall on the host's side drops the searches of the others, not what the host sends: it also announces its game (BEACON, room,
# name), and a joiner that cannot reach it answers "call me" (CALL, room): then the host opens the connection.
BEACON, CALL = MAGIC + b"b", MAGIC + b"c"
EMPTY = bytes(8)
BROADCAST_NETS = tuple(map(ipaddress.IPv4Network, (
    "192.168.0.0/16", "10.0.0.0/8", "172.16.0.0/12", "26.0.0.0/8")))


class Cancelled(Exception):
    """The local player went back before launch."""


def interfaces():
    """Read local IPv4 addresses and netmasks without guessing the subnet size."""
    if os.name == "nt":
        table = c.WinDLL("iphlpapi").GetIpAddrTable
        table.argtypes = [c.c_void_p, c.POINTER(c.c_uint32), c.c_int]
        table.restype = c.c_uint32
        size = c.c_uint32()
        for _ in range(3):
            buf = c.create_string_buffer(size.value) if size.value else None
            result = table(buf, c.byref(size), 0)
            if result == 0 and buf:
                count, = struct.unpack_from("<I", buf)
                # MIB_IPADDRROW is 24 bytes. Address and mask are network order.
                for i in range(min(count, (len(buf) - 4) // 24)):
                    addr, mask = struct.unpack_from("4s4x4s", buf, 4 + 24 * i)
                    yield socket.inet_ntoa(addr), socket.inet_ntoa(mask)
                break
            if result != 122:  # ERROR_INSUFFICIENT_BUFFER
                break
    elif sys.platform.startswith("linux"):
        import fcntl
        with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as sock:
            for _, name in socket.if_nameindex():
                request = struct.pack("256s", os.fsencode(name)[:15])
                try:
                    addr, mask = (fcntl.ioctl(sock, op, request)[20:24] for op in (0x8915, 0x891b))
                except OSError:
                    continue
                yield socket.inet_ntoa(addr), socket.inet_ntoa(mask)


def networks():
    targets = {}
    for addr, mask in interfaces():
        try:
            network = ipaddress.IPv4Network((addr, mask), strict=False)
        except ValueError:
            continue
        if network.prefixlen <= 30 and any(network.subnet_of(n) for n in BROADCAST_NETS):
            targets[addr] = str(network.broadcast_address)
    return targets


def route_name(ip):
    if ip.startswith("26."):
        return "Radmin"
    if ipaddress.IPv4Address(ip) in ipaddress.IPv4Network("100.64.0.0/10"):
        return "Tailscale"
    return "LAN"


def label(room):
    return "Orbitals-" + room.hex()[:6].upper()


def clean_name(text):
    """A name as it is shown: printable, one line, at most 24 characters."""
    return " ".join("".join(ch if ch.isprintable() else " " for ch in text).split())[:24]


def name_packet(token, room, name):
    return NAME + token + room + clean_name(name).encode("utf-8")


def read_name(data, token=None):
    """(room, name) of a name datagram, None for anything else."""
    if not data.startswith(NAME) or not len(NAME) + 20 < len(data) <= len(NAME) + 20 + 96:
        return None
    if token is not None and data[len(NAME):len(NAME) + 12] != token:
        return None
    name = clean_name(data[len(NAME) + 20:].decode("utf-8", errors="replace"))
    return (data[len(NAME) + 12:len(NAME) + 20], name) if name else None


def discover(addresses, targets=None, port=PORT, seconds=2.4, names=None):
    """Send one lobby query per interface per round, never enumerate peers. `names`: filled with {room: name}."""
    targets = networks() if targets is None else targets
    token = secrets.token_bytes(12)
    found = {}
    with ExitStack() as stack:
        sockets = {}
        for local, dest in targets.items():
            sock = stack.enter_context(socket.socket(socket.AF_INET, socket.SOCK_DGRAM))
            try:
                sock.setsockopt(socket.SOL_SOCKET, socket.SO_BROADCAST, 1)
                sock.bind((local, 0))
            except OSError:
                continue
            sockets[sock] = dest
        end = time.monotonic() + seconds
        again = 0
        while sockets and (now := time.monotonic()) < end:
            if now >= again:
                for sock, dest in list(sockets.items()):
                    try:
                        sock.sendto(QUERY + token, (dest, port))
                    except OSError:
                        del sockets[sock]
                again = now + 0.7
                if not sockets:
                    break
            for sock in select.select(list(sockets), [], [], min(again, end) - now)[0]:
                try:
                    data, (addr, source) = sock.recvfrom(192)
                    if source == port and names is not None and len(names) < 32 and (named := read_name(data, token)):
                        names[named[0]] = named[1]
                    if source != port or len(data) != len(OFFER) + 20 or data[:-8] != OFFER + token:
                        continue
                    source_ip, remote = addresses(addr, sock.getsockname()[0], port)
                except (OSError, ValueError):
                    continue
                room = data[-8:]
                if room != EMPTY and len(found) < 32:
                    found[room, remote] = (room, source_ip, remote)
    # A host can be reachable through home Wi-Fi and Radmin simultaneously.
    # Keep both routes selectable, listing the local route first.
    return sorted(found.values(), key=lambda entry: (entry[0], route_name(entry[2]), entry[2]))


def choose(addresses, port=PORT):
    while True:
        print("\nSearching for open Orbitals lobbies...", flush=True)
        entries = discover(addresses, port=port)
        for i, (room, _, peer) in enumerate(entries, 1):
            print(f"  {i}   {label(room)}   1/2   {route_name(peer)}   {peer}")
        if not entries:
            print("No open lobby found. Check the host is waiting. Some VPNs block broadcasts.")
        answer = input("Lobby number, host IPv4, R to search again or Q to go back: ").strip()
        if answer.lower() == "q":
            raise Cancelled()
        if answer.lower() in ("r", ""):
            continue
        if answer.isascii() and answer.isdigit() and len(answer) <= 2 and 1 <= int(answer) <= len(entries):
            return entries[int(answer) - 1]
        try:
            peer = str(ipaddress.IPv4Address(answer))
            return EMPTY, *addresses(peer, None, port)
        except ValueError:
            print("Choose a listed lobby or a LAN, Radmin or Tailscale host address.")


def receive(sock, length):
    data = bytearray()
    end = time.monotonic() + sock.gettimeout()
    while len(data) < length:
        remaining = end - time.monotonic()
        if remaining <= 0 or not select.select([sock], [], [], remaining)[0]:
            raise TimeoutError("The other player did not respond. Reopen the lobby.")
        chunk = sock.recv(length - len(data))
        if not chunk:
            raise ConnectionError("The other player left or declined. No game started.")
        data.extend(chunk)
    return bytes(data)


def check(actual, expected):
    if not hmac.compare_digest(actual, expected):
        raise ValueError("Lobby mismatch. Use the same update and select the current lobby.")


class PairingUnavailable(RuntimeError):
    """The local Python runtime has no OpenSSL 3 provider."""


class Exchange:
    """OpenSSL 3 EVP X25519 using the same libcrypto shipped with CPython."""
    def __init__(self, stack):
        path = "libcrypto.so.3"
        if os.name == "nt":
            root = Path(sys.base_prefix)
            path = root / "DLLs" / "libcrypto-3.dll"
            if not path.is_file():
                path = root / "libcrypto-3.dll"
        try:
            lib = c.CDLL(str(path))
            ptr, size = c.c_void_p, c.c_size_t

            def load(name, result, *args):
                fn = getattr(lib, "EVP_PKEY_" + name)
                fn.argtypes, fn.restype = args, result
                return fn

            self.private = load("new_raw_private_key_ex", ptr, ptr, c.c_char_p, ptr, ptr, size)
            self.remote = load("new_raw_public_key_ex", ptr, ptr, c.c_char_p, ptr, ptr, size)
            self.free = load("free", None, ptr)
            self.context = load("CTX_new", ptr, ptr, ptr)
            self.destroy = load("CTX_free", None, ptr)
            self.init = load("derive_init", c.c_int, ptr)
            self.peer = load("derive_set_peer", c.c_int, ptr, ptr)
            self.derive = load("derive", c.c_int, ptr, ptr, c.POINTER(size))
            public = load("get_raw_public_key", c.c_int, ptr, ptr, c.POINTER(size))
        except (OSError, AttributeError) as exc:
            raise PairingUnavailable("Lobby pairing needs OpenSSL 3. Use options 4 and 5 for manual LAN.") from exc
        self.stack = stack
        self.key = self.keep(self.private(None, b"X25519", None, secrets.token_bytes(32), 32), self.free)
        self.public = self.output(public, self.key)

    def keep(self, obj, free):
        if not obj:
            raise ValueError("Could not initialize lobby pairing.")
        self.stack.callback(free, obj)
        return obj

    @staticmethod
    def output(fn, handle):
        buf, length = c.create_string_buffer(32), c.c_size_t(32)
        if fn(handle, buf, c.byref(length)) != 1 or length.value != 32:
            raise ValueError("Invalid lobby key exchange.")
        return buf.raw

    def shared(self, public):
        if len(public) != 32:
            raise ValueError("Invalid lobby public key.")
        other = self.keep(self.remote(None, b"X25519", None, public, 32), self.free)
        ctx = self.keep(self.context(self.key, None), self.destroy)
        if self.init(ctx) != 1 or self.peer(ctx, other) != 1:
            raise ValueError("Could not negotiate lobby keys.")
        return self.output(self.derive, ctx)


def handshake(sock, host, room):
    # Joiner commits first. Neither endpoint can choose its public key after
    # seeing the other's and then search for a particular comparison number.
    sock.settimeout(5)
    sock.setsockopt(socket.IPPROTO_TCP, socket.TCP_NODELAY, 1)
    with ExitStack() as stack:
        pair = Exchange(stack)
        if host:
            request = receive(sock, len(HELLO) + 40)
            check(request[:len(HELLO)], HELLO)
            if request[-40:-32] not in (room, EMPTY):
                raise ValueError("That lobby has closed. Search again.")
            sock.sendall(HELLO + room + pair.public)
            remote = receive(sock, 32)
            check(request[-32:], hashlib.sha256(HELLO + remote).digest())
        else:
            sock.sendall(HELLO + room + hashlib.sha256(HELLO + pair.public).digest())
            response = receive(sock, len(HELLO) + 40)
            check(response[:len(HELLO)], HELLO)
            if room != EMPTY:
                check(response[-40:-32], room)
            room, remote = response[-40:-32], response[-32:]
            sock.sendall(pair.public)
        ordered = pair.public + remote if host else remote + pair.public
        salt = hashlib.sha256(HELLO + room + ordered).digest()
        return hmac.digest(salt, pair.shared(remote), "sha256")


class Session:
    def __init__(self, sock, host, room):
        self.sock, self.host = sock, host
        self.local, self.peer = sock.getsockname()[0], sock.getpeername()[0]
        self.secret = handshake(sock, host, room)

    def value(self, purpose):
        # Separate HKDF expand labels for each proof and for the two runtimes.
        return hmac.digest(self.secret, MAGIC + purpose + b"\x01", "sha256")

    def barrier(self, stage):
        sender, other = (b"H", b"J") if self.host else (b"J", b"H")
        self.sock.sendall(self.value(sender + stage))
        check(receive(self.sock, 32), self.value(other + stage))

    def approve(self):
        self.barrier(b"identity")
        number = int.from_bytes(self.value(b"compare")[:4], "big") % 1000000
        print(f"\nOther player   {self.peer}\nPairing number   {number:06d}", flush=True)
        self.sock.settimeout(90)
        if self.host:
            answer = input("Compare both numbers. Press Enter if they match, or N to decline: ")
            if answer.strip():
                raise Cancelled()
        else:
            print("Tell the host your number and wait for approval. No key to type.", flush=True)
        self.barrier(b"approved")
        self.sock.settimeout(45)

    def countdown(self):
        self.barrier(b"udp-passed")
        self.sock.settimeout(5)
        for n in (3, 2, 1):
            print(f"Both ready. Starting in {n}...", flush=True)
            time.sleep(1)
            # The last round trip catches a peer that left during countdown.
            self.barrier(b"count" + bytes([n]))
        print("Starting Orbitals!", flush=True)


@contextmanager
def listener(bind, port):
    with socket.socket(socket.AF_INET, socket.SOCK_STREAM) as tcp, \
            socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as udp:
        if os.name == "nt":
            tcp.setsockopt(socket.SOL_SOCKET, socket.SO_EXCLUSIVEADDRUSE, 1)
            udp.setsockopt(socket.SOL_SOCKET, socket.SO_EXCLUSIVEADDRUSE, 1)
        else:
            tcp.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
        tcp.bind((bind, port))
        tcp.listen(2)
        udp.bind(tcp.getsockname())
        yield tcp, udp


def wait_for_player(tcp, udp, room, addresses):
    port = tcp.getsockname()[1]
    print(f"\n{label(room)}   1/2   Open lobby", flush=True)
    local_addresses = set(networks())
    local_addresses.update(ip for ip, _ in interfaces() if route_name(ip) == "Tailscale")
    for local in sorted(local_addresses):
        print(f"  {route_name(local)} address for direct join   {local}")
    print("Waiting for player 2. Choose J on the other PC. Ctrl+C cancels.", flush=True)
    while True:
        ready = select.select([tcp, udp], [], [], 0.4)[0]
        if udp in ready:
            try:
                data, source = udp.recvfrom(128)
                if len(data) == len(QUERY) + 12 and data.startswith(QUERY):
                    addresses(source[0], None, port)
                    udp.sendto(OFFER + data[-12:] + room, source)
            except (ValueError, OSError):
                pass
        if tcp in ready:
            sock, (addr, _) = tcp.accept()
            try:
                addresses(addr, sock.getsockname()[0], port)
                return Session(sock, True, room)
            except (OSError, ValueError):
                sock.close()
            except BaseException:
                sock.close()
                raise


@contextmanager
def connect(host, addresses, bind=None, port=PORT):
    with ExitStack() as stack:
        if host:
            with listener(bind or "", port) as (tcp, udp):
                session = wait_for_player(tcp, udp, secrets.token_bytes(8), addresses)
                stack.enter_context(session.sock)
        else:
            room, local, peer = choose(addresses, port)
            sock = stack.enter_context(socket.socket(socket.AF_INET, socket.SOCK_STREAM))
            sock.settimeout(6)
            sock.bind((local, 0))
            sock.connect((peer, port))
            session = Session(sock, False, room)
        session.approve()
        yield session
