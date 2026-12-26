"""Sound bank rates and playback times (src/sound/snd_bank.cpp)."""
import struct

from harness import SCRATCH, TLS_BLOCK
from unicorn.x86_const import UC_X86_REG_RCX, UC_X86_REG_RDX


def entry(rate, frames=0):
    return struct.pack("<8xI12xB11x", frames, rate)


CASES = [{"symbol": "?SND_AssetBankGetFrameRate@@YAIPEBUSndAssetBankEntry@@@Z", "ret": "int",
          "inputs": [[entry(rate)] for rate in range(256)]}]


def playback(assets, name=b"sound\0", present=True, head=True):
    # A list of (storage, rate code, frame count). None denotes an alias without an asset id.
    aliases, bank = SCRATCH + 0x100, SCRATCH + 0x5000

    def setup(w):
        w.u64(SCRATCH + 0x10, aliases if head else 0)
        w.u32(SCRATCH + 0x18, len(assets))
        for i, asset in enumerate(assets):
            if asset:
                w.u32(aliases + 0xD8 * i + 0x38, i + 1)
                w.write(bank + 0x24 * i, entry(*asset[1:]))

    def lookup(storage):
        def find(mu):
            index = (mu.reg_read(UC_X86_REG_RCX) & 0xFFFFFFFF) - 1
            if assets[index][0] != storage:
                return 0
            mu.mem_write(mu.reg_read(UC_X86_REG_RDX), struct.pack("<Q", bank + 0x24 * index))
            return 1
        return find

    return {"args": [name], "setup": setup, "fakes": {
        "SND_BankAliasLookup": lambda mu: SCRATCH if present else 0,
        "SND_AssetBankFindEntry": lookup("streamed"), "SND_AssetBankFindLoaded": lookup("loaded")}}


def playback_inputs():
    missing = ("missing", 0, 0)
    stream = ("streamed", 6, 48001)
    loaded = ("loaded", 5, 88201)
    return [
        playback([], name=0), playback([], name=b"\0"), playback([], present=False), playback([]),
        playback([stream], head=False), playback([missing]), playback([None]), playback([stream, None, loaded]),
        playback([missing, stream, loaded]), playback([loaded, stream, missing]),
        playback([missing] * 63 + [stream, loaded]), playback([stream] * 64 + [None]),
        *[playback([(storage, rate, frames)]) for storage in ("streamed", "loaded")
          for rate in (*range(9), 255) for frames in (0, 47999, 0xFFFFFFFF)],
    ]


def find_alias(name, init, count, stop_during_hash=False):
    def setup(w):
        w.u32(0x1433BFD84, init)
        if count is not None:
            w.u32(SCRATCH + 0x18, count)

    fakes = {"SND_BankAliasLookup": lambda mu: SCRATCH if count is not None else 0}
    if stop_during_hash:
        def stop(mu):
            mu.mem_write(0x1433BFD84, bytes(4))
            return 1

        fakes["SND_HashName"] = stop
    return {"args": [name], "setup": setup, "fakes": fakes}


def loading(init, status):
    def setup(w):
        w.u32(0x1433BFD84, init)
        w.u32(0x14347F57C, status)
    return {"args": [], "setup": setup}


CASES.extend([
    {"symbol": "?SND_FindAlias@@YAPEBUSndAliasList@@PEBD@Z", "ret": "int64",
     "observe": {"SND_HashName": "s", "SND_BankAliasLookup": "i"},
     "inputs": [find_alias(name, init, count) for name in (0, b"\0", b"Sound_A\0") for init in (0, 1)
                for count in (None, 0, 1, 0x80000000)] + [find_alias(b"Sound_B\0", 1, 1, True)]},
    {"symbol": "?SND_HasLoadingBanks@@YA_NXZ", "ret": "char",
     "inputs": [loading(init, status) for init in (0, 1, 256, -1) for status in (0, 1, 0x100, 0xFF)]},
])


G_SB = 0x149474E80


