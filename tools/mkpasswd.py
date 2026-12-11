#!/usr/bin/env python3
"""LinCPC password hashing - reference implementation and /etc/shadow tool.

The scheme ("$S$") is built to be practical on a Z80:

  * block cipher: Speck64/128 (NSA, 2013) - add, rotate, xor on 32 bit words,
    with rotations by 8 (a byte move on a Z80) and by 3
  * compression: Davies-Meyer,  H = E_block(H) xor H
  * the password is padded with #80 and zeroes to a multiple of 16 bytes;
    each 16 byte block is one cipher key
  * the start value is the 4 byte salt followed by "LinC"
  * the whole chain is repeated 32 times (key stretching: every guess costs
    a real CPC a noticeable fraction of a second)
  * only the first 31 characters of a password count

  shadow field:  $S$<8 hex digits salt>$<16 hex digits hash>

This is a small, salted, deliberately slow hash for a 1984 CPU. A 64 bit
digest is not a modern password hash; it keeps honest people out and makes
dictionary attacks against a stolen /etc/shadow slow *on a CPC*.

  tools/mkpasswd.py PASSWORD [SALTHEX]          print the shadow field
  tools/mkpasswd.py --shadow user:pass ...      print shadow lines
  tools/mkpasswd.py --selftest                  check the cipher test vector
"""
import os
import sys

ROUNDS = 27          # Speck64/128
STRETCH = 32
M32 = 0xFFFFFFFF


def ror(v, n):
    return ((v >> n) | (v << (32 - n))) & M32


def rol(v, n):
    return ((v << n) | (v >> (32 - n))) & M32


def speck_encrypt(x, y, k, l):
    """Speck64/128. (x, y) = block words, k = k[0], l = [l0, l1, l2]."""
    l = list(l)
    for i in range(ROUNDS):
        x = ((ror(x, 8) + y) & M32) ^ k
        y = rol(y, 3) ^ x
        new_l = ((k + ror(l[i % 3], 8)) & M32) ^ i
        k = rol(k, 3) ^ new_l
        l[i % 3] = new_l
    return x, y


def words(b):
    return [int.from_bytes(b[i:i + 4], "little") for i in range(0, len(b), 4)]


def lincpc_hash(password, salt):
    """password: bytes, salt: 4 bytes -> 8 byte digest."""
    data = password[:31] + b"\x80"
    data += b"\0" * (-len(data) % 16)
    h = salt + b"LinC"
    for _ in range(STRETCH):
        for off in range(0, len(data), 16):
            k0, l0, l1, l2 = words(data[off:off + 16])
            y, x = words(h)                 # bytes 0-3 = y, bytes 4-7 = x
            ex, ey = speck_encrypt(x, y, k0, [l0, l1, l2])
            enc = ey.to_bytes(4, "little") + ex.to_bytes(4, "little")
            h = bytes(a ^ b for a, b in zip(enc, h))
    return h


def shadow_field(password, salt=None):
    if salt is None:
        salt = os.urandom(4)
    return "$S$%s$%s" % (salt.hex().upper(), lincpc_hash(password.encode("latin1"), salt).hex().upper())


def selftest():
    # Speck64/128 test vector from the Speck paper
    k = [0x03020100, 0x0b0a0908, 0x13121110, 0x1b1a1918]
    x, y = speck_encrypt(0x3b726574, 0x7475432d, k[0], k[1:])
    assert (x, y) == (0x8c6fa548, 0x454e028b), (hex(x), hex(y))
    print("Speck64/128 test vector ok")


if __name__ == "__main__":
    a = sys.argv[1:]
    if not a:
        print(__doc__)
    elif a[0] == "--selftest":
        selftest()
    elif a[0] == "--shadow":
        for i, item in enumerate(a[1:]):
            user, pw = item.split(":", 1)
            # fixed salts keep the build reproducible
            salt = bytes([0x4C, 0x43, 0x50, 0x43 + i])
            print("%s:%s:" % (user, shadow_field(pw, salt)))
    else:
        salt = bytes.fromhex(a[1]) if len(a) > 1 else None
        print(shadow_field(a[0], salt))
