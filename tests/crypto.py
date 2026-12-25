#!/usr/bin/env python3
"""Test and time the cryptography an sshd needs (sdk/crypto: x25519.h, sha256.h, sha512.h, chacha.h; ssh.md).

    python3 tests/crypto.py             (or: make test-crypto)
    python3 tests/crypto.py --asm       with the field and the hashes in assembly (the library's _fe_mula,
                                        _fe_sqra, ..., _sha256_blka, _sha512_blka)
    python3 tests/crypto.py --pc        the C++ (as C) on this PC, with gcc -m32: as sshd's Linux build
                                        (tests/sshd.py) has it, against the same references

A C++ program computes what the reference implementation (Python's `cryptography`) computes, and
times each piece on the CPC with jiffies() (50ths of a second):

  - X25519: the test vector of RFC 7748, section 5.2, and a public key from a secret (6.1);
  - fe_mul, fe_mul by a24 (a short number first) and fe_sqr, 200 times each: what a scalar
    multiplication spends its time in;
  - SHA-256 over 6400 bytes (100 blocks), SHA-512 over the same (50 blocks of 128);
  - ChaCha20 (OpenSSH's form: 64-bit nonce and counter), 20 blocks of 64 bytes;
  - Poly1305 over 320 bytes (20 blocks of 16);
  - AES-128, 20 blocks, and GHASH (GCM's multiplication), 20 times, bit by bit and by a table of H
    (4 bits at a time): the other way to encrypt;
  - Ed25519: RFC 8032's key and signature, and a signature with a nonce prepared in advance.
It runs in the 576K emulator. The times are what ssh.md reasons from.
"""
import os, shutil, subprocess, sys, tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(ROOT, "tools"))
sys.path.insert(0, os.path.join(ROOT, "tests"))
BUILD = os.path.join(ROOT, "build", "cryptotest")
bad = 0

SCALAR = "a546e36bf0527c9d3b16154b82465edd62144c0ac1fc5a18506a2244ba449ac4"
POINT = "e6db6867583030db3594c1a424b15f7c726624ec26b3353b10a903a6d0ab1c4c"
ALICE = "77076d0a7318a57d3c16c17251b26645df4c2f87ebc0992ab177fba51db92c2a"
KEY = bytes(range(32))
NONCE = bytes(range(100, 108))
EDSEED = "4ccd089b28ff96da9db6c346ec114e0f5b8a319f35aba624da8cf6ed4fb8a6fb"     # RFC 8032 7.1, test 2 (message 72)