def cached_alias(key, cached, missing, found):
    def setup(w):
        slot = key & 0xFFF
        w.write(G_SB + 0x50, struct.pack("<III", 0xFFFFFFFF, 4, 7))
        w.write(G_SB + 0x60 + 16 * slot, struct.pack("<I4xQ", cached, SCRATCH + 0x100))
        w.u32(G_SB + 0x10060 + 4 * slot, missing)

    return {"args": [key], "setup": setup, "fakes": {"SND_BankAliasLookup": lambda mu: SCRATCH if found else 0}}


CASES.append({"symbol": "?SND_BankAliasLookupCache@@YAPEBUSndAliasList@@I@Z", "ret": "int64",
              "observe": {"SND_BankAliasLookup": "i"}, "inputs": [
                  cached_alias(key, cached, missing, found) for key in (0, 1, 0x1000, 0xFFFFFFFF)
                  for cached in (0, key, key ^ 0x2000) for missing in (0, key, key ^ 0x3000) for found in (True, False)]})


LOADS = G_SB + 0x14060
LOAD_SIZE = 0x1278
BANK_LOCK = {"Sys_EnterCriticalSection": "i", "Sys_LeaveCriticalSection": "i"}
LOCK_FAKES = {name: (lambda mu: None) for name in BANK_LOCK}


def init_banks(w):
    w.write(TLS_BLOCK + 0x10, b"\1")
    w.u64(TLS_BLOCK + 0x20, SCRATCH + 0x9000)
    for i in range(32):
        w.u64(LOADS + LOAD_SIZE * i, 0)


def entries(w, addr, ids):
    for i, key in enumerate(ids):
        w.u32(addr + i * 0x24, key)
        w.u64(addr + i * 0x24 + 0x10, 0x1234 + i * 0x100)


def asset_in_use(key, first, second):
    def setup(w):
        for offset, start, ids in ((0x908, SCRATCH + 0x2000, first), (0x1220, SCRATCH + 0x3000, second)):
            w.u64(SCRATCH + offset, start)
            w.u32(SCRATCH + offset + 8, len(ids))
            entries(w, start, ids)
    return {"args": [key, SCRATCH], "setup": setup}


KEYS = (0, 3, 0x7FFFFFFF, 0x80000000, 0xFFFFFFFF)
CASES.append({"symbol": "?SND_AssetInUse@@YA_NIPEBUSndBankLoad@@@Z", "ret": "char", "inputs": [
    asset_in_use(key, first, second) for key in (*KEYS, 1, 4)
    for first, second in (((), ()), (KEYS, ()), ((), KEYS), (KEYS[:2], KEYS[2:]))]})


def find_asset(key, loaded, optional, first_state, last_bank):
    def setup(w):
        init_banks(w)
        for index, state, ids in ((0, first_state, KEYS), (4, 7, ()), (31, 7, (*KEYS[:2], 3, *KEYS[2:]))):
            if index == 31 and not last_bank:
                continue
            addr = LOADS + index * LOAD_SIZE
            start = SCRATCH + index * 0x200
            w.u64(addr, SCRATCH + 0x5000)
            entries(w, start, ids)
            if loaded:
                w.u64(addr + 0x1238, start)
                w.u64(addr + 0x1240, SCRATCH + 0x8000)
                w.u32(addr + 0x1250, len(ids))
                w.u32(addr + 0x1270, state)
            else:
                w.u64(addr + 0x908, start)
                w.u32(addr + 0x910, len(ids))
                w.u32(addr + 0x914, 123 + index)
                w.u32(addr + 0x918, state)

    return {"args": [key, b"\xCC" * 8, b"\xAA" * 8 if optional else 0], "setup": setup}


for loaded, symbol in (
    (False, "?SND_AssetBankFindEntry@@YA_NIPEAPEBUSndAssetBankEntry@@PEAH@Z"),
    (True, "?SND_AssetBankFindLoaded@@YA_NIPEAPEBUSndAssetBankEntry@@PEAPEBX@Z"),
):
    CASES.append({"symbol": symbol, "ret": "char", "observe": BANK_LOCK, "fakes": LOCK_FAKES, "inputs": [
        find_asset(key, loaded, optional, state, last) for key in (*KEYS, 4) for optional in (False, True)
        for state, last in ((0, False), (0, True), (1, True), (7, True))]})


