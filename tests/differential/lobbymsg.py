"""Lobby message packets for differential and enhanced tests (include/lobby/lobby_msg.h).

A Package function takes (message, LobbyMsg*). The tests pass three buffers: the message (larger than the struct, so
anything a parser stores past its end is compared too), the LobbyMsg, and the packet. Buffers go on the harness heap
one after another, each starting on a page, so the packet's address is known before the call and the LobbyMsg can
point at it.

The wire format, measured by writing a message with the original and reading it back: a type byte, the key as a C
string when encodeFlags has bit 1, then the value little-endian (a string: its characters and a NUL). Lists: 0x0C and
the key, then 0x0D before each element and 0x0E after the last; the array start sets encodeFlags to 1, so nothing
after it carries a key.
"""
import struct

from harness import HEAP

INT, UINT, SHORT, UCHAR, UINT64, FLOAT, XUID, STRING = 0, 1, 2, 5, 7, 8, 9, 10
ARRAY, ELEMENT, END = 12, 13, 14
WRITE, READ = 1, 2
LOBBYMSG_SIZE = 0x48
PACKET_SIZE = 0x1000
# the byte-order function pointers Swap_Init (1423B39C0) sets at startup; the write paths call through them
SWAP = ((0x159B5A140, 0x1423B3990), (0x159B58A38, 0x1423B39A0), (0x159B58A30, 0x1423B39B0),
        (0x159B46548, 0x1423B39B0))

_FMT = {INT: "<i", UINT: "<I", SHORT: "<h", UCHAR: "<B", UINT64: "<Q", FLOAT: "<f", XUID: "<Q"}


def page(n):
    return (n + 0xFFF) & ~0xFFF


def packet_address(message_size):
    """Where the third buffer lands: after the message and the LobbyMsg (harness.Machine.call)."""
    return HEAP + page(message_size + 16) + page(LOBBYMSG_SIZE + 16)


def lobbymsg(message_size, package_type, cursize, maxsize, encode_flags=0, readcount=0, overflowed=0):
    """message_size None: the LobbyMsg is the first buffer and the packet the second (a helper's own test)."""
    b = bytearray(LOBBYMSG_SIZE)
    at = HEAP + page(LOBBYMSG_SIZE + 16) if message_size is None else packet_address(message_size)
    struct.pack_into("<iiQQiiii", b, 0, overflowed, 1 if package_type == READ else 0,
                     at, 0, maxsize, cursize, 0, readcount)
    b[0x3C] = encode_flags & 0xFF
    struct.pack_into("<i", b, 0x40, package_type)
    return bytes(b)


def setup(w):
    for va, value in SWAP:
        w.u64(va, value)


class Writer:
    """Builds a packet as the original writes one."""

    def __init__(self, keys):
        self.keys = keys
        self.out = bytearray()

    def _key(self, kind, key):
        self.out.append(kind)
        if self.keys and key is not None:
            self.out += key.encode() + b"\0"

    def field(self, kind, key, value):
        self._key(kind, key)
        if kind == STRING:
            self.out += value + b"\0"
        else:
            self.out += struct.pack(_FMT[kind], value)

    def array(self, key):
        self._key(ARRAY, key)
        self.keys = False  # PackageArrayStart sets encodeFlags to 1

    def element(self):
        self.out.append(ELEMENT)

    def end(self):
        self.out.append(END)


def read_input(message_size, packet, encode_flags=0, readcount=0, maxsize=PACKET_SIZE):
    packet = bytes(packet)[:PACKET_SIZE]
    return {"args": [bytes(message_size), lobbymsg(message_size, READ, len(packet), maxsize, encode_flags, readcount),
                     packet + bytes(PACKET_SIZE - len(packet))], "setup": setup}


def write_input(message, maxsize, encode_flags=0):
    return {"args": [bytes(message), lobbymsg(len(message), WRITE, 0, maxsize, encode_flags), bytes(PACKET_SIZE)],
            "setup": setup}
