"""Reconstruct the KI2 v1.4 startup RAM used by portrait and movie extraction."""

import hashlib
import struct
import boot_stub

BOOT_ROM = "ki2-l14.u98"
BOOT_ROM_SHA1 = "aa7a2a9d72a47dd0ea2ee7b2776b79288060b179"
# The sound ROMs, as extract_ki2_stage_audio.py names them.
SOUND_ROMS = {
    "ki2_l1.u10": "acfc9460cd5df01403b7f00b2f68c2a8734ad6d3",
    "ki2_l1.u11": "fe7fc78f1c60b15f2bbdc4c455f55cdf30f48ed4",
    "ki2_l1.u12": "9997a83432cb720f65b40a8af46f31a5d0d16d8e",
    "ki2_l1.u13": "7ff164fc2f079d039921594be92208973d43aa03",
    "ki2_l1.u33": "0ab6dbfb76e9fa2db072e287864ad1f9d514dd9b",
    "ki2_l1.u34": "48456a7b6592c40bc9c664dcd2ee2cfd91942811",
    "ki2_l1.u35": "24a3ff009c8a7f5a0bfcb198b8dcb5df365770d3",
    "ki2_l1.u36": "0fca72c40067034939b984b4bf32972a5a6c26af",
}
ROMS = {BOOT_ROM: BOOT_ROM_SHA1, **SOUND_ROMS}
DISK_BYTES = 457673216
DISK_SHA1 = "ab0242233d2eaf9d907abe246a54e09a8a2561a5"
CHD_SHA1 = "e7c9291b4648eae0012ea0cc230731ed4987d1d5"

RAM_BASE = 0x88000000
RAM_SIZE = 0x800000
SECTOR = 512
BANK_ADDRESS = 0x88090100
BANK_SECTOR = 0x190
BANK_SECTORS = 0x1E5
# The start-up code that reads the bank: a2 = sectors, a1 = first sector,
# t0 = address, then the disk read at 0x8801BAD0.
BANK_LOAD = {
    0x88000404: 0x3C088809,  # lui   t0, 0x8809
    0x88000408: 0x240601E5,  # addiu a2, zero, 0x1e5
    0x8800040C: 0x24050190,  # addiu a1, zero, 0x190
    0x88000410: 0x0E006EB4,  # jal   0x8801bad0
    0x88000414: 0x35080100,  # ori   t0, t0, 0x100
}
RAM_SHA256 = "39a7d9a89025c6b28d8141b27704fd5f95f4e30f5b6f579f3764466fa3e0d032"


class InputError(ValueError):
    """An input is not the Killer Instinct 2 v1.4 file this tool needs."""


def build_ram(boot_rom, disk):
    """Return the 8 MiB RAM image the KI2 tools read."""
    if hashlib.sha1(boot_rom).hexdigest() != BOOT_ROM_SHA1:
        raise InputError(f"{BOOT_ROM} is not the Killer Instinct 2 v1.4 boot ROM")
    ram = bytearray(boot_stub.run(boot_rom).main_ram)
    if len(ram) != RAM_SIZE:
        raise InputError(
            f"the boot stub filled {len(ram)} bytes of RAM, not {RAM_SIZE}"
        )
    for address, word in BANK_LOAD.items():
        if struct.unpack_from("<I", ram, address - RAM_BASE)[0] != word:
            raise InputError(
                f"the start-up code's disk read at {address:#x} has changed"
            )
    with open(disk, "rb") as stream:
        stream.seek(BANK_SECTOR * SECTOR)
        bank = stream.read(BANK_SECTORS * SECTOR)
    if len(bank) != BANK_SECTORS * SECTOR:
        raise InputError(f"{disk} is too short to hold the start-up bank")
    start = BANK_ADDRESS - RAM_BASE
    ram[start : start + len(bank)] = bank
    digest = hashlib.sha256(ram).hexdigest()
    if digest != RAM_SHA256:
        raise InputError(f"the rebuilt RAM has SHA-256 {digest}, not {RAM_SHA256}")
    return bytes(ram)