PROG = r"""#include <stdio.h>
#include <unistd.h>
#include "x25519.h"
#include "sha256.h"
#include "sha512.h"
#include "chacha.h"
#include "aes.h"
#include "ed25519.h"

unsigned char a[32], b[32], out[64], buf[320], g8raw[4640 + 255];

void hex(char *what, unsigned char *p, int n)
{
    int i;
    printf("%s ", what);
    for (i = 0; i < n; i++)
        printf("%x%x", p[i] >> 4, p[i] & 15);
    printf("\n");
}

void from_hex(unsigned char *p, char *s)
{
    int i, c, v;
    for (i = 0; i < 64; i++) {
        c = s[i];
        v = c <= '9' ? c - '0' : c - 'a' + 10;
        if (i & 1)
            p[i >> 1] = p[i >> 1] | v;
        else
            p[i >> 1] = v << 4;
    }
}

long t0;

void clock_on()
{
    t0 = jiffies();
}

void took(char *what, int n)
{
    long d = jiffies() - t0;
    printf("time %s %u %u %d\n", what, (unsigned)(d >> 16), (unsigned)d, n);
}

void ed_part()                          /* crypt ed: Ed25519 alone */
{
    unsigned char sd[32], ka[32], pre[32], pub[32], sig[64], rnd[64], r[32], R[32], msg[1];
    int i, k;
    fe x, y;
    from_hex(a, "%SCALAR%");
    from_hex(b, "%POINT%");
    fe_init();
    fe_unpack(x, a);
    fe_unpack(y, b);
    fe_mul(x, x, y);
    clock_on();
    for (i = 0; i < 200; i++)
        fe_mulx(x, x);                  /* x * y: the multiples of y are still there */
    took("fe_mulx", 200);
    fe_pack(out, x);
    hex("femulx", out, 32);
    for (k = 0; k < 4; k++) {           /* numbers mod L: 2^512 - 1, and three of a pattern */
        for (i = 0; i < 64; i++)
            rnd[i] = k ? i * (37 * k) + 11 * k + (i >> 3) * k : 255;
        sc_reduce(r, rnd);
        msg[0] = '0' + k;
        hex(k == 0 ? "scred0" : k == 1 ? "scred1" : k == 2 ? "scred2" : "scred3", r, 32);
    }
    clock_on();
    for (i = 0; i < 10; i++)
        sc_reduce(r, rnd);
    took("sc_reduce", 10);
    from_hex(sd, "%EDSEED%");
    clock_on();
    ed25519_key(ka, pre, pub, sd);
    took("edkey", 1);
    hex("edpub", pub, 32);
    msg[0] = 0x72;
    clock_on();
    ed25519_sign(sig, msg, 1, ka, pre, pub);
    took("edsign", 1);
    hex("edsigr", sig, 32);
    hex("edsigs", sig + 32, 32);
    for (i = 0; i < 64; i++)
        rnd[i] = i * 5 + 1;
    clock_on();
    ed25519_nonce(r, R, rnd);
    took("ednonce", 1);
    clock_on();
    ed25519_finish(sig, R, r, msg, 1, ka, pub);
    took("edfinish", 1);
    hex("edfinr", sig, 32);
    hex("edfins", sig + 32, 32);
    printf("ed done\n");
}

void ciphers()                          /* crypt c */
{
    struct sha256 s;
    int i, k;
    unsigned char key[32], nonce[8];
    for (i = 0; i < 32; i++)
        key[i] = i;
    for (i = 0; i < 8; i++)
        nonce[i] = 100 + i;
    for (i = 0; i < 320; i++)
        buf[i] = i * 7 + 3;
    clock_on();
    sha256_init(&s);
    for (i = 0; i < 20; i++)
        sha256_add(&s, buf, 320);
    sha256_done(&s, out);
    took("sha256", 101);
    hex("sha256", out, 32);
    {
        struct sha512 q;
        clock_on();
        sha512_init(&q);
        for (i = 0; i < 20; i++)
            sha512_add(&q, buf, 320);
        sha512_done(&q, out);
        took("sha512", 51);
        hex("sha512a", out, 32);                /* (two lines: a screen row is 80 characters) */
        hex("sha512b", out + 32, 32);
    }

    clock_on();
    for (i = 0; i < 20; i++)
        chacha_block(buf + (i & 3) * 64, key, nonce, i);
    took("chacha", 20);
    hex("chacha", buf + 3 * 64, 32);           /* (two lines: a screen row is 80 characters) */
    hex("chacha2", buf + 3 * 64 + 32, 32);

    clock_on();
    poly1305(out, buf, 320, key);
    took("poly1305", 20);
    hex("poly1305", out, 16);

    {
        unsigned char rk[176], blk[16], h[16];
        for (i = 0; i < 16; i++)
            blk[i] = 17 * i;
        aes128_key(rk, key);
        clock_on();
        for (i = 0; i < 20; i++)
            aes128_block(rk, blk, blk);
        took("aes128", 20);
        hex("aes128", blk, 16);
        for (i = 0; i < 16; i++) {
            h[i] = key[i] * 3 + 1;
            blk[i] = 200 - i;
        }
        clock_on();
        for (i = 0; i < 20; i++)
            ghash_mul(blk, h);
        took("ghash", 20);
        hex("ghash", blk, 16);
        {
            unsigned char tab[304];
            for (i = 0; i < 16; i++)
                blk[i] = 200 - i;
            ghash_table(tab, h);
            clock_on();
            for (i = 0; i < 20; i++)
                ghash_mul4(blk, tab);
            took("ghash4", 20);
            hex("ghash4", blk, 16);
        }
        {
            unsigned char *t8 = (unsigned char *)(((unsigned)g8raw + 255) & ~255);
            for (i = 0; i < 16; i++)
                blk[i] = 200 - i;
            ghash_table8(t8, h);
            clock_on();
            for (i = 0; i < 20; i++)
                ghash_mul8(blk, t8);
            took("ghash8", 20);
            hex("ghash8", blk, 16);
            {                           /* a packet of 512 bytes as sshd seals it (pkt.cpp) */
                unsigned char cb[16], x[16];
                int j;
                for (k = 0; k < 16; k++) {
                    cb[k] = k < 12 ? k : k == 15 ? 2 : 0;
                    x[k] = 0;
                }
                clock_on();
                for (j = 0; j < 5; j++) {   /* 5 times 320 bytes: 100 blocks */
                    aes128_ctr(rk, cb, buf, 320);
                    ghash8_blocks(x, buf, 320, t8);
                }
                took("gcm", 100);
                hex("gcm", x, 16);
            }
        }
    }

    printf("ciphers done\n");
}

int main(int argc, char **argv)
{
    fe x, y;
    int i;
    if (argc > 1 && argv[1][0] == 'e') {
        ed_part();
        return 0;
    }
    if (argc > 1) {                     /* crypt c: the hashes and the ciphers */
        ciphers();
        return 0;
    }
    printf("crypto ready\n");

    from_hex(a, "%SCALAR%");
    from_hex(b, "%POINT%");
    for (i = 0; i < 16; i++) {
        x[i] = a[2 * i] | (a[2 * i + 1] << 8);
        y[i] = b[2 * i] | (b[2 * i + 1] << 8);
    }
    fe_init();
    clock_on();
    for (i = 0; i < 200; i++)
        fe_mul(x, x, y);
    took("fe_mul", 200);
    fe_pack(out, x);
    hex("femul", out, 32);
    clock_on();
    for (i = 0; i < 200; i++)
        fe_mul(x, x25519_a24, x);
    took("fe_mul24", 200);
    fe_pack(out, x);
    hex("femul24", out, 32);
    clock_on();
    for (i = 0; i < 200; i++)
        fe_sqr(y, y);
    took("fe_sqr", 200);
    fe_pack(out, y);
    hex("fesqr", out, 32);

    clock_on();
    x25519(out, a, b);
    took("x25519", 1);
    hex("x25519", out, 32);
    from_hex(a, "%ALICE%");
    clock_on();
    x25519(out, a, x25519_base);
    took("x25519base", 1);
    hex("public", out, 32);
    printf("crypto done\n");
    return 0;
}
"""