def alias_bank(w, index, key, inactive, state, flags, chained):
    addr = LOADS + index * LOAD_SIZE
    bank = SCRATCH + 0x10000 + 0x1000 * index
    aliases, table, head = bank + 0x100, bank + 0x200, bank + 0x300
    w.u64(addr, bank)
    w.u32(addr + 0x125C, inactive)
    w.u32(addr + 0x1270, state)
    w.u32(bank + 0x20, 3)
    w.u64(bank + 0x28, aliases)
    w.u64(bank + 0x30, table)
    slot = key % 3
    if chained:
        w.write(table + slot * 4, struct.pack("<HH", 0, (slot + 1) % 3))
        w.u32(aliases + 8, key ^ 1)
        slot = (slot + 1) % 3
    w.write(table + slot * 4, struct.pack("<HH", 2, 0xFFFF))
    w.u32(aliases + 2 * 0x28 + 8, key)
    w.u64(aliases + 2 * 0x28 + 0x10, head)
    w.u32(aliases + 2 * 0x28 + 0x18, 1)
    w.u32(head + 0x68, flags)
    w.u32(head + 0x38, 42)


def alias_lookup(key, inactive, state, flags, chained, last):
    def setup(w):
        init_banks(w)
        alias_bank(w, 0, key, inactive, state, flags, chained)
        w.u64(LOADS + LOAD_SIZE, SCRATCH)  # present bank with zero aliases
        if last:
            alias_bank(w, 31, key, 0, 7, 0, False)
    return {"args": [key], "setup": setup}


CASES.append({"symbol": "?SND_BankAliasLookup@@YAPEBUSndAliasList@@I@Z", "ret": "int64",
              "observe": BANK_LOCK, "fakes": LOCK_FAKES, "inputs": [
                  alias_lookup(key, inactive, state, flags, chained, last)
                  for key in (0, 7, 0xFFFFFFFE) for chained in (False, True) for last in (False, True)
                  for inactive, state, flags in ((0, 7, 0), (1, 7, 0), (0, 6, 0), (0, 6, 0x2001), (0, 6, 0x3000))]})


def playback_from_bank(streamed, loaded):
    # Run the whole path from a name through a collision to one or both asset tables.
    def setup(w):
        init_banks(w)
        alias_bank(w, 31, 5381 * 65599 + ord("a"), 0, 7, 0, True)
        addr = LOADS + LOAD_SIZE * 31
        w.u32(addr + 0x918, int(streamed))
        w.u32(addr + 0x910, 1)
        w.u64(addr + 0x908, SCRATCH)
        w.u32(addr + 0x1250, int(loaded))
        w.u64(addr + 0x1238, SCRATCH + 0x100)
        w.u64(addr + 0x1240, SCRATCH + 0x800)
        w.write(SCRATCH, entry(5, 44101))
        w.write(SCRATCH + 0x100, entry(6, 96000))
        w.u32(SCRATCH, 42)
        w.u32(SCRATCH + 0x100, 42)
    return {"args": [b"A\0"], "setup": setup, "fakes": LOCK_FAKES}


CASES.append({"symbol": "?SND_GetPlaybackTime@@YAHPEBD@Z", "ret": "int",
              "inputs": playback_inputs() + [playback_from_bank(s, l) for s in (False, True) for l in (False, True)],
              "observe": {"SND_BankAliasLookup": "i", "SND_AssetBankFindEntry": "i", "SND_AssetBankFindLoaded": "i"}})


def effect_bank(key, inactive, last):
    def setup(w):
        init_banks(w)
        for i in (1, 31):
            if i == 31 and not last:
                continue
            slot = LOADS + LOAD_SIZE * i
            bank = SCRATCH + 0x1000 * i
            w.u64(slot, bank)
            w.u32(slot + 0x125C, inactive if i == 1 else 0)
            for offset, rows, stride in ((0x38, bank + 0x100, 0xA0), (0x48, bank + 0x500, 0x88)):
                w.u32(bank + offset, 4)
                w.u64(bank + offset + 8, rows)
                for j, value in enumerate((7, 0, 0xFFFFFFFF, 7)):
                    w.u32(rows + stride * j + 0x40, value)
    return {"args": [key], "setup": setup}


