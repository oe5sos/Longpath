// ft8-dekoder.js — FT8/FT4/FT2-Empfang in reinem JavaScript.
//
// Ported from ft8_lib @9fec6ca39886edbf96f4f5e71edc76da5074e871
// (https://github.com/kgoba/ft8_lib) including the Longpath extensions
// vendored in third_party/ft8_lib (FT2, DXpedition 0.1, EU-VHF i3=5),
// plus Longpath's Ft8Decoder.cpp (eineRunde, stoerabstandDb) and
// Ft8Rufzeichen.cpp (callsign hash table). Receive path only.
// The FFT is a float32-faithful port of KISS FFT (BSD-3-Clause,
// (c) 2003-2010 Mark Borgerding).
//
// MIT License
//
// Copyright (c) 2018 Kārlis Goba
//
// Permission is hereby granted, free of charge, to any person obtaining a copy
// of this software and associated documentation files (the "Software"), to deal
// in the Software without restriction, including without limitation the rights
// to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
// copies of the Software, and to permit persons to whom the Software is
// furnished to do so, subject to the following conditions:
//
// The above copyright notice and this permission notice shall be included in all
// copies or substantial portions of the Software.
//
// THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
// IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
// FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
// AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
// LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
// OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
// SOFTWARE.
//
// Rechnet wie das C-Original in float32: jede Operation geht durch
// Math.fround. Keine Abhängigkeiten, keine Node-APIs.

const f = Math.fround;
const F_4_97 = f(4.97);

// ── Parameter wie Ft8Decoder.cpp ───────────────────────────────────
const SAMPLE_RATE = 12000;
const F_MIN = 200;
const F_MAX = 3000;
const TIME_OSR = 2;
const FREQ_OSR = 2;
const MIN_SCORE = 10;
const MAX_CANDIDATES = 140;
const LDPC_ITERATIONS = 25;
const MAX_DECODED = 50;

const PROTO = {
  FT8: { symbolPeriod: f(0.160), slotTime: f(15.0), ft4: false, bezugDb: f(-28.2) },
  FT4: { symbolPeriod: f(0.048), slotTime: f(7.5), ft4: true, bezugDb: f(-24.2) },
  FT2: { symbolPeriod: f(0.024), slotTime: f(3.75), ft4: true, bezugDb: f(-19.7) },
};

// ── Konstanten (ft8/constants.c) ─────────────────────────────────
const FT8_ND = 58, FT8_NN = 79, FT8_LENGTH_SYNC = 7, FT8_NUM_SYNC = 3, FT8_SYNC_OFFSET = 36;
const FT4_ND = 87, FT4_NN = 105, FT4_LENGTH_SYNC = 4, FT4_NUM_SYNC = 4, FT4_SYNC_OFFSET = 33;
const LDPC_N = 174, LDPC_K = 91, LDPC_M = 83;

