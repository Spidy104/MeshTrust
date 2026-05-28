# MeshTrust Simulation: Deep Dive Analysis

## 1. Executive Summary

This document analyzes the current **MeshTrust** simulation output. The run was produced by the C++23/MSVC + Ninja build and uses the same core trust configuration documented in the code:

- Particle count: `512`
- Prediction weight decay: `0.85`
- Gaussian likelihood floor: `1e-4`
- Adaptive sigma range: `1.5` to `25.0`
- BATMAN-style receive window: `32` packets

The simulation compares three scenarios:

1. **Warm Start (Trusted Node)**: established link history gives high TQ immediately.
2. **Cold Start (Unknown Node)**: new nodes begin with low TQ and therefore low precision.
3. **Teleportation Attack (Malicious / Impossible Physics)**: a trusted node suddenly reports signal physics consistent with a 5000m jump.

The latest build also prints per-scenario summaries for packet counts, average SNR/TQ, and confidence range.

## 2. Raw Simulation Data

Selected snapshots from the current output are shown below.

### Case 1: Warm Start

```text
T+  0s | Dist:  70m | Close Range | RX SNR:  9dB | TQ:247 | [############........]  61%
T+ 20s | Dist: 110m | Close Range | RX SNR: -4dB | TQ:255 | [###################.]  95% --> LOCK
T+ 40s | Dist: 150m | Close Range | RX SNR:-16dB | TQ:255 | [#####...............]  27% --> ROBUST DIP
...
Summary | RX:8 LOST:13 | Avg SNR:-17.2dB (POOR) | Avg TQ:237.1 (EXCELLENT)
Confidence | Avg:17.9% Min:0% Max:95%
```

### Case 2: Cold Start

```text
T+  0s | Dist:  70m | Close Range | RX SNR:  9dB | TQ:  7 | [....................]   0% --> REJECTION
T+ 20s | Dist: 110m | Close Range | RX SNR: -4dB | TQ: 23 | [#...................]   6% --> TRUST BARRIER
T+100s | Dist: 270m | Mid Range   | RX SNR:-51dB | TQ:  3 | [############........]  64% --> LATE BLOOM
...
Summary | RX:8 LOST:13 | Avg SNR:-17.2dB (POOR) | Avg TQ:6.4 (CRITICAL)
Confidence | Avg:25.6% Min:0% Max:64%
```

### Case 3: Teleportation Attack

```text
T+ 4s | Dist:  70m | Normal      | SNR:   9dB | TQ:255 | [############........]  63% --> TARGET ACQUIRED
T+ 5s | Dist:5000m | ** JUMP **  | SNR:-128dB | TQ:255 | [###########.........]  55% --> SIGNAL REJECTED
T+ 6s | Dist:5000m | Post-Jump   | SNR:-128dB | TQ:255 | [#########...........]  47% --> DECAYING
...
T+14s | Dist:5000m | Post-Jump   | SNR:-128dB | TQ:255 | [#...................]   6% --> GHOST
```

## 3. Deep Dive: Case 1 (The Golden Lock)

*Scenario: a trusted teammate moves away from the base station.*

### A. Mechanics of Trust

The warm-start case pre-fills the link estimator with successful packet history. That makes TQ high from the first received packet.

```math
\sigma_{effective} = \sigma_{max} + TQ_{norm} \cdot (\sigma_{min} - \sigma_{max})
```

With `TQ ≈ 1.0`, the particle filter uses `sigma ≈ 1.5`, which creates a narrow likelihood curve. Particles that do not match the observed SNR are aggressively down-weighted, so the distribution concentrates quickly.

### B. Robustness Dip

At `T+40s`, the signal has degraded to `-16dB`. Confidence drops to `27%`, but the filter does not collapse. This comes from the robustness floor:

```math
P(z|x) = P_{physics} + \epsilon
```

The floor keeps unlikely particles alive, which prevents total numerical collapse during poor signal moments.

### C. Summary Interpretation

```text
Summary | RX:8 LOST:13 | Avg SNR:-17.2dB (POOR) | Avg TQ:237.1 (EXCELLENT)
Confidence | Avg:17.9% Min:0% Max:95%
```

The warm node has excellent average TQ because the history window starts trusted. Average confidence is still modest because the scenario eventually transitions into repeated packet loss and far-range uncertainty.

## 4. Deep Dive: Case 2 (The Skeptical Observer)

*Scenario: an unknown device appears. Is it a friend or a spoofer?*

### A. The Trust Barrier

The cold-start case begins without link history. Even when the observed SNR is good, TQ is low, so sigma is wide:

```math
TQ_{low} \Rightarrow \sigma_{effective} \rightarrow \sigma_{max}
```

A wide sigma means the likelihood curve is blurry. Many particles receive similar weights, ESS stays high, and confidence remains low.

### B. Late Bloom

The `T+100s` confidence spike is not instant trust. It appears after multiple observations have shaped the particle distribution. Even then, the average TQ remains critical:

```text
Summary | RX:8 LOST:13 | Avg SNR:-17.2dB (POOR) | Avg TQ:6.4 (CRITICAL)
Confidence | Avg:25.6% Min:0% Max:64%
```

This is useful behavior: the filter can still extract information from physics, but the network-layer trust score prevents a new node from immediately receiving high precision.

## 5. Deep Dive: Case 3 (Teleportation Attack)

*Scenario: a previously trusted node appears to jump from 70m to 5000m in one second.*

### A. Physics Mismatch

Before the attack, the particles are clustered near 70m. At `T+5s`, the observed SNR is clamped to `-128dB`, which is consistent with extreme range/noise floor, not the existing particle cloud.

- Expected SNR near 70m: about `9dB`
- Observed SNR after jump: `-128dB`
- Likelihood for existing particles: approximately the robustness floor

### B. Entropy Decay

When every particle fails the likelihood test in roughly the same way, normalization preserves the relative distribution shape:

```math
w_{new} = w_{old} \cdot \epsilon
```

After normalization, the filter has not learned a new location. Prediction decay then slowly pulls weights back toward uniform:

```math
w_i = lerp(w_{uniform}, w_i, 0.85)
```

That produces the observed fade:

```text
63% -> 55% -> 47% -> ... -> 6%
```

### C. Security Verdict

The system refuses to hallucinate a 5000m relocation. It keeps the old trusted location hypothesis and lowers confidence until the node becomes effectively ghosted.

## 6. Build and Validation Notes

The current project is configured for a Windows C++23 workflow:

```powershell
$env:VCPKG_ROOT = "C:\Users\scien\vcpkg"
cmake --preset ninja-msvc-static-debug
cmake --build --preset ninja-msvc-static-debug
ctest --preset ninja-msvc-static-debug
```

The Ninja preset exports:

```text
out/build/ninja-msvc-static-debug/compile_commands.json
```

That path is referenced by `.clangd`, so clangd can index the project with the same MSVC/vcpkg flags used by the build.

## 7. Conclusion

MeshTrust is not just a locator; it is a trust engine.

1. It does not hallucinate impossible locations.
2. It makes new nodes earn precision through link history.
3. It survives outliers with a likelihood floor.
4. It combines RF physics, BATMAN-style TQ, and particle-filter confidence into one explainable simulation.
