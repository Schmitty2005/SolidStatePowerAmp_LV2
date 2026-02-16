# SolidStatePowerAmp LV2 Plugin

**True Stereo Solid State Power Amplifier Simulator**

SolidStatePowerAmp is an LV2 audio plugin that models the characteristic
saturation, harmonic distortion, and dynamic behaviour of three real-world
solid-state power-amplifier topologies:

| Device | Character |
|--------|-----------|
| **BJT** (Bipolar Junction Transistor) | Smooth tanh saturation, asymmetric 2nd-harmonic richness, warm Class-AB behaviour |
| **JFET** (Junction Field-Effect Transistor) | Square-law saturation, pinch-off asymmetry, strong 3rd-harmonic character |
| **MOSFET** (Metal-Oxide-Semiconductor FET) | Hard-knee threshold onset, µ-follower-style compression, mixed 2nd+3rd harmonics |

Default output level is calibrated to **−3 dBFS**.

---

## Controls

| Port | Range | Default | Description |
|------|-------|---------|-------------|
| **Device Type** | 0–2 (enum) | 0 (BJT) | Transistor topology selector |
| **Drive** | 0.0 – 1.0 | 0.3 | Input drive level into the saturation stage |
| **Bias** | 0.0 – 1.0 | 0.5 | Operating-point / asymmetry (simulates Class-AB bias) |
| **Gain** | −24 – +24 dB | 0 dB | Input gain trim (pre-saturation) |
| **Output Level** | −60 – 0 dB | **−3 dB** | Output level trim |
| **Presence** | 0.0 – 1.0 | 0.3 | Upper-mid presence boost (~3 kHz high shelf) |
| **Warmth** | 0.0 – 1.0 | 0.4 | Low-order harmonic richness (2nd/3rd harmonic amount) |
| **Supply Stiffness** | 0.0 – 1.0 | 0.5 | PSU rail stiffness; lower values add voltage-sag dynamics |
| **Stereo Width** | 0.0 – 2.0 | 1.0 | M/S stereo width (0=mono, 1=normal, 2=extra-wide) |

---

## Building

### Requirements
- **Linux native**: GCC, make, GNU libc
- **Windows cross-compile**: `gcc-mingw-w64-x86-64` (MinGW-w64)

The LV2 headers are **bundled** in `./lv2/` — no system LV2 install required.

### Linux

```bash
make linux
```

Produces `linux_build/SolidStatePowerAmp.lv2/` ready to copy into
`~/.lv2/` or `/usr/lib/lv2/`.

### Windows (cross-compile from Linux)

```bash
# Install cross-compiler (Ubuntu/Debian)
sudo apt install gcc-mingw-w64-x86-64

make windows
```

Produces `windows_build/SolidStatePowerAmp.lv2/` containing
`solid_state_power_amp.dll` + TTL files.  Copy the whole folder to
`C:\Users\<you>\AppData\Roaming\LV2\` (or any LV2 path your host scans).

### Both platforms at once

```bash
make bundle
```

### Install (Linux)

```bash
make install    # copies to ~/.lv2/SolidStatePowerAmp.lv2
```

---

## Testing

```bash
# Build first
make linux

# Compile and run the test suite
gcc -std=c99 -Wall -O2 -I. test/test_plugin.c -o test_plugin -lm -ldl
./test_plugin
```

Expected output: all 10 test groups pass.

---

## LV2 Bundle Layout

```
SolidStatePowerAmp.lv2/
├── manifest.ttl                  # LV2 index (points to binary + descriptor)
├── solid_state_power_amp.ttl     # Full plugin descriptor + port definitions
└── solid_state_power_amp.so      # Linux shared library
    (or solid_state_power_amp.dll on Windows)
```

---

## Technical Notes

### BJT Model
Uses a `tanh`-based Gummel-Poon-inspired transfer function with
asymmetric bias offset (simulating Class-AB crossover behaviour).
The `Bias` control shifts the quiescent operating point; `Warmth`
injects additional 2nd-harmonic content analogous to collector
non-linearity.

### JFET Model
Implements the JFET square-law saturation equation:
`Id ∝ (1 − Vgs/Vp)²`, mapped to a ±1 normalised domain.  The
`Bias` control adjusts the effective pinch-off voltage `Vp`.
Character is predominantly 3rd-harmonic odd-order distortion.

### MOSFET Model
Models the sub-threshold linear region and above-threshold
square-law drain current with a variable threshold voltage `Vt`
set by the `Bias` control.  Produces a harder, more defined knee
than the JFET, with mixed 2nd/3rd harmonics typical of MOSFET
output stages.

### Supply Stiffness / Sag
An envelope follower tracks the RMS of the input signal.  At low
**Supply Stiffness** settings, large transients cause a momentary
gain reduction (voltage sag), mimicking the behaviour of an
under-rated power supply — a classic "feel" characteristic of
vintage solid-state power amps.

### Stereo Width
Implements a standard Mid/Side matrix:
- **M** = (L + R) / 2
- **S** = (L − R) / 2
- Out-L = M + S × width
- Out-R = M − S × width

---

## License
ISC License — see `LICENSE` file.

## Plugin URI
`https://github.com/solidstate/SolidStatePowerAmp`