const kFT8_Costas = [3, 1, 4, 0, 6, 5, 2];
const kFT4_Costas = [[0, 1, 3, 2], [1, 0, 2, 3], [2, 3, 1, 0], [3, 2, 0, 1]];
const kFT8_Gray = [0, 1, 3, 2, 5, 6, 4, 7];
const kFT4_Gray = [0, 1, 3, 2];
const kFT4_XOR = [74, 94, 137, 180, 176, 138, 121, 85, 190, 40];
// LDPC(174,91): Nm[83][7], Mn[174][3], 1-basiert wie im Original
const kNm = Uint8Array.from([
  4, 31, 59, 91, 92, 96, 153, 5, 32, 60, 93, 115, 146, 0, 6, 24, 61, 94, 122, 151, 0, 7, 33, 62, 95,
  96, 143, 0, 8, 25, 63, 83, 93, 96, 148, 6, 32, 64, 97, 126, 138, 0, 5, 34, 65, 78, 98, 107, 154, 9,
  35, 66, 99, 139, 146, 0, 10, 36, 67, 100, 107, 126, 0, 11, 37, 67, 87, 101, 139, 158, 12, 38, 68,
  102, 105, 155, 0, 13, 39, 69, 103, 149, 162, 0, 8, 40, 70, 82, 104, 114, 145, 14, 41, 71, 88, 102,
  123, 156, 15, 42, 59, 106, 123, 159, 0, 1, 33, 72, 106, 107, 157, 0, 16, 43, 73, 108, 141, 160, 0,
  17, 37, 74, 81, 109, 131, 154, 11, 44, 75, 110, 121, 166, 0, 45, 55, 64, 111, 130, 161, 173, 8, 46,
  71, 112, 119, 166, 0, 18, 36, 76, 89, 113, 114, 143, 19, 38, 77, 104, 116, 163, 0, 20, 47, 70, 92,
  138, 165, 0, 2, 48, 74, 113, 128, 160, 0, 21, 45, 78, 83, 117, 121, 151, 22, 47, 58, 118, 127, 164,
  0, 16, 39, 62, 112, 134, 158, 0, 23, 43, 79, 120, 131, 145, 0, 19, 35, 59, 73, 110, 125, 161, 20,
  36, 63, 94, 136, 161, 0, 14, 31, 79, 98, 132, 164, 0, 3, 44, 80, 124, 127, 169, 0, 19, 46, 81, 117,
  135, 167, 0, 7, 49, 58, 90, 100, 105, 168, 12, 50, 61, 118, 119, 144, 0, 13, 51, 64, 114, 118, 157,
  0, 24, 52, 76, 129, 148, 149, 0, 25, 53, 69, 90, 101, 130, 156, 20, 46, 65, 80, 120, 140, 170, 21,
  54, 77, 100, 140, 171, 0, 35, 82, 133, 142, 171, 174, 0, 14, 30, 83, 113, 125, 170, 0, 4, 29, 68,
  120, 134, 173, 0, 1, 4, 52, 57, 86, 136, 152, 26, 51, 56, 91, 122, 137, 168, 52, 84, 110, 115, 145,
  168, 0, 7, 50, 81, 99, 132, 173, 0, 23, 55, 67, 95, 172, 174, 0, 26, 41, 77, 109, 141, 148, 0, 2,
  27, 41, 61, 62, 115, 133, 27, 40, 56, 124, 125, 126, 0, 18, 49, 55, 124, 141, 167, 0, 6, 33, 85,
  108, 116, 156, 0, 28, 48, 70, 85, 105, 129, 158, 9, 54, 63, 131, 147, 155, 0, 22, 53, 68, 109, 121,
  174, 0, 3, 13, 48, 78, 95, 123, 0, 31, 69, 133, 150, 155, 169, 0, 12, 43, 66, 89, 97, 135, 159, 5,
  39, 75, 102, 136, 167, 0, 2, 54, 86, 101, 135, 164, 0, 15, 56, 87, 108, 119, 171, 0, 10, 44, 82, 91,
  111, 144, 149, 23, 34, 71, 94, 127, 153, 0, 11, 49, 88, 92, 142, 157, 0, 29, 34, 87, 97, 147, 162,
  0, 30, 50, 60, 86, 137, 142, 162, 10, 53, 66, 84, 112, 128, 165, 22, 57, 85, 93, 140, 159, 0, 28,
  32, 72, 103, 132, 166, 0, 28, 29, 84, 88, 117, 143, 150, 1, 26, 45, 80, 128, 147, 0, 17, 27, 89,
  103, 116, 153, 0, 51, 57, 98, 163, 165, 172, 0, 21, 37, 73, 138, 152, 169, 0, 16, 47, 76, 130, 137,
  154, 0, 3, 24, 30, 72, 104, 139, 0, 9, 40, 90, 106, 134, 151, 0, 15, 58, 60, 74, 111, 150, 163, 18,
  42, 79, 144, 146, 152, 0, 25, 38, 65, 99, 122, 160, 0, 17, 42, 75, 129, 170, 172, 0
]);
const kMn = Uint8Array.from([
  16, 45, 73, 25, 51, 62, 33, 58, 78, 1, 44, 45, 2, 7, 61, 3, 6, 54, 4, 35, 48, 5, 13, 21, 8, 56, 79,
  9, 64, 69, 10, 19, 66, 11, 36, 60, 12, 37, 58, 14, 32, 43, 15, 63, 80, 17, 28, 77, 18, 74, 83, 22,
  53, 81, 23, 30, 34, 24, 31, 40, 26, 41, 76, 27, 57, 70, 29, 49, 65, 3, 38, 78, 5, 39, 82, 46, 50,
  73, 51, 52, 74, 55, 71, 72, 44, 67, 72, 43, 68, 78, 1, 32, 59, 2, 6, 71, 4, 16, 54, 7, 65, 67, 8,
  30, 42, 9, 22, 31, 10, 18, 76, 11, 23, 82, 12, 28, 61, 13, 52, 79, 14, 50, 51, 15, 81, 83, 17, 29,
  60, 19, 33, 64, 20, 26, 73, 21, 34, 40, 24, 27, 77, 25, 55, 58, 35, 53, 66, 36, 48, 68, 37, 46, 75,
  38, 45, 47, 39, 57, 69, 41, 56, 62, 20, 49, 53, 46, 52, 63, 45, 70, 75, 27, 35, 80, 1, 15, 30, 2,
  68, 80, 3, 36, 51, 4, 28, 51, 5, 31, 56, 6, 20, 37, 7, 40, 82, 8, 60, 69, 9, 10, 49, 11, 44, 57, 12,
  39, 59, 13, 24, 55, 14, 21, 65, 16, 71, 78, 17, 30, 76, 18, 25, 80, 19, 61, 83, 22, 38, 77, 23, 41,
  50, 7, 26, 58, 29, 32, 81, 33, 40, 73, 18, 34, 48, 13, 42, 64, 5, 26, 43, 47, 69, 72, 54, 55, 70,
  45, 62, 68, 10, 63, 67, 14, 66, 72, 22, 60, 74, 35, 39, 79, 1, 46, 64, 1, 24, 66, 2, 5, 70, 3, 31,
  65, 4, 49, 58, 1, 4, 5, 6, 60, 67, 7, 32, 75, 8, 48, 82, 9, 35, 41, 10, 39, 62, 11, 14, 61, 12, 71,
  74, 13, 23, 78, 11, 35, 55, 15, 16, 79, 7, 9, 16, 17, 54, 63, 18, 50, 57, 19, 30, 47, 20, 64, 80,
  21, 28, 69, 22, 25, 43, 13, 22, 37, 2, 47, 51, 23, 54, 74, 26, 34, 72, 27, 36, 37, 21, 36, 63, 29,
  40, 44, 19, 26, 57, 3, 46, 82, 14, 15, 58, 33, 52, 53, 30, 43, 52, 6, 9, 52, 27, 33, 65, 25, 69, 73,
  38, 55, 83, 20, 39, 77, 18, 29, 56, 32, 48, 71, 42, 51, 59, 28, 44, 79, 34, 60, 62, 31, 45, 61, 46,
  68, 77, 6, 24, 76, 8, 10, 78, 40, 41, 70, 17, 50, 53, 42, 66, 68, 4, 22, 72, 36, 64, 81, 13, 29, 47,
  2, 8, 81, 56, 67, 73, 5, 38, 50, 12, 38, 64, 59, 72, 80, 3, 26, 79, 45, 76, 81, 1, 65, 74, 7, 18,
  77, 11, 56, 59, 14, 39, 54, 16, 37, 66, 10, 28, 55, 15, 60, 70, 17, 25, 82, 20, 30, 31, 12, 67, 68,
  23, 75, 80, 27, 32, 62, 24, 69, 75, 19, 21, 71, 34, 53, 61, 35, 46, 47, 33, 59, 76, 40, 43, 83, 41,
  42, 63, 49, 75, 83, 20, 44, 48, 42, 49, 57
]);
const kNumRows = Uint8Array.from([7, 6, 6, 6, 7, 6, 7, 6, 6, 7, 6, 6, 7, 7, 6, 6, 6, 7, 6, 7, 6, 7, 6, 6, 6, 7, 6, 6, 6, 7, 6, 6, 6, 6, 7, 6, 6, 6, 7, 7, 6, 6, 6, 6, 7, 7, 6, 6, 6, 6, 7, 6, 6, 6, 7, 6, 6, 6, 6, 7, 6, 6, 6, 7, 6, 6, 6, 7, 7, 6, 6, 7, 6, 6, 6, 6, 6, 6, 6, 7, 6, 6, 6]);

// ── KISS FFT (float32, gleiche Operationsreihenfolge) ────────────
function kissAlloc(nfft) {
  const twR = new Float32Array(nfft), twI = new Float32Array(nfft);
  const pi = 3.141592653589793;
  for (let i = 0; i < nfft; ++i) {
    const phase = (-2 * pi * i) / nfft;
    twR[i] = Math.cos(phase);
    twI[i] = Math.sin(phase);
  }
  // kf_factor
  const factors = [];
  let n = nfft, p = 4;
  const floorSqrt = Math.floor(Math.sqrt(n));
  do {
    while (n % p) {
      if (p === 4) p = 2; else if (p === 2) p = 3; else p += 2;
      if (p > floorSqrt) p = n;
    }
    n = n / p;
    factors.push(p, n);
  } while (n > 1);
  for (let i = 0; i < factors.length; i += 2) {
    if (factors[i] > 5) throw new Error('FFT-Länge nicht unterstützt');
  }
  return { nfft, twR, twI, factors };
}

function kfBfly2(oR, oI, o, fstride, st, m) {
  const twR = st.twR, twI = st.twI;
  let tw = 0;
  for (let k = 0; k < m; ++k) {
    const a = o + k, b = a + m;
    const tr = f(f(oR[b] * twR[tw]) - f(oI[b] * twI[tw]));
    const ti = f(f(oR[b] * twI[tw]) + f(oI[b] * twR[tw]));
    tw += fstride;
    oR[b] = oR[a] - tr; oI[b] = oI[a] - ti;
    oR[a] = oR[a] + tr; oI[a] = oI[a] + ti;
  }
}

