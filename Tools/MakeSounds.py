"""Makes Gridfall's placeholder sound effects (Sounds/*.wav) from scratch: simple
synthesis (tones, noise, filters, envelopes), so they're ours and free to use.
Swap any of them for a better WAV with the same name later (16-bit PCM).

Run with any Python that has numpy:  python Tools/MakeSounds.py
"""
import os
import wave

import numpy as np

RATE = 44100
OUT = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "Sounds")
rng = np.random.default_rng(7)


def t(seconds):
    return np.arange(int(RATE * seconds)) / RATE


def env(length, attack=0.003, decay=8.0):
    """Fast attack, exponential decay."""
    x = t(length)
    a = np.clip(x / max(attack, 1e-4), 0, 1)
    return a * np.exp(-x * decay)


def lowpass(signal, cutoff):
    """One-pole low-pass; cutoff can be a number or an array (a sweep)."""
    cutoff = np.broadcast_to(np.asarray(cutoff, dtype=float), signal.shape)
    alpha = 1 - np.exp(-2 * np.pi * cutoff / RATE)
    out = np.empty_like(signal)
    y = 0.0
    for i, (s, k) in enumerate(zip(signal, alpha)):
        y += k * (s - y)
        out[i] = y
    return out


def highpass(signal, cutoff):
    return signal - lowpass(signal, cutoff)


def chirp(f0, f1, length):
    x = t(length)
    freq = f0 * (f1 / f0) ** (x / length)
    phase = 2 * np.pi * np.cumsum(freq) / RATE
    return np.sin(phase)


def noise(length):
    return rng.uniform(-1, 1, int(RATE * length))


def save(name, signal, gain=0.9):
    signal = np.asarray(signal, dtype=float)
    peak = np.max(np.abs(signal)) or 1.0
    signal = signal / peak * gain
    # Short fade at the end so nothing clicks.
    fade = min(len(signal), int(RATE * 0.01))
    signal[-fade:] *= np.linspace(1, 0, fade)
    os.makedirs(OUT, exist_ok=True)
    with wave.open(os.path.join(OUT, name + ".wav"), "wb") as out:
        out.setnchannels(1)
        out.setsampwidth(2)
        out.setframerate(RATE)
        out.writeframes((signal * 32767).astype("<i2").tobytes())
    print("wrote", name)


def pad(signal, length):
    out = np.zeros(int(RATE * length))
    out[: min(len(signal), len(out))] = signal[: len(out)]
    return out


# --- Weapons -----------------------------------------------------------------
# Pulse blaster (Enforcer, Trio...): bright downward zap.
L = 0.16
save("Fire_Blaster", (chirp(2400, 380, L) * 0.7 + lowpass(noise(L), 5000) * 0.25) * env(L, 0.002, 22))

# Heavy gun (turrets, gunners): punchy low crack.
L = 0.25
save("Fire_Heavy", (lowpass(noise(L), 2500) * 0.8 + chirp(220, 60, L) * 0.6) * env(L, 0.001, 18))

# Rocket / missile launch: rising hiss.
L = 0.55
hiss = highpass(noise(L), 900)
save("Fire_Rocket", (hiss * np.linspace(0.3, 1, len(hiss)) + chirp(140, 260, L) * 0.3) * env(L, 0.02, 4.5))

# Artillery / cannon: deep boom.
L = 0.7
save("Fire_Cannon", (lowpass(noise(L), 700) * 1.0 + chirp(90, 35, L) * 0.9) * env(L, 0.002, 6))

# Laser / beam: steady buzzy tone.
L = 0.3
x = t(L)
save("Fire_Laser", (np.sign(np.sin(2 * np.pi * 330 * x)) * 0.3 + np.sin(2 * np.pi * 990 * x) * 0.5) * env(L, 0.005, 9))

# Melee hit: thud with a little metal.
L = 0.2
save("Fire_Melee", (lowpass(noise(L), 600) + np.sin(2 * np.pi * 1800 * t(L)) * 0.15) * env(L, 0.001, 25))

# --- Impacts and explosions --------------------------------------------------
L = 0.12
save("Impact", highpass(noise(L), 1500) * env(L, 0.001, 45), gain=0.7)

L = 1.0
small = lowpass(noise(L), np.linspace(3500, 400, int(RATE * L))) * env(L, 0.002, 5.5)
save("Explosion_Small", small + chirp(80, 40, L) * 0.4 * env(L, 0.002, 6))

L = 1.8
big = lowpass(noise(L), np.linspace(2500, 180, int(RATE * L))) * env(L, 0.004, 2.6)
rumble = lowpass(noise(L), 120) * 3 * env(L, 0.05, 1.8)
save("Explosion_Big", big + rumble + chirp(60, 28, L) * 0.5 * env(L, 0.002, 3))

# Unit destroyed (robot): short crunch with a falling tone.
L = 0.45
save("Death", (lowpass(noise(L), 1800) * 0.8 + chirp(500, 90, L) * 0.4) * env(L, 0.002, 9))

# --- Spells and buildings ----------------------------------------------------
L = 0.9
save("Spell_EMP", (chirp(120, 2400, L) * 0.6 + highpass(noise(L), 3000) * 0.2) * env(L, 0.01, 3.5))

L = 1.2
save("Spell_Smoke", lowpass(noise(L), 900) * env(L, 0.15, 2.2))

L = 1.0
x = t(L)
save("Spell_Heal", (np.sin(2 * np.pi * 523 * x) + np.sin(2 * np.pi * 659 * x) * 0.7 + np.sin(2 * np.pi * 784 * x) * 0.5) * env(L, 0.08, 3))

L = 0.5
save("Building_Placed", (lowpass(noise(L), 400) * 1.2 + np.sin(2 * np.pi * 70 * t(L)) * 0.8) * env(L, 0.002, 9))

L = 0.6
save("Building_Destroyed", (lowpass(noise(L), 1200) + chirp(150, 40, L) * 0.6) * env(L, 0.003, 4))

# --- Interface ---------------------------------------------------------------
L = 0.05
save("UI_Click", np.sin(2 * np.pi * 1400 * t(L)) * env(L, 0.001, 70), gain=0.6)

L = 0.18
save("UI_CardPlay", chirp(500, 1200, L) * env(L, 0.003, 14), gain=0.6)

L = 0.3
x = t(L)
save("UI_Error", np.sign(np.sin(2 * np.pi * 140 * x)) * 0.5 * env(L, 0.003, 8), gain=0.5)


def notes(freqs, each, gap=0.0, decay=6.0):
    parts = []
    for f in freqs:
        x = t(each)
        parts.append((np.sin(2 * np.pi * f * x) + 0.3 * np.sin(2 * np.pi * f * 2 * x)) * env(each, 0.004, decay))
        parts.append(np.zeros(int(RATE * gap)))
    return np.concatenate(parts)


save("UI_LevelUp", notes([523, 659, 784, 1047], 0.12), gain=0.6)
save("UI_Victory", notes([392, 523, 659, 784, 1047], 0.18, decay=3.5), gain=0.7)
save("UI_Defeat", notes([392, 349, 311, 262], 0.25, decay=3), gain=0.7)
save("UI_Alert", notes([880, 660, 880, 660], 0.1, decay=10), gain=0.5)
