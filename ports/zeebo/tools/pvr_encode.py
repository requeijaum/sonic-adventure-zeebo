#!/usr/bin/env python3
"""Encoder PVRT (Dreamcast) minimo para o pacote de texturas PT-BR do port Zeebo.

Gera chunks 'PVRT' que o decoder do port (assets/pvr.c) le: pixel_format 0=ARGB1555, 1=RGB565,
2=ARGB4444; data_format 0x09 (retangulo linear), 0x01 (twiddled), 0x02 (twiddled+mipmaps, quadrado).
VQ (0x03/0x04/0x10/0x11) NAO e gerado: quem pede VQ recebe 0x01 (sem perda).
"""
from __future__ import annotations

import struct

import numpy as np

ARGB1555, RGB565, ARGB4444 = 0, 1, 2
RECT, TWIDDLED, TWIDDLED_MIP = 0x09, 0x01, 0x02
VQ_TYPES = (0x03, 0x04, 0x10, 0x11)


def _spread(n: int, bits: int) -> np.ndarray:
    v = np.arange(n, dtype=np.uint32)
    r = np.zeros(n, dtype=np.uint32)
    for b in range(bits):
        r |= ((v >> b) & 1) << (2 * b)
    return r


def twiddle_index(w: int, h: int) -> np.ndarray:
    """indice twiddled (h x w) do texel (x, y). Retangulares: blocos quadrados do menor lado, em ordem linear."""
    m = min(w, h)
    nb = int(np.log2(m))
    sp = _spread(m, nb)
    x = np.arange(w, dtype=np.uint32)[None, :]
    y = np.arange(h, dtype=np.uint32)[:, None]
    low = (sp[x % m] << 1) | sp[y % m]
    blk = (x // m) if w > h else (y // m)
    return low + (blk.astype(np.uint32) << (2 * nb))


def quantize(rgba: np.ndarray, pixel_format: int) -> np.ndarray:
    """rgba uint8 (h, w, 4) -> uint16 (h, w)"""
    r, g, b, a = [rgba[..., i].astype(np.uint32) for i in range(4)]
    if pixel_format == RGB565:
        return (((r * 31 + 127) // 255) << 11 | ((g * 63 + 127) // 255) << 5 | ((b * 31 + 127) // 255)).astype(np.uint16)
    if pixel_format == ARGB1555:
        return ((a >= 128).astype(np.uint32) << 15 | ((r * 31 + 127) // 255) << 10 |
                ((g * 31 + 127) // 255) << 5 | ((b * 31 + 127) // 255)).astype(np.uint16)
    if pixel_format == ARGB4444:
        return (((a * 15 + 127) // 255) << 12 | ((r * 15 + 127) // 255) << 8 |
                ((g * 15 + 127) // 255) << 4 | ((b * 15 + 127) // 255)).astype(np.uint16)
    raise ValueError('pixel_format %r nao suportado' % pixel_format)


def _pow2(n: int) -> bool:
    return n > 0 and (n & (n - 1)) == 0


def _box_down(rgba: np.ndarray) -> np.ndarray:
    """reduz pela metade com alfa pre-multiplicado"""
    f = rgba.astype(np.float32)
    h, w = f.shape[:2]
    f = f[:h // 2 * 2, :w // 2 * 2]
    a = f[..., 3:4]
    pm = np.concatenate([f[..., :3] * a, a], -1)
    s = (pm[0::2, 0::2] + pm[1::2, 0::2] + pm[0::2, 1::2] + pm[1::2, 1::2]) / 4.0
    al = s[..., 3:4]
    rgb = np.where(al > 1e-3, s[..., :3] / np.maximum(al, 1e-3), 0)
    return np.clip(np.concatenate([rgb, al], -1) + 0.5, 0, 255).astype(np.uint8)


def encode_pvrt(rgba: np.ndarray, pixel_format: int, data_format: int) -> bytes:
    """rgba: uint8 (h, w, 4). Retorna o chunk PVRT completo."""
    h, w = rgba.shape[:2]
    if data_format in VQ_TYPES:
        data_format = TWIDDLED
    if data_format not in (RECT, TWIDDLED, TWIDDLED_MIP):
        raise ValueError('data_format 0x%02x nao suportado' % data_format)
    if data_format != RECT and not (_pow2(w) and _pow2(h)):
        raise ValueError('twiddled exige potencias de 2 (%dx%d)' % (w, h))
    if data_format == TWIDDLED_MIP and w != h:
        data_format = TWIDDLED  # mips so para quadradas
    if data_format == RECT:
        body = quantize(rgba, pixel_format).astype('<u2').tobytes()
    else:
        def tw(img):
            q = quantize(img, pixel_format)
            out = np.zeros(q.size, dtype=np.uint16)
            out[twiddle_index(img.shape[1], img.shape[0]).reshape(-1)] = q.reshape(-1)
            return out.astype('<u2').tobytes()
        if data_format == TWIDDLED:
            body = tw(rgba)
        else:
            levels = [rgba]
            while levels[-1].shape[0] > 1:
                levels.append(_box_down(levels[-1]))
            # menor -> maior, precedido por 2 bytes de preenchimento (0x02)
            body = b'\x00\x00' + b''.join(tw(l) for l in reversed(levels))
    hdr = struct.pack('<4sIBBHHH', b'PVRT', len(body) + 8, pixel_format, data_format, 0, w, h)
    return hdr + body


FMT_NAMES = {'ARGB1555': ARGB1555, 'RGB565': RGB565, 'ARGB4444': ARGB4444}
DATA_NAMES = {'RECTANGLE': RECT, 'TWIDDLED': TWIDDLED, 'TWIDDLED_MIP': TWIDDLED_MIP,
              'VQ': 0x03, 'VQ_MIP': 0x04, 'SMALL_VQ': 0x10, 'SMALL_VQ_MIP': 0x11}


def decode_pvrt(chunk: bytes) -> np.ndarray:
    """decoder de referencia (so o que este encoder emite): retorna RGBA uint8 do nivel base"""
    assert chunk[:4] == b'PVRT'
    size, pf, df, _, w, h = struct.unpack_from('<IBBHHH', chunk, 4)
    d = chunk[16:8 + size]
    if df == TWIDDLED_MIP:
        off, s = 2, 1
        while s < w:
            off += s * s * 2; s <<= 1
        d = d[off:]
    v = np.frombuffer(d[:w * h * 2], dtype='<u2').astype(np.uint32)
    if df in (TWIDDLED, TWIDDLED_MIP):
        v = v[twiddle_index(w, h).reshape(-1)]
    v = v.reshape(h, w)
    if pf == RGB565:
        r, g, b, a = (v >> 11) & 31, (v >> 5) & 63, v & 31, np.full_like(v, 255)
        r, g, b = r * 255 // 31, g * 255 // 63, b * 255 // 31
    elif pf == ARGB1555:
        a, r, g, b = (v >> 15) * 255, ((v >> 10) & 31) * 255 // 31, ((v >> 5) & 31) * 255 // 31, (v & 31) * 255 // 31
    else:
        a, r, g, b = [((v >> s) & 15) * 17 for s in (12, 8, 4, 0)]
    return np.stack([r, g, b, a], -1).astype(np.uint8)