function kfBfly4(oR, oI, o, fstride, st, m) {
  const twR = st.twR, twI = st.twI;
  const m2 = 2 * m, m3 = 3 * m;
  let t1 = 0, t2 = 0, t3 = 0;
  for (let k = 0; k < m; ++k) {
    const a = o + k;
    const s0r = f(f(oR[a + m] * twR[t1]) - f(oI[a + m] * twI[t1]));
    const s0i = f(f(oR[a + m] * twI[t1]) + f(oI[a + m] * twR[t1]));
    const s1r = f(f(oR[a + m2] * twR[t2]) - f(oI[a + m2] * twI[t2]));
    const s1i = f(f(oR[a + m2] * twI[t2]) + f(oI[a + m2] * twR[t2]));
    const s2r = f(f(oR[a + m3] * twR[t3]) - f(oI[a + m3] * twI[t3]));
    const s2i = f(f(oR[a + m3] * twI[t3]) + f(oI[a + m3] * twR[t3]));
    const s5r = f(oR[a] - s1r), s5i = f(oI[a] - s1i);
    let fr = f(oR[a] + s1r), fi = f(oI[a] + s1i);
    const s3r = f(s0r + s2r), s3i = f(s0i + s2i);
    const s4r = f(s0r - s2r), s4i = f(s0i - s2i);
    oR[a + m2] = fr - s3r; oI[a + m2] = fi - s3i;
    t1 += fstride; t2 += fstride * 2; t3 += fstride * 3;
    oR[a] = fr + s3r; oI[a] = fi + s3i;
    oR[a + m] = s5r + s4i; oI[a + m] = s5i - s4r;
    oR[a + m3] = s5r - s4i; oI[a + m3] = s5i + s4r;
  }
}

function kfBfly3(oR, oI, o, fstride, st, m) {
  const twR = st.twR, twI = st.twI;
  const m2 = 2 * m;
  const epi3i = twI[fstride * m];
  let t1 = 0, t2 = 0;
  for (let k = 0; k < m; ++k) {
    const a = o + k;
    const s1r = f(f(oR[a + m] * twR[t1]) - f(oI[a + m] * twI[t1]));
    const s1i = f(f(oR[a + m] * twI[t1]) + f(oI[a + m] * twR[t1]));
    const s2r = f(f(oR[a + m2] * twR[t2]) - f(oI[a + m2] * twI[t2]));
    const s2i = f(f(oR[a + m2] * twI[t2]) + f(oI[a + m2] * twR[t2]));
    const s3r = f(s1r + s2r), s3i = f(s1i + s2i);
    let s0r = f(s1r - s2r), s0i = f(s1i - s2i);
    t1 += fstride; t2 += fstride * 2;
    let mr = f(oR[a] - s3r * 0.5), mi = f(oI[a] - s3i * 0.5);
    s0r = f(s0r * epi3i); s0i = f(s0i * epi3i);
    oR[a] = oR[a] + s3r; oI[a] = oI[a] + s3i;
    oR[a + m2] = mr + s0i; oI[a + m2] = mi - s0r;
    oR[a + m] = mr - s0i; oI[a + m] = mi + s0r;
  }
}

function kfBfly5(oR, oI, o, fstride, st, m) {
  const twR = st.twR, twI = st.twI;
  const yar = twR[fstride * m], yai = twI[fstride * m];
  const ybr = twR[fstride * 2 * m], ybi = twI[fstride * 2 * m];
  for (let u = 0; u < m; ++u) {
    const i0 = o + u, i1 = i0 + m, i2 = i0 + 2 * m, i3 = i0 + 3 * m, i4 = i0 + 4 * m;
    const s0r = oR[i0], s0i = oI[i0];
    const w1 = u * fstride, w2 = 2 * u * fstride, w3 = 3 * u * fstride, w4 = 4 * u * fstride;
    const s1r = f(f(oR[i1] * twR[w1]) - f(oI[i1] * twI[w1])), s1i = f(f(oR[i1] * twI[w1]) + f(oI[i1] * twR[w1]));
    const s2r = f(f(oR[i2] * twR[w2]) - f(oI[i2] * twI[w2])), s2i = f(f(oR[i2] * twI[w2]) + f(oI[i2] * twR[w2]));
    const s3r = f(f(oR[i3] * twR[w3]) - f(oI[i3] * twI[w3])), s3i = f(f(oR[i3] * twI[w3]) + f(oI[i3] * twR[w3]));
    const s4r = f(f(oR[i4] * twR[w4]) - f(oI[i4] * twI[w4])), s4i = f(f(oR[i4] * twI[w4]) + f(oI[i4] * twR[w4]));
    const s7r = f(s1r + s4r), s7i = f(s1i + s4i);
    const s10r = f(s1r - s4r), s10i = f(s1i - s4i);
    const s8r = f(s2r + s3r), s8i = f(s2i + s3i);
    const s9r = f(s2r - s3r), s9i = f(s2i - s3i);
    oR[i0] = s0r + f(s7r + s8r);
    oI[i0] = s0i + f(s7i + s8i);
    const s5r = f(f(s0r + f(s7r * yar)) + f(s8r * ybr));
    const s5i = f(f(s0i + f(s7i * yar)) + f(s8i * ybr));
    const s6r = f(f(s10i * yai) + f(s9i * ybi));
    const s6i = f(-f(s10r * yai) - f(s9r * ybi));
    oR[i1] = s5r - s6r; oI[i1] = s5i - s6i;
    oR[i4] = s5r + s6r; oI[i4] = s5i + s6i;
    const s11r = f(f(s0r + f(s7r * ybr)) + f(s8r * yar));
    const s11i = f(f(s0i + f(s7i * ybr)) + f(s8i * yar));
    const s12r = f(-f(s10i * ybi) + f(s9i * yai));
    const s12i = f(f(s10r * ybi) - f(s9r * yai));
    oR[i2] = s11r + s12r; oI[i2] = s11i + s12i;
    oR[i3] = s11r - s12r; oI[i3] = s11i - s12i;
  }
}

// kf_work mit in_stride 1; Eingang als getrennte Real-/Imaginärfelder
function kfWork(oR, oI, o, inR, inI, fi, fstride, fac, st) {
  const p = st.factors[fac], m = st.factors[fac + 1];
  const end = o + p * m;
  if (m === 1) {
    for (let x = o; x < end; ++x) { oR[x] = inR[fi]; oI[x] = inI[fi]; fi += fstride; }
  } else {
    for (let x = o; x < end; x += m) {
      kfWork(oR, oI, x, inR, inI, fi, fstride * p, fac + 2, st);
      fi += fstride;
    }
  }
  switch (p) {
    case 2: kfBfly2(oR, oI, o, fstride, st, m); break;
    case 3: kfBfly3(oR, oI, o, fstride, st, m); break;
    case 4: kfBfly4(oR, oI, o, fstride, st, m); break;
    case 5: kfBfly5(oR, oI, o, fstride, st, m); break;
  }
}

