/* A song of LinCPC's Music (.mus, sdk/include/music.h) played in the browser: frame by frame what the
   CPC's player gives to the AY chip, and the chip: three square waves, the noise, sixteen volumes. */
"use strict";

const PER = [1911, 1804, 1703, 1607, 1517, 1432, 1351, 1276, 1204, 1136, 1073, 1012];

/* every frame (a 50th of a second) of the song: for each voice its period (0: no tone), noise, volume */
function songFrames(b, most) {
    const signed = x => x > 127 ? x - 256 : x;
    const tempo = b[4], count = b[5], loop = b[6], pats = 272 + count;
    const v = [0, 1, 2].map(() => ({ note: 0, vol: 0, ins: 0, age: 0 }));
    const out = [];
    let pos = 0, row = 0, tick = 0;
    while (out.length < most) {
        if (!tick)
            for (let ch = 0; ch < 3; ch++) {
                const at = pats + b[272 + pos] * 192 + row * 6 + ch * 2, n = b[at], x = b[at + 1], w = v[ch];
                if (x & 15) w.ins = (x & 15) - 1;
                if (n) { w.note = n === 255 ? 0 : n; w.vol = b[32 + w.ins * 16 + 8]; w.age = 0; }
                if (x >> 4) w.vol = x >> 4;
            }
        out.push(v.map(w => {
            const i = 32 + w.ins * 16 + 8, age = w.age++, attack = b[i + 1], fade = b[i + 2], noise = b[i + 3],
                  hit = b[i + 4], slide = b[i + 5], arp = b[i + 6], etc = b[i + 7];
            let level = w.vol, note = w.note, period = 0;
            if (age < 2 * attack) level = level ? Math.max(1, Math.floor(level * ((age >> 1) + 1) / (attack + 1))) : 0;
            else if (fade) level -= Math.floor((age - 2 * attack) / fade);
            const hiss = (noise & 31) && (!hit || age < hit) ? noise & 31 : 0;
            if ((noise & 128) && !hiss) level = 0;
            if (!note || level <= 0) return [0, 0, 0];
            if (!(noise & 128)) {
                let off = 0;
                const step = etc & 15 || 1, vib = etc >> 4;
                if (arp) note += [0, arp >> 4, arp & 15][Math.floor(age / step) % (arp & 15 ? 3 : 2)];
                else if (vib && !slide) { const m = age % 12; off = vib * (m < 3 ? m : m < 9 ? 6 - m : m - 12); }
                while (note > 96) note -= 12;
                period = (PER[(note - 1) % 12] >> Math.floor((note - 1) / 12)) + off;
                if (slide) period += signed(slide) * age;
                period = Math.max(1, Math.min(4095, period));
            }
            return [period, hiss, level];
        }));
        if (++tick === tempo) {
            tick = 0;
            if (++row === 32) {
                row = 0;
                if (++pos === count) {
                    if (loop >= count) break;
                    pos = loop;
                }
            }
        }
    }
    return out;
}

/* how long: to its end, or once through and once again from where it goes on */
function songLength(b) {
    const turn = b[4] * 32;
    return b[6] >= b[5] ? b[5] * turn : (b[5] + b[5] - b[6]) * turn;
}

function songSamples(frames, rate) {
    const level = [0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15].map(n => n ? Math.pow(2, (n - 15) / 2) : 0);
    const per = rate / 50, out = new Float32Array(Math.ceil(frames.length * per));
    const phase = [0, 0, 0];
    let lfsr = 1, hiss = 1, clock = 0, last = 0, low = 0;
    for (let i = 0; i < out.length; i++) {
        const f = frames[Math.min(frames.length - 1, Math.floor(i / per))];
        const noise = f.reduce((a, x) => x[1] || a, 0);
        if (noise)
            for (clock += 62500 / noise / rate; clock >= 1; clock--) {      /* the AY at 1 MHz: 1 MHz / 16 / period */
                const bit = (lfsr ^ (lfsr >> 3)) & 1;
                lfsr = (lfsr >> 1) | (bit << 16);
                hiss = lfsr & 1;
            }
        let s = 0;
        for (let ch = 0; ch < 3; ch++) {
            const [period, nz, vol] = f[ch];
            if (!vol) continue;
            let on = 1;
            if (period) {
                const step = 62500 / period / rate;
                phase[ch] = (phase[ch] + step) % 1;
                on = step > .5 ? .5 : phase[ch] < .5 ? 1 : 0;               /* (higher than can be played: its mean) */
            }
            if (nz) on *= hiss;
            s += on * level[vol];
        }
        low = .996 * (low + s - last);                                      /* no direct current, as behind a capacitor */
        last = s;
        out[i] = low * .28;
    }
    return out;
}

(function () {
    const box = document.getElementById("player");
    if (!box) return;
    const button = box.querySelector("button"), bar = box.querySelector("progress");
    let context, source, buffer, begun = 0;
    const show = () => {
        if (!source) return;
        bar.value = Math.min(1, (context.currentTime - begun) / buffer.duration);
        requestAnimationFrame(show);
    };
    const stop = () => {
        if (source) { source.onended = null; source.stop(); }
        source = null;
        bar.value = 0;
        button.textContent = button.dataset.play;
    };
    button.addEventListener("click", async () => {
        if (source) return stop();
        button.disabled = true;
        try {
            context = context || new AudioContext();
            await context.resume();
            if (!buffer) {
                const song = new Uint8Array(await (await fetch(box.dataset.song)).arrayBuffer());
                const s = songSamples(songFrames(song, Math.min(songLength(song), 50 * 600)), context.sampleRate);
                buffer = context.createBuffer(1, s.length, context.sampleRate);
                buffer.copyToChannel(s, 0);
            }
            source = context.createBufferSource();
            source.buffer = buffer;
            source.connect(context.destination);
            source.onended = stop;
            source.start();
            begun = context.currentTime;
            button.textContent = button.dataset.stop;
            show();
        } finally {
            button.disabled = false;
        }
    });
})();
