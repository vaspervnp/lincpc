# SSH on the CPC — a study (plan item 23)

Status: built, 2026-12-16. `sshd` (`sdk/sshd`, the package `sshd`) logs OpenSSH in to LinCPC: in 1984 with the M4 Board, `ssh root@...` gets the shell of a login after a key exchange of 84 s on the CPC (159 s until plan item 211, 2026-12-25: section 9), and runs commands there (`make test-sshd`, section 8). This page began as the study, done 2026-12-13, of whether it could be done; the cryptography it rests on is `sdk/crypto` (`make test-crypto`).

The question: can a 4 MHz Z80 with no multiply instruction do the cryptography that today's SSH clients insist on, quickly enough for Bitvise or OpenSSH to log in to LinCPC? The user decided on 2026-12-11 that the CPC does the cryptography itself, with no gateway on a PC, and that a login taking a few minutes is acceptable. So the question is how many minutes, and what can bring that down.

**The answer, in short.** Yes. Logging in takes **about a minute and a half** (2½ minutes until plan item 211), measured piece by piece: the field arithmetic and the hashes are in assembly now (sections 4 and 9). Almost all of it is one Curve25519 multiplication that cannot be done in advance. Once logged in, typing is fine: a keystroke and its echo cost under a tenth of a second. Output comes at about 0.8 KB a second (measured, section 9), so `ls -l` of a full directory takes a couple of seconds. Neither client gives up during the wait by default: OpenSSH waits for ever, and Bitvise has had a configurable timeout since 9.65 whose default still has to be read in the client itself. The data cipher should be **AES-128-GCM**, not ChaCha20-Poly1305 as the plan assumed. Bitvise leaves ChaCha20 off by default, and on a Z80 AES-GCM comes out about twice as fast anyway (section 3).

## 1. What a login costs

SSH begins with a key exchange (RFC 4253, with RFC 8731 for Curve25519):

1. Both sides send their version and their lists of algorithms (KEXINIT).
2. The client sends its ephemeral public key Q_C.
3. **The server** computes the shared secret K = X25519(d, Q_C), the exchange hash H = SHA-256 of everything so far (1 to 3 KB, mostly the two KEXINITs), and signs H with its host key. It then sends Q_S, its host key and the signature.
4. Both derive the session keys from K and H with SHA-256, and switch on encryption.
5. The user logs in with a password, inside the encrypted channel (no public-key signature to verify).

What can be done **before** a client calls, while the CPC waits:

- the server's ephemeral key pair (d, Q_S = X25519(d, 9)): one Curve25519 multiplication, made ready for the next client after each login and at start-up;
- the hard part of the Ed25519 signature. A signature is R = r·B and S = r + SHA-512(R‖A‖H)·a mod L. R depends only on the nonce r, not on the message, so a fresh random r and its R can be prepared too. That is a fixed-base multiplication of minutes, done in idle time. At login only SHA-512 of 96 + 32 bytes and some arithmetic modulo L remain.

What is left **on the critical path**, between the client's Q_C and the server's answer:

| step | in C++ | section 4 done | now (section 9) |
|---|---|---|---|
| X25519(d, Q_C) | 956 s | 147 s (224 s before section 4's items 1 to 3) | 82 s |
| exchange hash, about 40 SHA-256 blocks | 32 s | 3.3 s | 3.3 s |
| Ed25519: SHA-512, 2 blocks, and S mod L | 6.5 s and the arithmetic | 0.5 s and the arithmetic (5.8 s, measured) | 0.64 s |
| key derivation, about 8 SHA-256 blocks | 6.4 s | 0.7 s | 0.7 s |
| **total** | **about 17 minutes** | **about 2.5 minutes** (159 s measured in 1984) | **84 s** (measured in 1984) |

## 2. What was measured

`tests/crypto.py` (`make test-crypto`) runs the pieces on the CPC in the 576K emulator, at the speed of a real 6128. It checks every result against Python's `cryptography` and `hashlib`: RFC 7748's test vectors for X25519, SHA-256, SHA-512, ChaCha20 in OpenSSH's form, Poly1305, AES-128 and GHASH. All of them agree.

| | all C++ | fe_mul, fe_sqr, fe_add, fe_sub, SHA-256, SHA-512 in assembly |
|---|---|---|
| fe_mul (a product mod 2^255 − 19) | 329 ms | **67.5 ms** (77.5 before section 4) |
| fe_sqr (a square), since 2026-12-13 | as fe_mul | **39.9 ms** |
| fe_mul by a24 = 121665 (3 bytes: the short number first) | as fe_mul | **13.2 ms** |
| X25519, one scalar multiplication | 956 s (16 min; 1036 s with the inversion of 506 products) | **147 s (2 min 27 s)**; 224 s with the first fe_mul (77.5 ms) alone |
| SHA-256, one 64-byte block | 785 ms | **83 ms** |
| SHA-512, one 128-byte block (for Ed25519), since 2026-12-13 | 3255 ms | **249 ms** |
| ChaCha20, one 64-byte block | 534 ms | (C++) |
| Poly1305, per 16 bytes | 398 ms | (C++) |
| AES-128, one 16-byte block | 231 ms | (C++) |
| GHASH, one product in GF(2^128), bit by bit | 876 ms | (C++) |

The library is `sdk/crypto`: `x25519.h` (the field in sixteen 16-bit limbs, the Montgomery ladder, the inversion chain of 254 squarings and 11 products), `sha256.h`, `sha512.h`, `chacha.h` (ChaCha20, Poly1305), `aes.h` (AES-128, GHASH). With `FE_MUL_ASM` defined, `x25519.h` uses four routines of the C library (`_fe_mula`, `_fe_sqra`, `_fe_adda`, `_fe_suba` in `sdk/lib/libc.asm`); with `SHA_ASM`, the hashes use `_sha256_blka` and `_sha512_blka`. Like the rest of libc they are assembly, and like the game routines they are not in `cc`'s library: a program that `cc` builds on the CPC gets the C++ versions.

**Why C++ is slow here.** lcc does 32-bit arithmetic through library calls: a 32×32 multiplication, a shift loop for every rotation, a call for every add. ChaCha20, Poly1305 and SHA-256 are nothing but 32-bit operations. AES and GHASH work on bytes, which an assembly version handles directly, so their C++ times tell little about what they would cost in assembly (section 3).

**How fe_mul did it in assembly, until plan item 211** (section 9 has the way that replaced it). It worked on bytes: 32 × 32 = 1024 byte products, each from a table of quarter squares (x·y = q[x+y] − q[|x−y|], q[n] = ⌊n²/4⌋, 1K built once on a page boundary). There is no multiply loop. The two numbers are first copied to a work page, the page after the table, so that their pointers move within one page. Products are summed column by column in a 24-bit register sum (product scanning), with the two operand pointers in the alternate register set and the bookkeeping of the columns in registers. Then the top 32 bytes fold onto the bottom times 38, since 2^256 ≡ 38. That is about 66 µs per byte product, all included (the inner loop alone is about 50 µs; LinCPC's interrupts take about 14%). fe_mul skips the top bytes of its first number that are 0, so a24 · e is 96 byte products. fe_sqr makes each cross product a[i]·a[j], i < j, once and doubles the column: 528 byte products. Products are 98% of an X25519: 255 ladder steps of 10 (4 squares, one by a24, 5 others), plus 265 for the inversion (254 squares).

## 3. Once logged in: typing and output

A packet carries the length, the data, padding and a tag. A keystroke is one small packet of 32 bytes or so, and so is its echo. Estimates for assembly versions of the ciphers, worked out from the same 75 µs per byte product and a count of instructions for the rest:

| | per 16 bytes (estimate) | a keystroke packet | output |
|---|---|---|---|
| chacha20-poly1305@openssh.com | about 32 ms (ChaCha20 8, Poly1305 24: its 289 byte products) | about 170 ms | about 0.5 KB/s |
| **aes128-gcm@openssh.com** | about 15 ms (AES 7, GHASH with 4-bit tables 8) | about 45 ms | **about 1.1 KB/s** |
| aes128-ctr + hmac-sha2-256 | AES 7, plus SHA-256 at about 55 ms per 64 bytes, 4 blocks a packet | about 250 ms | about 0.7 KB/s |

So **aes128-gcm@openssh.com** is the choice. It is the fastest of the three on this machine, both clients offer it by default, and the Terrapin attack (2023) does not touch GCM. LinCPC should still announce strict key exchange (`kex-strict-s-v00@openssh.com`): resetting the sequence numbers at NEWKEYS costs nothing.

## 4. Making the exchange faster

In the order of what they are worth for X25519 (224 s before the first three, which are done: 147 s now):

1. ~~**A squaring of its own.**~~ Done 2026-12-13: `fe_sqr`. A square needs 528 of the 1024 byte products. Four of the ten products in a ladder step are squares, and so are 254 of the inversion's 265. 39.9 ms a square instead of 77.5: 48 s saved.
2. ~~**Multiplying by the constant 121665** (a24).~~ Done 2026-12-13, in a general way: `fe_mul` skips the top bytes of its first number that are 0, and a24 (3 bytes) comes first. 96 byte products instead of 1024, 13.2 ms: 16 s saved.
3. ~~**A tighter inner loop.**~~ Done 2026-12-13, in part: the numbers on a work page, so their pointers step within a page; `x + y` added straight from memory; the bookkeeping of the 63 columns in registers instead of variables (it was 9 ms of a product). The table stayed as it was: with the high bytes beside the low bytes, the carry of `x + y` costs as much as the step it saves. 67.5 ms instead of 77.5: 13 s saved. Left: Karatsuba (three products of 16 bytes instead of four), worth about a tenth of an fe_mul; a shorter column for squares (2 to 3 s).
4. ~~SHA-256 and SHA-512 in assembly.~~ Done 2026-12-13: `_sha256_blka` and `_sha512_blka`. A word is in registers (BCDE, and the alternate BCDE for SHA-512's 64 bits); a turn by whole bytes costs nothing, because the bytes are taken in another order, so only one to three single-bit turns are left per term. The working variables stand in an array that moves one word a round, so a round writes the new a and adds to d instead of moving all eight. Ch and Maj go straight into the sum, the carry kept in the other flag register. SHA-256 is 9.5 times faster than the C++ (83 ms a block), SHA-512 13 times (249 ms; in C++ it needs 64-bit arithmetic made of 32-bit halves). The exchange hash and the key derivation of a login go from 38 s to 4 s.

That leaves 147 s (measured) for the multiplication that cannot be done in advance: **about 2½ minutes** for a login.

## 5. The clients

- **OpenSSH.** `ConnectTimeout` covers the key exchange as well as the TCP connection, but it is not set by default. So `ssh` waits as long as the server takes. Its defaults include `curve25519-sha256` (after the post-quantum hybrids, which it would not get from LinCPC), `ssh-ed25519`, and `aes128-gcm@openssh.com` beside `chacha20-poly1305@openssh.com`.
- **Bitvise SSH Client.** Version 9.65 (July 2026) added "a configurable timeout for the duration of the initial SSH key exchange". The changelog gives neither its default nor its name, so **you have to check it in the client** and set it above 5 minutes if it is lower. Since 9.43 (March 2025) "chacha20-poly1305 is disabled by default" in new installations, because of Terrapin; AES-GCM and AES-CTR stay on. Since 9.67 new profiles prefer the hybrid host key MLDSA44_Ed25519, but existing profiles keep their order; that `ssh-ed25519` is still accepted is to be checked in the client too. **Checked 2026-12-17 with 9.69** (plan item 23): with its defaults it takes curve25519, `ssh-ed25519` and aes128-gcm, strict. Its key-exchange timeout is `-initialKexTimeout` on the command line, 120 s when unattended and none in the window. But a second timer also ends a login on a CPC: **keep-alive** gives up on a server that sends nothing ("FlowSshPacketDecoder: unresponsiveness timeout"), and during the 150 s of the X25519 the CPC can send nothing (strict kex allows no other message). Turn keep-alive off in the CPC's profile (Options), or `-ka=n`. Then the login goes through: in 1984, key exchange 156 s.

## 6. Keys and randomness

- **The host key** (Ed25519) can be made on the PC with `ssh-keygen -t ed25519` and put into `/etc/ssh` with a small converter, or on the CPC from the randomness below. Either way it is saved with the system (`LINCPC.SAV`), readable by root alone, as `/etc/shadow` is.
- **Fresh randomness** is needed for every login: the ephemeral key, and the Ed25519 nonce r prepared in advance. A CPC has no random source. A pool of 32 bytes is stirred with SHA-256 from what cannot be predicted: the R register and the jiffies at each key and each packet from the network, the time a disc or the SD card took. A seed file is saved with the system and replaced after each use, so the pool carries over resets. Whether the M4's ESP8266, which has a hardware random generator, can be asked for numbers would settle the question better (an M4 firmware matter).

## 7. What an sshd would be

- A C++ program in several parts (plan item 17), a service (item 22), one session at a time on a remote terminal, as `telnetd` does it. About 25 to 30K of code: the cryptography of `sdk/crypto` with its assembly parts, the packet layer, the key exchange, password login, one channel with a pty. About 40 pages of private memory, with packets limited to a few K: the server announces a small maximum packet size, which RFC 4254 allows.
- Order of work:
  1. ~~the assembly parts of section 4, each against `tests/crypto.py`~~ (done 2026-12-13);
  2. ~~Ed25519 signing (SHA-512 is there) and arithmetic mod L, checked against `cryptography`~~ (done 2026-12-16: `sdk/crypto/ed25519.h`; RFC 8032's test 2 and a signature with a nonce prepared from 64 given bytes, in `tests/crypto.py`. Measured: the public key 203 s, once; a nonce, r and R = rB, 199 s, prepared while the server is idle; the signature at the login, from the prepared nonce, 6.3 s);
  3. ~~AES-GCM in assembly~~ (done 2026-12-16: `_aes128_blka` and `_ghash_mula` in the C library, with `AES_ASM` in `aes.h`. AES-128: the rounds unrolled, the S-box and the table of x · 2 each in a page of its own, MixColumns as a' = b ⊕ c ⊕ d ⊕ 2(a ⊕ b), so no sum of the column is kept: 10 ms a block instead of 128. GHASH: Shoup's method, a table of the 16 multiples of H made once a key (`ghash_table`, 304 bytes), Z shifted 4 bits along its 16 bytes by RRD: 17 ms instead of 790. A block of 16 bytes encrypted and authenticated: 27 ms, about 590 bytes a second. Then (plan item 92) GHASH by a table of 256 multiples of H, 4.6K a key, `_ghash_mul8a`: 7 ms, so 17 ms a block, about 940 bytes a second);
  4. ~~the protocol, tested against OpenSSH~~ (done 2026-12-16: section 8);
  5. then Bitvise: done 2026-12-17 (keep-alive off; `tests/sshd.py` drives `stermc`).

## 8. sshd

`sdk/sshd`, C++, one source for two machines as HellenDB is: `lcc` makes the LinCPC program (45K in five parts, 90 pages of memory, so a RAM expansion), and `gcc -m32` builds the same source as C for Linux (`make sshd-pc`), where a `long` has 32 bits as on the CPC and the field's 16-bit limbs are `unsigned short` (`x25519.h`'s `limb`). `tests/crypto.py --pc` checks that `sdk/crypto` gives the references' results there too.

- **What it speaks**: curve25519-sha256 (and its @libssh.org name) with `kex-strict-s-v00@openssh.com`, an ssh-ed25519 host key, aes128-gcm@openssh.com both ways (GHASH by the 8-bit table for what the server sends, the 4-bit one for the client's keys: 9K less memory), password login against `/etc/shadow` with login's `$S$` hash (Speck in C++, `auth.cpp`; a locked account has `!` before its hash), one session channel with a terminal: getty on a remote terminal with the uid, which runs `login -f`, as telnetd does. LF goes out as CR LF; the `~` of the Delete key's `ESC [ 3 ~` is dropped (the consoles' Delete is `ESC [ 3`). No public keys of users, no `exec` (`ssh host cmd`), no second key exchange, one client at a time.
- **Ahead of a client**: the host key (`/etc/ssh/hostkey`: the seed and the public key, 0600) is made at the first start; before each client the ephemeral X25519 key and the Ed25519 nonce with its R are prepared (`prepare`). Randomness: a 32-byte pool stirred with SHA-256 from the jiffies, how far a loop gets between interrupts, the uptime and the pid, over `/etc/ssh/random_seed`, which carries it across resets.
- **Measured in 1984** (the 1985 fork at 4MB, real CPC speed): the host key and the first preparation together about 5 minutes (the host key 106 s, the preparation 196 s; 10 minutes and 359 s until plan item 211), then the login: the key exchange 84 s (159 s; X25519 of the client's key, the hash, the signature from the prepared nonce), the password a few seconds, the shell at once. `cat` of 8K: section 9.
- **Tested** (`make test-sshd`, `EMU1984=...` for the CPC): on the PC against OpenSSH 10.2 in seconds (the algorithms, the fingerprint, a login, a wrong password, a locked account, 20000 lines through the window, a client with no cipher in common); in 1984 a login as root, commands and their output, 8K through `cat`, timed, `exit` with status 0, the fingerprint in the log the one `ssh` saw, the key root's alone. 1984 listens on the PC's own loopback, which WSL reaches through a PowerShell relay (the test is its own ssh `ProxyCommand`).

## 9. Faster still (plan item 211, 2026-12-25)

Measured in `tests/crypto.py` (the 576K emulator, at the speed of a 6128) and in 1984 (`make test-sshd EMU1984=...`, which now also times 8K through `cat`). `sshd -d` ends a session with a line of where its time went: sealing the packets, sending them, reading the client, the terminal, naps.

| | before | now |
|---|---|---|
| fe_mul | 68.3 ms | **30.1 ms** |
| fe_mulx: a product with the multiples of the one before | | **24.6 ms** |
| fe_sqr | 40.2 ms | **30.1 ms** |
| fe_mul by a24 | 13.3 ms | 11.3 ms |
| X25519 | 148 s | **82 s** |
| Ed25519: the signature with a prepared nonce | 6.3 s | **0.64 s** |
| Ed25519: the nonce, prepared while idle; the host key, once | 197 s; 202 s | 103 s; 106 s |
| AES-128, a block | 10 ms | **6 ms** |
| GHASH by the 8-bit table | 7 ms | **4 ms** |
| a block of a packet sealed: AES-CTR and GHASH | 21 to 26 ms | **9.2 ms** |
| in 1984: the key exchange | 159 s | **84 s** |
| in 1984: the preparation before a client | 359 s | 194 s |
| in 1984: 8K through `cat` | 14.9 s, 548 bytes a second | 11.5 to 12.6 s in five runs, 650 to 710 |

**A product by multiples.** `fe_mul` no longer multiplies bytes. It makes the multiples v·b for v = 1 to 15 first (33 bytes each, 14 additions, in four pages), and then a·b is the sum of those multiples, one for each nibble of a, put in at its byte: two additions of 33 bytes for each byte of a, the high nibbles first, the sum times 16 (`RLD` along it), then the low nibbles. An addition is `ld a,(de) : adc a,(hl) : ld (hl),a : inc e : inc l`, 8 µs a byte, about the least a Z80 can spend; a sum's top byte needs no carry passed on, since no earlier addition reached it. 14 + 64 additions instead of 1024 byte products: 30 ms instead of 68. A square is the same work as a product now, 30 ms instead of 40 (it was the half of the byte products that a square needs).

**The multiples kept.** In a ladder step `d·a` comes right after `a²`, `c·b` after `b²`, and `z2·e` after `a24·e`: `fe_mulx(r, a)` multiplies by the b of the product before, whose multiples are still there. 3 of a step's 10 products skip their 14 additions: 82 s instead of 86.

**Numbers mod L.** The signature's S = r + k·a mod L was TweetNaCl's way, products and carries in 32-bit longs that lcc makes with library calls: 5 s. Now `fe_mulw` gives the whole 64-byte product of the same routine, and `sc_reduce` folds a number of 512 bits onto its low 256 twice, by 2^256 = −16c (mod L), then once at 2^252 by c, with a multiple of L added first so that nothing goes below 0: three products and a few additions of bytes, 0.13 s (checked against Python for 40,000 numbers before it was written in C++, and in `tests/crypto.py` for 2^512 − 1 and three more).

**AES in one pass a round.** A round now goes a column at a time: the four bytes that ShiftRows brings to it, each with the round key before it and through the S-box into B, C, D, E, then MixColumns from those registers into the next state, which the next round reads (two states, one after the other). The round key after a round is added by the round that follows. 6 ms a block instead of 10.

**GHASH without moving Z.** Shoup's 8-bit way shifts Z by a byte for every byte of x: that was an `LDDR` of 15 bytes. Z now lies in 32 bytes and starts one byte lower instead. 4 ms instead of 7.

**A packet's blocks in the library.** sshd's loops over a packet's blocks were C++: a counter put into the block, AES, 16 bytes XORed, 16 more XORed for GHASH: as long again as the cryptography. `aes128_ctr` and `ghash8_blocks` (`aes.h`) take all of a packet's blocks in the library: 9.2 ms a block instead of 21 to 26.

**A session.** A packet takes up to 512 bytes of the terminal's output (it was 128, all that a pseudo-terminal holds): after each 128, sshd gives way (`msleep(0)`, the kernel's yield) and the writer may fill it again. While output goes out, the client's socket is looked at every fourth packet instead of every time. Measured: 8K through `cat` in 11.5 to 12.6 s instead of 14.9. The test's session (a few commands, then the 8K), as `sshd -d` told it: sealing 7.5 s, the terminal and the writer's turns 3.4 s, sending 0.8 s, reading the client 0.1 s, naps while nothing came 4.1 s. (Giving way instead of a nap right after output was tried too, and was slower.)

**The end of a session.** A client's last close did not always come: in 1984 `ssh` ends its `ProxyCommand` as it leaves, and what it still had to send could go with it, nor did the board then say that the connection had ended. `sshd -1` stayed in the session for minutes. Once sshd has closed the channel itself (the shell has ended), it waits 5 s at most for the client's close; the test now waits for the first sshd to end before Bitvise calls (it ended 2 s after its client).

**What is left.** X25519 is now 98% products, and a product is 70% additions of 33 bytes, at 8 µs a byte; the 14 additions for the multiples are 17% (signed nibbles, −8 to 7, would halve them, at the cost of a recoding and of signs in the sum), the reduction mod p 7% (a table of 38x, 512 bytes, would save about a third of it). The exchange hash, 3.3 s, is the largest thing beside X25519 on a login's path. For the output: the sealing is about two thirds of the time; a pseudo-terminal of more than 128 bytes would let a packet fill without the writer's turns, but that is the kernel's, the base system.

## Sources

- Bitvise SSH Client version history: [9.5x](https://www.bitvise.com/ssh-client-version-history) (9.65: the key exchange timeout; 9.67: host-key preferences) and [9.1x](https://www.bitvise.com/ssh-client-version-history-9-1) (9.43: chacha20-poly1305 off by default).
- OpenSSH: [ConnectTimeout covers the key exchange](https://lists.mindrot.org/pipermail/openssh-commits/2019-September/007345.html) (2019).
- RFC 7748 (X25519), RFC 8731 (curve25519-sha256 in SSH), RFC 8032 (Ed25519), RFC 5647 and OpenSSH's PROTOCOL (AES-GCM, chacha20-poly1305@openssh.com).