function kissFftrAlloc(nfft) {
  const ncfft = nfft >> 1;
  const sub = kissAlloc(ncfft);
  const stR = new Float32Array(ncfft / 2), stI = new Float32Array(ncfft / 2);
  for (let i = 0; i < ncfft / 2; ++i) {
    const phase = -3.14159265358979323846264338327 * ((i + 1) / ncfft + 0.5);
    stR[i] = Math.cos(phase);
    stI[i] = Math.sin(phase);
  }
  return {
    ncfft, sub, stR, stI,
    inR: new Float32Array(ncfft), inI: new Float32Array(ncfft),
    tR: new Float32Array(ncfft), tI: new Float32Array(ncfft),
  };
}

// kiss_fftr: timedata (Float32Array nfft) -> outR/outI (ncfft+1)
function kissFftr(st, timedata, outR, outI) {
  const n = st.ncfft, inR = st.inR, inI = st.inI, tR = st.tR, tI = st.tI;
  for (let k = 0; k < n; ++k) { inR[k] = timedata[2 * k]; inI[k] = timedata[2 * k + 1]; }
  kfWork(tR, tI, 0, inR, inI, 0, 1, 0, st.sub);
  const dr = tR[0], di = tI[0];
  outR[0] = dr + di; outR[n] = dr - di;
  outI[0] = 0; outI[n] = 0;
  for (let k = 1; k <= n / 2; ++k) {
    const pkr = tR[k], pki = tI[k];
    const pnkr = tR[n - k], pnki = -tI[n - k];
    const f1r = f(pkr + pnkr), f1i = f(pki + pnki);
    const f2r = f(pkr - pnkr), f2i = f(pki - pnki);
    const wr = st.stR[k - 1], wi = st.stI[k - 1];
    const twr = f(f(f2r * wr) - f(f2i * wi));
    const twi = f(f(f2r * wi) + f(f2i * wr));
    outR[k] = f(f1r + twr) * 0.5;
    outI[k] = f(f1i + twi) * 0.5;
    outR[n - k] = f(f1r - twr) * 0.5;
    outI[n - k] = f(twi - f1i) * 0.5;
  }
}

// ── Monitor (common/monitor.c) ──────────────────────────────────
function monitorInit(proto) {
  const sp = proto.symbolPeriod;
  const blockSize = Math.trunc(f(SAMPLE_RATE * sp));
  const subblockSize = Math.trunc(blockSize / TIME_OSR);
  const nfft = blockSize * FREQ_OSR;
  const fftNorm = f(2 / nfft);
  const window = new Float32Array(nfft);
  const PIf = f(Math.PI);
  for (let i = 0; i < nfft; ++i) {
    const x = f(Math.sin(f(f(PIf * i) / nfft)));
    window[i] = f(fftNorm * f(x * x));
  }
  const maxBlocks = Math.trunc(f(proto.slotTime / sp));
  const minBin = Math.trunc(f(F_MIN * sp));
  const maxBin = Math.trunc(f(F_MAX * sp)) + 1;
  const numBins = maxBin - minBin;
  const blockStride = TIME_OSR * FREQ_OSR * numBins;
  return {
    symbolPeriod: sp, minBin, maxBin, blockSize, subblockSize, nfft, window,
    lastFrame: new Float32Array(nfft),
    timedata: new Float32Array(nfft),
    fR: new Float32Array(nfft / 2 + 1), fI: new Float32Array(nfft / 2 + 1),
    fft: kissFftrAlloc(nfft),
    wf: {
      maxBlocks, numBlocks: 0, numBins, timeOsr: TIME_OSR, freqOsr: FREQ_OSR,
      blockStride, mag: new Uint8Array(maxBlocks * blockStride), ft4: proto.ft4,
    },
  };
}

const EPS12 = f(1e-12);

function monitorProcess(me, samples, pos0) {
  const wf = me.wf;
  if (wf.numBlocks >= wf.maxBlocks) return;
  let offset = wf.numBlocks * wf.blockStride;
  let framePos = pos0;
  const nfft = me.nfft, sub = me.subblockSize, lf = me.lastFrame, td = me.timedata;
  const fR = me.fR, fI = me.fI, mag = wf.mag;
  for (let ts = 0; ts < wf.timeOsr; ++ts) {
    lf.copyWithin(0, sub, nfft);
    for (let p = nfft - sub; p < nfft; ++p) lf[p] = samples[framePos++];
    for (let p = 0; p < nfft; ++p) td[p] = me.window[p] * lf[p];
    kissFftr(me.fft, td, fR, fI);
    for (let fs = 0; fs < wf.freqOsr; ++fs) {
      for (let bin = me.minBin; bin < me.maxBin; ++bin) {
        const s = bin * wf.freqOsr + fs;
        const mag2 = f(f(fI[s] * fI[s]) + f(fR[s] * fR[s]));
        const db = f(10 * f(Math.log10(f(EPS12 + mag2))));
        const scaled = Math.trunc(f(f(2 * db) + 240));
        mag[offset++] = scaled < 0 ? 0 : scaled > 255 ? 255 : scaled;
      }
    }
  }
  ++wf.numBlocks;
}

// ── Kandidatensuche (ft8/decode.c) ───────────────────────────────
function candBase(wf, c) {
  return (((c.timeOffset * wf.timeOsr + c.timeSub) * wf.freqOsr + c.freqSub) * wf.numBins) + c.freqOffset;
}

function ft8SyncScore(wf, c) {
  let score = 0, num = 0;
  const mag = wf.mag, base = candBase(wf, c), bs = wf.blockStride;
  for (let m = 0; m < FT8_NUM_SYNC; ++m) {
    for (let k = 0; k < FT8_LENGTH_SYNC; ++k) {
      const block = FT8_SYNC_OFFSET * m + k;
      const abs = c.timeOffset + block;
      if (abs < 0) continue;
      if (abs >= wf.numBlocks) break;
      const p8 = base + block * bs;
      const sm = kFT8_Costas[k];
      const v = mag[p8 + sm];
      if (sm > 0) { score += v - mag[p8 + sm - 1]; ++num; }
      if (sm < 7) { score += v - mag[p8 + sm + 1]; ++num; }
      if (k > 0 && abs > 0) { score += v - mag[p8 + sm - bs]; ++num; }
      if (k + 1 < FT8_LENGTH_SYNC && abs + 1 < wf.numBlocks) { score += v - mag[p8 + sm + bs]; ++num; }
    }
  }
  if (num > 0) score = Math.trunc(score / num);
  return score;
}

function ft4SyncScore(wf, c) {
  let score = 0, num = 0;
  const mag = wf.mag, base = candBase(wf, c), bs = wf.blockStride;
  for (let m = 0; m < FT4_NUM_SYNC; ++m) {
    for (let k = 0; k < FT4_LENGTH_SYNC; ++k) {
      const block = 1 + FT4_SYNC_OFFSET * m + k;
      const abs = c.timeOffset + block;
      if (abs < 0) continue;
      if (abs >= wf.numBlocks) break;
      const p4 = base + block * bs;
      const sm = kFT4_Costas[m][k];
      const v = mag[p4 + sm];
      if (sm > 0) { score += v - mag[p4 + sm - 1]; ++num; }
      if (sm < 3) { score += v - mag[p4 + sm + 1]; ++num; }
      if (k > 0 && abs > 0) { score += v - mag[p4 + sm - bs]; ++num; }
      if (k + 1 < FT4_LENGTH_SYNC && abs + 1 < wf.numBlocks) { score += v - mag[p4 + sm + bs]; ++num; }
    }
  }
  if (num > 0) score = Math.trunc(score / num);
  return score;
}