def check(what, ok, show=None):
    global bad
    print("%s %s" % ("ok:  " if ok else "FAIL:", what))
    if not ok:
        bad += 1
        if show:
            print(show() if callable(show) else show)
    return ok


def reference():
    from cryptography.hazmat.primitives.asymmetric.x25519 import X25519PrivateKey, X25519PublicKey
    from cryptography.hazmat.primitives.ciphers import Cipher, algorithms
    from cryptography.hazmat.primitives import poly1305, hashes
    p = 2 ** 255 - 19
    x = int.from_bytes(bytes.fromhex(SCALAR), "little")
    y = int.from_bytes(bytes.fromhex(POINT), "little")
    for _ in range(200):
        x = x * y % p
    want = {"femul": x.to_bytes(32, "little").hex()}
    for _ in range(200):
        x = x * 121665 % p
    want["femul24"] = x.to_bytes(32, "little").hex()
    want["fesqr"] = pow(y, 2 ** 200, p).to_bytes(32, "little").hex()
    x0 = int.from_bytes(bytes.fromhex(SCALAR), "little") & (2 ** 255 - 1)      # (as fe_unpack takes it)
    want["femulx"] = (x0 * pow(y & (2 ** 255 - 1), 201, p) % p).to_bytes(32, "little").hex()
    L = 2 ** 252 + 27742317777372353535851937790883648493
    for k in range(4):
        n = bytes(((i * 37 * k + 11 * k + (i >> 3) * k) & 255) if k else 255 for i in range(64))
        want["scred%d" % k] = (int.from_bytes(n, "little") % L).to_bytes(32, "little").hex()
    buf = bytes((i * 7 + 3) & 255 for i in range(320))
    h = hashes.Hash(hashes.SHA256())
    h.update(buf * 20)
    want["sha256"] = h.finalize().hex()
    import hashlib
    h5 = hashlib.sha512(buf * 20).hexdigest()
    want["sha512a"], want["sha512b"] = h5[:64], h5[64:]
    stream = bytearray()
    for i in range(20):         # the 16 byte "nonce" of cryptography: counter (8, little endian), nonce (8)
        c = Cipher(algorithms.ChaCha20(KEY, i.to_bytes(8, "little") + NONCE), None).encryptor()
        stream = c.update(bytes(64))
        if i == 19:
            want["chacha"] = stream[:32].hex()
            want["chacha2"] = stream[32:].hex()
    blocks = bytearray(buf)
    for i in range(20):
        c = Cipher(algorithms.ChaCha20(KEY, i.to_bytes(8, "little") + NONCE), None).encryptor()
        k = c.update(bytes(64))
        blocks[(i & 3) * 64:(i & 3) * 64 + 64] = k
    want["poly1305"] = poly1305.Poly1305.generate_tag(KEY, bytes(blocks)).hex()
    from cryptography.hazmat.primitives.ciphers import modes
    blk = bytes(17 * i for i in range(16))
    enc = Cipher(algorithms.AES(KEY[:16]), modes.ECB()).encryptor()
    for _ in range(20):
        blk = enc.update(blk)
    want["aes128"] = blk.hex()

    def gmul(x, y):             # GCM's multiplication, bit by bit, on 128-bit integers (bit 0 = the top)
        r = 0xE1 << 120
        z, v = 0, y
        for i in range(127, -1, -1):
            if (x >> i) & 1:
                z ^= v
            v = (v >> 1) ^ r if v & 1 else v >> 1
        return z
    hh = int.from_bytes(bytes((k * 3 + 1) & 255 for k in KEY[:16]), "big")
    xx = int.from_bytes(bytes(200 - i for i in range(16)), "big")
    for _ in range(20):
        xx = gmul(xx, hh)
    want["ghash"] = want["ghash4"] = want["ghash8"] = xx.to_bytes(16, "big").hex()
    data, cb, xx = bytearray(blocks), bytearray(list(range(12)) + [0, 0, 0, 2]), 0     # a packet's seal
    for _ in range(5):
        for j in range(0, 320, 16):
            ks = enc.update(bytes(cb))
            data[j:j + 16] = bytes(a ^ b for a, b in zip(data[j:j + 16], ks))
            n = (int.from_bytes(cb[12:], "big") + 1) & 0xFFFFFFFF
            cb[12:] = n.to_bytes(4, "big")
        for j in range(0, 320, 16):
            xx = gmul(xx ^ int.from_bytes(data[j:j + 16], "big"), hh)
    want["gcm"] = xx.to_bytes(16, "big").hex()
    priv = X25519PrivateKey.from_private_bytes(bytes.fromhex(SCALAR))
    want["x25519"] = priv.exchange(X25519PublicKey.from_public_bytes(bytes.fromhex(POINT))).hex()
    alice = X25519PrivateKey.from_private_bytes(bytes.fromhex(ALICE))
    from cryptography.hazmat.primitives import serialization
    want.update(ed_reference())
    want["public"] = alice.public_key().public_bytes(serialization.Encoding.Raw, serialization.PublicFormat.Raw).hex()
    return want