for symbol in ("?SND_GetDuckById@@YAPEAUSndDuck@@I@Z", "?SND_GetReverb@@YAPEAUSndReverb@@I@Z",
               "?SND_FindRowDuck@@YAPEAXI@Z", "?SND_FindRowReverb@@YAPEAXI@Z",
               "?sub_14265CC30@@YAPEAXI@Z", "?sub_14265CC40@@YAPEAXI@Z"):
    CASES.append({"symbol": symbol, "ret": "int64", "observe": BANK_LOCK, "fakes": LOCK_FAKES, "inputs": [
        effect_bank(key, inactive, last) for key in (0, 7, 8, 0xFFFFFFFF)
        for inactive in (0, 1, 0x100) for last in (False, True)]})


CASES.append({"symbol": "?SND_EntryCompare@@YAHPEBX0@Z", "ret": "int", "inputs": [
    [struct.pack("<I", a) + b"\xFF" * 32, struct.pack("<I", b) + bytes(32)] for a in KEYS for b in KEYS]})


BANK_CHECKS = {"Com_PrintWarning": "iiss", "Com_Error_": "siis"}
CHECK_FAKES = {name: (lambda mu: None) for name in BANK_CHECKS}
QSORT = "api-ms-win-crt-utility-l1-1-0.dll!qsort"


def bank_header(file=0, size=4096, table_offset=0x800, checksum=0x900, count=1, named=True):
    bank = bytearray(0x918)
    struct.pack_into("<III", bank, 0, 0x23585532, 15, 36)
    struct.pack_into("<I", bank, 0x14, count)
    struct.pack_into("<qqq", bank, 0x20, size, table_offset, checksum)
    if named:
        bank[0x800:0x805] = b"audio"
    struct.pack_into("<i", bank, 0x90C, file)
    return bank


def header_input(file=0, actual=4096, corrupt=None, globals_ok=True, **fields):
    bank = bank_header(file=file, **fields)
    if corrupt is not None:
        bank[corrupt] ^= 1

    def setup(w):
        w.u32(G_SB, 0x12233445 if globals_ok else 0)
        if 0 <= file < 128:
            w.u64(0x148E4C8B0 + 0x158 * file, actual)

    return {"args": [0, bytes(bank)], "setup": setup}


def toc_input(items, named=True, globals_ok=True):
    bank = bank_header(named=named)
    struct.pack_into("<QII", bank, 0x900, SCRATCH, len(items), 0xAABBCCDD)

    def setup(w):
        w.u32(G_SB, 0x12233445 if globals_ok else 0)
        for i, (size, offset) in enumerate(items):
            w.write(SCRATCH + 0x24 * i, struct.pack("<II8xq", len(items) - i, size, offset))

    return {"args": [0, bytes(bank)], "setup": setup}


CASES.extend([
    {"symbol": "?SND_HeaderCheck@@YA_NPEAUSndBank@@PEBUSndAssetBankLoad@@@Z", "ret": "char",
     "observe": BANK_CHECKS, "fakes": CHECK_FAKES, "inputs": [
         *[header_input(corrupt=c, named=n) for c in (None, 0, 4, 8) for n in (True, False)],
         *[header_input(file=f, actual=a) for f in (-1, 0, 127, 128) for a in (0, 4095, 4096)],
         *[header_input(count=n, table_offset=o) for n in (0, 1) for o in (0, 4096, 4097)],
         header_input(checksum=4096), header_input(checksum=4097), header_input(globals_ok=False),
     ]},
    {"symbol": "?SND_TocCheck@@YA_NPEAUSndBank@@PEAUSndAssetBankLoad@@@Z", "ret": "char",
     "observe": {**BANK_CHECKS, QSORT: "qqqq"}, "fakes": CHECK_FAKES, "inputs": [
         toc_input([]), toc_input([(32, 0x800)], globals_ok=False),
         *[toc_input([(32, 0x800), (size, offset)], named) for named in (False, True)
           for size in (0, 4095, 4096, 0xFFFFFFFF) for offset in (0, 4095, 4096)],
     ]},
])