function heapifyDown(heap, size) {
  let cur = 0;
  for (;;) {
    const l = 2 * cur + 1, r = l + 1;
    let s = cur;
    if (l < size && heap[l].score < heap[s].score) s = l;
    if (r < size && heap[r].score < heap[s].score) s = r;
    if (s === cur) break;
    const t = heap[s]; heap[s] = heap[cur]; heap[cur] = t;
    cur = s;
  }
}

function heapifyUp(heap, size) {
  let cur = size - 1;
  while (cur > 0) {
    const parent = (cur - 1) >> 1;
    if (!(heap[cur].score < heap[parent].score)) break;
    const t = heap[parent]; heap[parent] = heap[cur]; heap[cur] = t;
    cur = parent;
  }
}

function findCandidates(wf, maxCand, minScore) {
  const sync = wf.ft4 ? ft4SyncScore : ft8SyncScore;
  const numTones = wf.ft4 ? 4 : 8;
  const heap = [];
  let size = 0;
  const c = { score: 0, timeOffset: 0, freqOffset: 0, timeSub: 0, freqSub: 0 };
  for (c.timeSub = 0; c.timeSub < wf.timeOsr; ++c.timeSub) {
    for (c.freqSub = 0; c.freqSub < wf.freqOsr; ++c.freqSub) {
      for (c.timeOffset = -10; c.timeOffset < 20; ++c.timeOffset) {
        for (c.freqOffset = 0; c.freqOffset + numTones - 1 < wf.numBins; ++c.freqOffset) {
          c.score = sync(wf, c);
          if (c.score < minScore) continue;
          if (size === maxCand && c.score > heap[0].score) {
            --size;
            heap[0] = heap[size];
            heapifyDown(heap, size);
          }
          if (size < maxCand) {
            heap[size] = { ...c };
            ++size;
            heapifyUp(heap, size);
          }
        }
      }
    }
  }
  let unsorted = size;
  while (unsorted > 1) {
    const t = heap[unsorted - 1]; heap[unsorted - 1] = heap[0]; heap[0] = t;
    unsorted--;
    heapifyDown(heap, unsorted);
  }
  heap.length = size;
  return heap;
}

// ── Likelihoods und LDPC ───────────────────────────────────────────
const magDb = (x) => x * 0.5 - 120; // exakt in float32
const max2 = (a, b) => (a >= b ? a : b);
const max4 = (a, b, c, d) => max2(max2(a, b), max2(c, d));

function ft8ExtractLikelihood(wf, c, log174) {
  const base = candBase(wf, c), mag = wf.mag, s2 = new Float64Array(8);
  for (let k = 0; k < FT8_ND; ++k) {
    const sym = k + (k < 29 ? 7 : 14);
    const bit = 3 * k;
    const block = c.timeOffset + sym;
    if (block < 0 || block >= wf.numBlocks) {
      log174[bit] = 0; log174[bit + 1] = 0; log174[bit + 2] = 0;
    } else {
      const p = base + sym * wf.blockStride;
      for (let j = 0; j < 8; ++j) s2[j] = magDb(mag[p + kFT8_Gray[j]]);
      log174[bit] = max4(s2[4], s2[5], s2[6], s2[7]) - max4(s2[0], s2[1], s2[2], s2[3]);
      log174[bit + 1] = max4(s2[2], s2[3], s2[6], s2[7]) - max4(s2[0], s2[1], s2[4], s2[5]);
      log174[bit + 2] = max4(s2[1], s2[3], s2[5], s2[7]) - max4(s2[0], s2[2], s2[4], s2[6]);
    }
  }
}

function ft4ExtractLikelihood(wf, c, log174) {
  const base = candBase(wf, c), mag = wf.mag, s2 = new Float64Array(4);
  for (let k = 0; k < FT4_ND; ++k) {
    const sym = k + (k < 29 ? 5 : k < 58 ? 9 : 13);
    const bit = 2 * k;
    const block = c.timeOffset + sym;
    if (block < 0 || block >= wf.numBlocks) {
      log174[bit] = 0; log174[bit + 1] = 0;
    } else {
      const p = base + sym * wf.blockStride;
      for (let j = 0; j < 4; ++j) s2[j] = magDb(mag[p + kFT4_Gray[j]]);
      log174[bit] = max2(s2[2], s2[3]) - max2(s2[0], s2[1]);
      log174[bit + 1] = max2(s2[1], s2[3]) - max2(s2[0], s2[2]);
    }
  }
}

function normalizeLogl(log174) {
  let sum = 0, sum2 = 0;
  for (let i = 0; i < LDPC_N; ++i) {
    sum = f(sum + log174[i]);
    sum2 = f(sum2 + f(log174[i] * log174[i]));
  }
  const invN = f(1 / LDPC_N);
  const variance = f(f(sum2 - f(f(sum * sum) * invN)) * invN);
  const norm = f(Math.sqrt(f(24 / variance)));
  for (let i = 0; i < LDPC_N; ++i) log174[i] = log174[i] * norm;
}

function fastTanh(x) {
  if (x < -F_4_97) return -1;
  if (x > F_4_97) return 1;
  const x2 = f(x * x);
  const a = f(x * f(945 + f(x2 * f(105 + x2))));
  const b = f(945 + f(x2 * f(420 + f(x2 * 15))));
  return f(a / b);
}

function fastAtanh(x) {
  const x2 = f(x * x);
  const a = f(x * f(945 + f(x2 * f(-735 + f(x2 * 64)))));
  const b = f(945 + f(x2 * f(-1050 + f(x2 * 225))));
  return f(a / b);
}

function ldpcCheck(cw) {
  let errors = 0;
  for (let m = 0; m < LDPC_M; ++m) {
    let x = 0;
    for (let i = 0; i < kNumRows[m]; ++i) x ^= cw[kNm[m * 7 + i] - 1];
    if (x !== 0) ++errors;
  }
  return errors;
}


const tov = new Float32Array(LDPC_N * 3);
const toc = new Float32Array(LDPC_M * 7);