def ed_reference():
    """Ed25519 by cryptography (RFC 8032), and the signature with a nonce from 64 given bytes in plain Python."""
    from cryptography.hazmat.primitives.asymmetric.ed25519 import Ed25519PrivateKey
    from cryptography.hazmat.primitives import serialization
    import hashlib
    seed = bytes.fromhex(EDSEED)
    k = Ed25519PrivateKey.from_private_bytes(seed)
    pub = k.public_key().public_bytes(serialization.Encoding.Raw, serialization.PublicFormat.Raw)
    sig = k.sign(b"\x72")
    want = {"edpub": pub.hex(), "edsigr": sig[:32].hex(), "edsigs": sig[32:].hex()}
    p, L = 2 ** 255 - 19, 2 ** 252 + 27742317777372353535851937790883648493
    d = -121665 * pow(121666, p - 2, p) % p
    def add(P, Q):
        (x1, y1), (x2, y2) = P, Q
        t = d * x1 * x2 * y1 * y2 % p
        return ((x1 * y2 + x2 * y1) * pow(1 + t, p - 2, p) % p, (y1 * y2 + x1 * x2) * pow(1 - t, p - 2, p) % p)
    def mul(n, P):
        R = (0, 1)
        while n:
            if n & 1:
                R = add(R, P)
            P, n = add(P, P), n >> 1
        return R
    by = 4 * pow(5, p - 2, p) % p
    u, v = (by * by - 1) % p, (d * by * by + 1) % p
    x2 = u * pow(v, p - 2, p) % p
    bx = pow(x2, (p + 3) // 8, p)
    if (bx * bx - x2) % p:
        bx = bx * pow(2, (p - 1) // 4, p) % p
    if bx & 1:
        bx = p - bx
    def enc(P):
        return (P[1] | (P[0] & 1) << 255).to_bytes(32, "little")
    a = int.from_bytes(hashlib.sha512(seed).digest()[:32], "little")
    a = (a & ~7 & ((1 << 255) - 1)) | (1 << 254)
    assert enc(mul(a, (bx, by))) == pub
    r = int.from_bytes(bytes((i * 5 + 1) & 255 for i in range(64)), "little") % L
    R = enc(mul(r, (bx, by)))
    h = int.from_bytes(hashlib.sha512(R + pub + b"\x72").digest(), "little") % L
    want["edfinr"], want["edfins"] = R.hex(), ((r + h * a) % L).to_bytes(32, "little").hex()
    return want


def run(asm):
    import cpctest
    import cc as cctest
    work = tempfile.mkdtemp(prefix="cryptotest")
    try:
        src = PROG.replace("%EDSEED%", EDSEED).replace("%SCALAR%", SCALAR).replace("%POINT%", POINT).replace("%ALICE%", ALICE)
        if asm:
            src = "#define FE_MUL_ASM\n#define SHA_ASM\n#define AES_ASM\n" + src
        open(os.path.join(work, "crypt.cpp"), "w").write(src)
        r = subprocess.run([sys.executable, os.path.join(ROOT, "tools", "lcc.py"), "crypt.cpp", "-o", "CRYPT",
                            "--pages", "64", "--no-map", "-I", os.path.join(ROOT, "sdk", "crypto")],
                           cwd=work, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
        print(r.stdout.strip().splitlines()[-1])
        if r.returncode:
            check("it compiles", False, r.stdout)
            return
        dsk = os.path.join(BUILD, "crypto.dsk")
        shutil.copy(os.path.join(ROOT, "dist", "lincpc.dsk"), dsk)
        cpctest.disc_remove(dsk, "FM", "NEOFETCH", "SERVICE", "CPK")
        subprocess.run(["iDSK", dsk, "-i", os.path.join(work, "CRYPT"), "-t", "2"], check=True,
                       stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        s = cctest.login(dsk)
        cctest.until(s, "cp /media/fd0/crypt /usr/bin/crypt; chmod 755 /usr/bin/crypt", "cp")
        got, times, text, oks = {}, {}, "", []
        for arg, mark, n in (("", "a", 200000), ("c", "c", 100000), ("ed", "e", 400000)):
            s.line("clear; crypt %s > /tmp/%s.out; echo mark_%s=$?" % (arg, mark, mark), settle=0)
            oks.append(s.wait_for("mark_%s=0" % mark, frames=n, step=500))   # (not "mark_a=": the command line has it)
            s.line("clear; cat /tmp/%s.out" % mark, settle=0)          # (each fits a screen)
            s.frames(300)
            text += s.text() + "\n"
            for l in s.text().splitlines():
                w = l.split()
                if len(w) == 2:
                    got[w[0]] = w[1]
                elif len(w) == 5 and w[0] == "time":
                    times[w[1]] = (int(w[2]) * 65536 + int(w[3]), int(w[4]))
        ok, oke = oks[0] and oks[1] and "ciphers" in got, oks[2]
        check("the program ran to its end", ok and "x25519" in got, text)
        check("crypt ed ran to its end", oke and "edfins" in got, text)
        want = reference()
        for k, what in (("femul", "fe_mul: 200 products mod 2^255-19"), ("femul24", "fe_mul: 200 products by a24"),
                        ("fesqr", "fe_sqr: 200 squares"), ("femulx", "fe_mulx: 200 products with the multiples kept"),
                        ("scred0", "sc_reduce: 2^512 - 1 mod L"), ("scred1", "and three numbers more"), ("scred2", "(2)"),
                        ("scred3", "(3)"), ("sha256", "SHA-256 of 6400 bytes"),
                        ("sha512a", "SHA-512 of the same"), ("sha512b", "and the rest of it"),
                        ("chacha", "ChaCha20 (OpenSSH's 64-bit nonce and counter)"), ("chacha2", "and the rest of the block"), ("poly1305", "Poly1305"), ("aes128", "AES-128, 20 blocks one after the other"),
                        ("ghash", "GHASH: 20 products in GF(2^128)"),
                        ("ghash4", "GHASH by a table of H, 4 bits at a time (Shoup): the same 20"),
                        ("ghash8", "and by one of 8 bits at a time"),
                        ("gcm", "AES-GCM as sshd seals a packet: the counter's blocks (aes128_ctr), their GHASH (ghash8_blocks)"),
                        ("x25519", "X25519: RFC 7748, 5.2"), ("public", "X25519 of the base point: RFC 7748, 6.1"),
                        ("edpub", "Ed25519: the public key of RFC 8032 7.1, test 2"),
                        ("edsigr", "Ed25519: its signature of 72, R"), ("edsigs", "and S"),
                        ("edfinr", "Ed25519 with a nonce prepared from 64 bytes: R"), ("edfins", "and S")):
            check(what, got.get(k) == want[k], lambda k=k: "got  %s\nwant %s" % (got.get(k), want[k]))
        print("times on the CPC (4 MHz, %s):" % ("fe_mul and SHA in assembly" if asm else "all C++"))
        for k, (j, n) in times.items():
            print("  %-11s %7.2f s for %3d: %8.1f ms each" % (k, j / 50, n, j * 20 / n))
    finally:
        shutil.rmtree(work, ignore_errors=True)


def run_pc():
    """The same program on the PC, as sshd's Linux build has it (gcc -m32: a long of 32 bits; the
    field's limbs of 16 bits are unsigned short there), against the same references."""
    work = tempfile.mkdtemp(prefix="cryptopc")
    try:
        src = PROG.replace("%EDSEED%", EDSEED).replace("%SCALAR%", SCALAR).replace("%POINT%", POINT).replace("%ALICE%", ALICE)
        src = src.replace("#include <unistd.h>", "#include <unistd.h>\nlong jiffies() { return 0; }", 1)
        open(os.path.join(work, "crypt.c"), "w").write(src)
        r = subprocess.run(["gcc", "-x", "c", "-std=gnu99", "-m32", "-funsigned-char", "-O1", "-w", "-I",
                            os.path.join(ROOT, "sdk", "crypto"), "crypt.c", "-o", "crypt"], cwd=work,
                           capture_output=True, text=True)
        if not check("it compiles with gcc -m32", r.returncode == 0, r.stdout + r.stderr):
            return
        text = subprocess.run(["./crypt"], cwd=work, capture_output=True, text=True).stdout
        text += subprocess.run(["./crypt", "c"], cwd=work, capture_output=True, text=True).stdout
        text += subprocess.run(["./crypt", "ed"], cwd=work, capture_output=True, text=True).stdout
        got = dict(l.split() for l in text.splitlines() if len(l.split()) == 2)
        want = reference()
        for k in sorted(want):
            check("on the PC: " + k, got.get(k) == want[k], lambda k=k: "got  %s\nwant %s" % (got.get(k), want[k]))
    finally:
        shutil.rmtree(work, ignore_errors=True)


def main():
    os.makedirs(BUILD, exist_ok=True)
    if "--pc" in sys.argv[1:]:
        run_pc()
        print("crypto: %s" % ("all ok" if not bad else "%d FAILED" % bad))
        return 1 if bad else 0
    run("--asm" in sys.argv[1:])
    print("crypto: %s" % ("all ok" if not bad else "%d FAILED" % bad))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