// bp_decode ohne a-priori-Maske; gibt die Fehlerzahl zurück
function bpDecode(cw, maxIters, plain) {
  let minErrors = LDPC_M;
  tov.fill(0);
  for (let iter = 0; iter < maxIters; ++iter) {
    let plainSum = 0;
    for (let n = 0; n < LDPC_N; ++n) {
      const s = f(f(f(cw[n] + tov[3 * n]) + tov[3 * n + 1]) + tov[3 * n + 2]);
      plain[n] = s > 0 ? 1 : 0;
      plainSum += plain[n];
    }
    if (plainSum === 0) break;
    const errors = ldpcCheck(plain);
    if (errors < minErrors) {
      minErrors = errors;
      if (errors === 0) break;
    }
    for (let m = 0; m < LDPC_M; ++m) {
      for (let ni = 0; ni < kNumRows[m]; ++ni) {
        const n = kNm[m * 7 + ni] - 1;
        let t = cw[n];
        for (let mi = 0; mi < 3; ++mi) {
          if (kMn[n * 3 + mi] - 1 !== m) t = f(t + tov[n * 3 + mi]);
        }
        toc[m * 7 + ni] = fastTanh(f(-t / 2));
      }
    }
    for (let n = 0; n < LDPC_N; ++n) {
      for (let mi = 0; mi < 3; ++mi) {
        const m = kMn[n * 3 + mi] - 1;
        let t = 1;
        for (let ni = 0; ni < kNumRows[m]; ++ni) {
          if (kNm[m * 7 + ni] - 1 !== n) t = f(t * toc[m * 7 + ni]);
        }
        tov[n * 3 + mi] = f(-2 * fastAtanh(t));
      }
    }
  }
  return minErrors;
}

function computeCrc(msg, numBits) {
  let rem = 0, idx = 0;
  for (let b = 0; b < numBits; ++b) {
    if (b % 8 === 0) { rem = (rem ^ (msg[idx] << 6)) & 0xffff; ++idx; }
    rem = rem & 0x2000 ? ((rem << 1) ^ 0x2757) & 0xffff : (rem << 1) & 0xffff;
  }
  return rem & 0x3fff;
}

const log174 = new Float32Array(LDPC_N);
const plain174 = new Uint8Array(LDPC_N);

// ftx_decode_candidate: liefert { payload, hash } oder null
function decodeCandidate(wf, c) {
  if (wf.ft4) ft4ExtractLikelihood(wf, c, log174);
  else ft8ExtractLikelihood(wf, c, log174);
  normalizeLogl(log174);
  if (bpDecode(log174, LDPC_ITERATIONS, plain174) > 0) return null;
  const a91 = new Uint8Array(12);
  for (let i = 0; i < LDPC_K; ++i) if (plain174[i]) a91[i >> 3] |= 0x80 >> (i & 7);
  const crcExtracted = ((a91[9] & 7) << 11) | (a91[10] << 3) | (a91[11] >> 5);
  a91[9] &= 0xf8;
  a91[10] = 0;
  const crc = computeCrc(a91, 96 - 14);
  if (crcExtracted !== crc) return null;
  const payload = new Uint8Array(10);
  for (let i = 0; i < 10; ++i) payload[i] = wf.ft4 ? a91[i] ^ kFT4_XOR[i] : a91[i];
  return { payload, hash: crc };
}

// ── Rufzeichen-Hashtabelle (wie Ft8Rufzeichen.cpp) ─────────────────
// Wie im Original ohne Verfall: ein Rufzeichen bleibt gemerkt.
const hashN22 = new Map(), hashN12 = new Map(), hashN10 = new Map();

function saveHash(callsign, n22) {
  const ruf = callsign.trim().toUpperCase();
  if (!ruf || ruf.includes('<') || ruf === '...') return;
  hashN22.set(n22, ruf);
  hashN12.set(n22 >>> 10, ruf);
  hashN10.set(n22 >>> 12, ruf);
}

function lookupHash(bits, hash) {
  const m = bits === 22 ? hashN22 : bits === 12 ? hashN12 : hashN10;
  const v = m.get(hash);
  return v ? v.slice(0, 11) : null;
}

/** Vergisst alle gemerkten Rufzeichen. */
export function clearCallsignHashes() {
  hashN22.clear(); hashN12.clear(); hashN10.clear();
}

// ── Nachricht entpacken (ft8/message.c, ft8/text.c) ────────────────
const NTOKENS = 2063592, MAX22 = 4194304, MAXGRID4 = 32400;
const T_FULL = 0, T_ANS_SLASH = 1, T_ANS = 2, T_LS = 3, T_AN = 4, T_NUM = 5;

function charn(c, table) {
  if (table !== T_AN && table !== T_NUM) {
    if (c === 0) return ' ';
    c -= 1;
  }
  if (table !== T_LS) {
    if (c < 10) return String.fromCharCode(48 + c);
    c -= 10;
  }
  if (table !== T_NUM) {
    if (c < 26) return String.fromCharCode(65 + c);
    c -= 26;
  }
  if (table === T_FULL) { if (c < 5) return '+-./?'[c]; }
  else if (table === T_ANS_SLASH) { if (c === 0) return '/'; }
  return '_';
}

function ncharSlash(ch) { // nchar(c, FT8_CHAR_TABLE_ALPHANUM_SPACE_SLASH)
  if (ch === ' ') return 0;
  if (ch >= '0' && ch <= '9') return 1 + ch.charCodeAt(0) - 48;
  if (ch >= 'A' && ch <= 'Z') return 11 + ch.charCodeAt(0) - 65;
  if (ch === '/') return 37;
  return -1;
}

const trimSpaces = (s) => s.replace(/^ +/, '').replace(/ +$/, '');
const isLetter = (ch) => (ch >= 'A' && ch <= 'Z') || (ch >= 'a' && ch <= 'z');

function intToDd(value, width, fullSign) {
  let s = '';
  if (value < 0) { s = '-'; value = -value; } else if (fullSign) s = '+';
  let div = 1;
  for (let i = 0; i < width - 1; ++i) div *= 10;
  while (div >= 1) {
    const d = Math.trunc(value / div);
    s += String.fromCharCode(48 + d);
    value -= d * div;
    div = Math.trunc(div / 10);
  }
  return s;
}

function saveCallsign(callsign) {
  let n58 = 0n, i = 0;
  while (i < callsign.length && i < 11) {
    const j = ncharSlash(callsign[i]);
    if (j < 0) return false;
    n58 = 38n * n58 + BigInt(j);
    i++;
  }
  while (i < 11) { n58 = 38n * n58; i++; }
  const prod = (47055833459n * n58) & 0xffffffffffffffffn;
  const n22 = Number((prod >> 42n) & 0x3fffffn);
  saveHash(callsign, n22);
  return true;
}

function lookupCallsign(bits, hash) {
  const c = lookupHash(bits, hash);
  return c === null ? '<...>' : '<' + c + '>';
}

// unpack28: { rc, text }
function unpack28(n28, ip, i3) {
  if (n28 < NTOKENS) {
    if (n28 <= 2) return { rc: 0, text: n28 === 0 ? 'DE' : n28 === 1 ? 'QRZ' : 'CQ' };
    if (n28 <= 1002) return { rc: 0, text: 'CQ ' + intToDd(n28 - 3, 3, false) };
    if (n28 <= 532443) {
      let n = n28 - 1003;
      const a = new Array(4);
      for (let i = 3; ; --i) {
        a[i] = charn(n % 27, T_LS);
        if (i === 0) break;
        n = Math.trunc(n / 27);
      }
      return { rc: 0, text: 'CQ ' + a.join('').replace(/^ +/, '') };
    }
    return { rc: -1, text: '' };
  }
  n28 -= NTOKENS;
  if (n28 < MAX22) return { rc: 0, text: lookupCallsign(22, n28) };
  let n = n28 - MAX22;
  const c = new Array(6);
  c[5] = charn(n % 27, T_LS); n = Math.trunc(n / 27);
  c[4] = charn(n % 27, T_LS); n = Math.trunc(n / 27);
  c[3] = charn(n % 27, T_LS); n = Math.trunc(n / 27);
  c[2] = charn(n % 10, T_NUM); n = Math.trunc(n / 10);
  c[1] = charn(n % 36, T_AN); n = Math.trunc(n / 36);
  c[0] = charn(n % 37, T_ANS);
  const call = c.join('');
  let result;
  if (call.startsWith('3D0') && call[3] !== ' ') result = '3DA0' + trimSpaces(call.slice(3));
  else if (call[0] === 'Q' && isLetter(call[1])) result = '3X' + trimSpaces(call.slice(1));
  else result = trimSpaces(call);
  if (result.length < 3) return { rc: -1, text: result };
  if (ip !== 0) {
    if (i3 === 1) result += '/R';
    else if (i3 === 2) result += '/P';
    else return { rc: -2, text: result };
  }
  saveCallsign(result);
  return { rc: 0, text: result };
}

function unpack58(n58) {
  const c = new Array(11);
  for (let i = 10; ; --i) {
    c[i] = charn(Number(n58 % 38n), T_ANS_SLASH);
    if (i === 0) break;
    n58 /= 38n;
  }
  const call = trimSpaces(c.join(''));
  if (call.length >= 3) saveCallsign(call);
  return call;
}

function unpackGrid(igrid4, ir) {
  if (igrid4 <= MAXGRID4) {
    let n = igrid4;
    const d3 = String.fromCharCode(48 + (n % 10)); n = Math.trunc(n / 10);
    const d2 = String.fromCharCode(48 + (n % 10)); n = Math.trunc(n / 10);
    const d1 = String.fromCharCode(65 + (n % 18)); n = Math.trunc(n / 18);
    const d0 = String.fromCharCode(65 + (n % 18));
    return (ir > 0 ? 'R ' : '') + d0 + d1 + d2 + d3;
  }
  const irpt = igrid4 - MAXGRID4;
  switch (irpt) {
    case 1: return '';
    case 2: return 'RRR';
    case 3: return 'RR73';
    case 4: return '73';
    default: return (ir > 0 ? 'R' : '') + intToDd(irpt - 35, 2, true);
  }
}

function decodeStd(p) {
  const n29a = ((p[0] << 21) | (p[1] << 13) | (p[2] << 5) | (p[3] >> 3)) >>> 0;
  const n29b = (((p[3] & 7) << 26) | (p[4] << 18) | (p[5] << 10) | (p[6] << 2) | (p[7] >> 6)) >>> 0;
  const ir = (p[7] & 0x20) >> 5;
  const igrid4 = (((p[7] & 0x1f) << 10) | (p[8] << 2) | (p[9] >> 6)) & 0xffff;
  const i3 = (p[9] >> 3) & 7;
  const a = unpack28(n29a >>> 1, n29a & 1, i3);
  if (a.rc < 0) return null;
  const b = unpack28(n29b >>> 1, n29b & 1, i3);
  if (b.rc < 0) return null;
  return [a.text, b.text, unpackGrid(igrid4, ir)];
}

function decodeNonstd(p) {
  const n12 = (p[0] << 4) | (p[1] >> 4);
  let n58 = BigInt(p[1] & 0x0f) << 54n;
  n58 |= BigInt(p[2]) << 46n; n58 |= BigInt(p[3]) << 38n; n58 |= BigInt(p[4]) << 30n;
  n58 |= BigInt(p[5]) << 22n; n58 |= BigInt(p[6]) << 14n; n58 |= BigInt(p[7]) << 6n;
  n58 |= BigInt(p[8] >> 2);
  const iflip = (p[8] >> 1) & 1;
  const nrpt = ((p[8] & 1) << 1) | (p[9] >> 7);
  const icq = (p[9] >> 6) & 1;
  const decoded = unpack58(n58);
  const call3 = lookupCallsign(12, n12);
  const c1 = iflip ? decoded : call3;
  const c2 = iflip ? call3 : decoded;
  if (icq === 0) {
    const extra = nrpt === 1 ? 'RRR' : nrpt === 2 ? 'RR73' : nrpt === 3 ? '73' : '';
    return [c1, c2, extra];
  }
  return ['CQ', c2, ''];
}

function telemetryBytes(p) {
  const b = new Uint8Array(9);
  let carry = 0;
  for (let i = 0; i < 9; ++i) {
    b[i] = (carry << 7) | (p[i] >> 1);
    carry = p[i] & 1;
  }
  return b;
}

function decodeFree(p) {
  const b71 = telemetryBytes(p);
  const c = new Array(13);
  for (let idx = 12; idx >= 0; --idx) {
    let rem = 0;
    for (let i = 0; i < 9; ++i) {
      rem = ((rem << 8) | b71[i]) & 0xffff;
      b71[i] = Math.trunc(rem / 42);
      rem = rem % 42;
    }
    c[idx] = charn(rem, T_FULL);
  }
  return trimSpaces(c.join(''));
}

function decodeTelemetryHex(p) {
  const b = telemetryBytes(p);
  let s = '';
  for (let i = 0; i < 9; ++i) s += b[i].toString(16).toUpperCase().padStart(2, '0');
  return s;
}

function toGrid6(n) {
  const j1 = Math.trunc(n / (18 * 10 * 10 * 24 * 24)); if (j1 > 17) return null;
  n -= j1 * (18 * 10 * 10 * 24 * 24);
  const j2 = Math.trunc(n / (10 * 10 * 24 * 24)); if (j2 > 17) return null;
  n -= j2 * (10 * 10 * 24 * 24);
  const j3 = Math.trunc(n / (10 * 24 * 24)); if (j3 > 9) return null;
  n -= j3 * (10 * 24 * 24);
  const j4 = Math.trunc(n / (24 * 24)); if (j4 > 9) return null;
  n -= j4 * (24 * 24);
  const j5 = Math.trunc(n / 24); if (j5 > 23) return null;
  const j6 = n - j5 * 24; if (j6 > 23) return null;
  const A = (k) => String.fromCharCode(65 + k), D = (k) => String.fromCharCode(48 + k);
  return A(j1) + A(j2) + D(j3) + D(j4) + A(j5) + A(j6);
}

function decodeEuVhf(p) {
  const n12 = (p[0] << 4) | (p[1] >> 4);
  const n22 = ((p[1] & 0x0f) << 18) | (p[2] << 10) | (p[3] << 2) | (p[4] >> 6);
  const ir = (p[4] >> 5) & 1;
  const irpt = (p[4] >> 2) & 7;
  const iserial = (((p[4] & 3) << 9) | (p[5] << 1) | (p[6] >> 7)) & 0xffff;
  const igrid6 = ((p[6] & 0x7f) << 18) | (p[7] << 10) | (p[8] << 2) | (p[9] >> 6);
  const grid6 = toGrid6(igrid6);
  if (grid6 === null) return null;
  const c1 = lookupCallsign(12, n12);
  const c2 = lookupCallsign(22, n22);
  const nrs = 52 + irpt;
  const d = (x) => String.fromCharCode(48 + x);
  return c1 + ' ' + c2 + (ir ? ' R ' : ' ') + d(Math.trunc(nrs / 10) % 10) + d(nrs % 10) +
    d(Math.trunc(iserial / 1000) % 10) + d(Math.trunc(iserial / 100) % 10) +
    d(Math.trunc(iserial / 10) % 10) + d(iserial % 10) + ' ' + grid6;
}

function decodeDxpedition(p) {
  const n28a = ((p[0] << 20) | (p[1] << 12) | (p[2] << 4) | (p[3] >> 4)) >>> 0;
  const n28b = (((p[3] & 0x0f) << 24) | (p[4] << 16) | (p[5] << 8) | p[6]) >>> 0;
  const n10 = (p[7] << 2) | (p[8] >> 6);
  const n5 = (p[8] >> 1) & 0x1f;
  const a = unpack28(n28a, 0, 0);
  if (a.rc < 0) return null;
  const b = unpack28(n28b, 0, 0);
  if (b.rc < 0) return null;
  const c3 = lookupCallsign(10, n10);
  let irpt = 2 * n5 - 30;
  let r;
  if (irpt >= 0) r = '+'; else { r = '-'; irpt = -irpt; }
  r += String.fromCharCode(48 + (Math.trunc(irpt / 10) % 10)) + String.fromCharCode(48 + (irpt % 10));
  return a.text + ' RR73; ' + b.text + ' ' + c3 + ' ' + r;
}

// ftx_message_decode: Text oder null (rc != OK)
function messageDecode(p) {
  const i3 = (p[9] >> 3) & 7;
  let fields;
  if (i3 === 0) {
    const n3 = ((p[8] << 2) & 4) | ((p[9] >> 6) & 3);
    if (n3 === 0) return decodeFree(p);
    if (n3 === 1) return decodeDxpedition(p);
    if (n3 === 5) return decodeTelemetryHex(p);
    return null; // 0.2, 0.3/0.4, 0.6, 0.7: nicht behandelt
  } else if (i3 === 1 || i3 === 2) {
    fields = decodeStd(p);
  } else if (i3 === 4) {
    fields = decodeNonstd(p);
  } else if (i3 === 5) {
    return decodeEuVhf(p);
  } else {
    return null;
  }
  if (fields === null) return null;
  return fields[0] + ' ' + fields[1] + (fields[2] !== '' ? ' ' + fields[2] : '');
}

// ── Störabstand (Ft8Decoder.cpp stoerabstandDb) ────────────────────
const SNR_UNTERGRENZE = -30;

function stoerabstandDb(wf, c, proto) {
  const toene = proto.ft4 ? 4 : 8;
  const symbole = proto.ft4 ? FT4_NN : FT8_NN;
  const seite = c.timeSub * (wf.freqOsr * wf.numBins) + c.freqSub * wf.numBins;
  const leistung = (block, bin) =>
    Math.pow(10, f(wf.mag[block * wf.blockStride + seite + bin] * 0.5 - 120) / 10);
  const SCHUTZ = 2, BREITE = 12;
  const rausch = [];
  let summeSpitze = 0, bloecke = 0;
  for (let k = 0; k < symbole; ++k) {
    const block = c.timeOffset + k;
    if (block < 0 || block >= wf.numBlocks) continue;
    let spitze = -1, gut = true;
    for (let t = 0; t < toene; ++t) {
      const bin = c.freqOffset + t;
      if (bin < 0 || bin >= wf.numBins) { gut = false; break; }
      const p = leistung(block, bin);
      if (p > spitze) spitze = p;
    }
    if (!gut) continue;
    for (let i = 0; i < BREITE; ++i) {
      const links = c.freqOffset - SCHUTZ - 1 - i;
      const rechts = c.freqOffset + toene - 1 + SCHUTZ + 1 + i;
      if (links >= 0) rausch.push(leistung(block, links));
      if (rechts < wf.numBins) rausch.push(leistung(block, rechts));
    }
    summeSpitze += spitze;
    ++bloecke;
  }
  if (bloecke === 0 || rausch.length === 0) return SNR_UNTERGRENZE;
  rausch.sort((a, b) => a - b);
  const rauschen = rausch[rausch.length >> 1];
  const signal = summeSpitze / bloecke - rauschen;
  if (signal <= 0 || rauschen <= 0) return SNR_UNTERGRENZE;
  const snr = f(f(10 * Math.log10(signal / rauschen)) + proto.bezugDb);
  return snr < SNR_UNTERGRENZE ? SNR_UNTERGRENZE : snr;
}

// ── Öffentliche Schnittstelle ──────────────────────────────────────
function baueWasserfall(samples, proto) {
  const mon = monitorInit(proto);
  for (let pos = 0; pos + mon.blockSize <= samples.length; pos += mon.blockSize) {
    monitorProcess(mon, samples, pos);
  }
  return mon;
}

function protokoll(name) {
  const proto = PROTO[String(name).toUpperCase()];
  if (!proto) throw new Error('Unbekanntes Protokoll: ' + name);
  return proto;
}

/**
 * Dekodiert einen Slot (Float32Array, 12 kHz mono, ab Slotgrenze).
 * Ergebnis in derselben Reihenfolge wie Longpaths Ft8Decoder (eine Runde).
 * @returns {{text:string,freqHz:number,dtS:number,snrDb:number,score:number}[]}
 */
export function decodeFt8(samples, protocol = 'FT8') {
  const proto = protokoll(protocol);
  const out = [];
  if (!samples || samples.length <= 0) return out;
  const mon = baueWasserfall(samples, proto);
  const wf = mon.wf;
  const kandidaten = findCandidates(wf, MAX_CANDIDATES, MIN_SCORE);
  const gesehen = [];
  for (let i = 0; i < kandidaten.length && out.length < MAX_DECODED; ++i) {
    const c = kandidaten[i];
    const msg = decodeCandidate(wf, c);
    if (!msg) continue;
    let schonDa = false;
    for (const alt of gesehen) {
      if (alt.hash === msg.hash && alt.payload.every((v, j) => v === msg.payload[j])) { schonDa = true; break; }
    }
    if (schonDa) continue;
    gesehen.push(msg);
    const roh = messageDecode(msg.payload);
    if (roh === null) continue;
    const text = roh.trim();
    if (!text) continue;
    const freqHz = f(f(f(mon.minBin + c.freqOffset) + f(c.freqSub / wf.freqOsr)) / mon.symbolPeriod);
    const dtS = f(f(c.timeOffset + f(c.timeSub / wf.timeOsr)) * mon.symbolPeriod);
    out.push({ text, freqHz, dtS, snrDb: stoerabstandDb(wf, c, proto), score: c.score });
  }
  return out;
}

/** Nur für Prüfläufe: der quantisierte Wasserfall (uint8, wie monitor.c). */
export function _wasserfall(samples, protocol = 'FT8') {
  const mon = baueWasserfall(samples, protokoll(protocol));
  return mon.wf.mag.subarray(0, mon.wf.numBlocks * mon.wf.blockStride);
}
