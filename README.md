# MeshTrust Simulation

**MeshTrust** is a high-fidelity simulation engine designed to analyze trust dynamics and link quality in mesh networks. It specifically models signal degradation in "Urban Canyon" environments, providing a comparative analysis between **Warm Start** (history-aware) and **Cold Start** scenarios.

For a deep dive into the simulation output analysis, please refer to [OUTPUT.md](OUTPUT.md).

---

## Key Features

*   **Urban Canyon Modeling**: Simulates realistic signal attenuation and noise based on distance and environmental factors common in dense urban areas with tall buildings creating signal "canyons".
*   **Confidence Estimation System**:
    *   Real-time tracking of Packet Loss, SNR (Signal-to-Noise Ratio), and Link Quality (TQ).
    *   Visual confidence bars rendered directly in the terminal for intuitive monitoring.
*   **Comparative Analysis**: Automatically runs side-by-side simulations to highlight differences between trusted and untrusted network participants.
*   **Detailed Metrics**: Outputs granular telemetry for every tick plus scenario summaries for packet counts, average SNR/TQ, and confidence range.
*   **Security Scenarios**: Demonstrates detection of "Teleportation Attacks" where malicious nodes attempt to spoof their location.


## The Physics of Trust (Rigorous)

MeshTrust is governed by a set of precise mathematical models that dictate how signal quality translates into trust. This section provides the complete derivations.

### 1. RF Propagation Models

The simulation calculates the **Path Loss** for every packet based on the distance between nodes. We strictly adhere to the **Log-Distance Path Loss Model** augmented with a linear environment drag coefficient.

#### Governing Equation

The total path loss `L_path(d)` at distance `d` is composed of two parts:

```math
L_{path}(d) = L_{FSPL}(d) + L_{env}(d)
```

Where `L_FSPL` (Free Space Path Loss) follows the Friis transmission equation:

```math
L_{FSPL}(d) = 20 \log_{10}(d) + 20 \log_{10}(f_{MHz}) - 27.55
```

*   `d`: Distance in meters.
*   `f_MHz`: Operating frequency (915 MHz for LoRa).

And `L_env` (Environmental Loss) introduces the "Canyon Effect" as a linear drag:

```math
L_{env}(d) = \alpha \cdot d
```

#### Environment Coefficients

| Model | Alpha (Linear Drag) | System Loss | Description |
| :--- | :---: | :---: | :--- |
| **Urban Canyon** | 0.25 dB/m | 44.0 dB | **Heavy Decay**. Concrete/Steel interference. |
| **Suburban** | 0.08 dB/m | 50.0 dB | **Light Decay**. Residential/Foliage interference. |

#### Expected SNR Calculation

The Expected Signal-to-Noise Ratio is derived by subtracting the total losses from the Transmission Power and accounting for the noise floor:

```math
SNR_{exp}(d) = P_{tx} - L_{path}(d) - L_{sys} - N_{floor}
```

*   `P_tx`: Transmission power (~20 dBm).
*   `L_sys`: System losses (cable, antenna, etc.).
*   `N_floor`: Thermal noise floor (-120 dBm).


### 2. Bayesian Particle Filter

The core of MeshTrust is a **Sequential Monte Carlo (SMC)** filter, also known as a Particle Filter. It maintains a probability distribution over possible node locations using a set of weighted particles.

#### Weight Update Rule

For each particle `i` at estimated distance `x_i`, the weight `w_i` is updated recursively based on how well the observed data matches the expected signal at that distance:

```math
w_i^{(t)} \propto w_i^{(t-1)} \cdot \mathcal{L}(z_t \mid x_i^{(t)})
```

Where `L` is the likelihood function.

#### Gaussian Likelihood Function

The Likelihood of observing measurement `z_t` (current SNR) given a particle's hypothesized distance `x_i` is modeled as a Gaussian function with a critical **Robustness Floor**:

```math
\mathcal{L}(z_{SNR} \mid d_i) = \exp\left( -\frac{(SNR_{exp}(d_i) - SNR_{obs})^2}{2\sigma_{eff}^2} \right) + \epsilon
```

*   `epsilon = 1e-4`: **Robustness Constant**. This prevents all particle weights from collapsing to zero during severe outliers or signal loss, keeping the filter alive.
*   `sigma_eff`: **Effective Variance** (The "Trust Width"), which is dynamically adjusted.


### 3. Adaptive Variance (The Eye of Trust)

The variance of the likelihood function is **not constant**. It adapts dynamically based on the **Link Quality (TQ)** reported by the network layer. This is the core mechanism that creates the "Trust Barrier".

```math
\sigma_{eff} = \sigma_{min} + (1 - TQ_{norm}) \cdot (\sigma_{max} - \sigma_{min})
```

| Parameter | Value | Interpretation |
| :--- | :---: | :--- |
| `sigma_min` | 1.5 | High Trust. Sharp, precise likelihood curve. |
| `sigma_max` | 25.0 | Low Trust. Broad, diffuse curve ("Blurry Vision"). |
| `TQ_norm` | [0, 1] | Normalized Link Quality score from BATMAN-adv. |

**Intuition**: A node with a long, stable history (high TQ) gets a narrow sigma, allowing the filter to make precise location estimates. A new or unstable node (low TQ) forces a wide sigma, meaning the filter cannot confidently distinguish between many possible locations. This is "Blurry Vision".


### 4. BATMAN-adv TQ Mechanics

The TQ (Transmit Quality) value is derived from the **B.A.T.M.A.N. IV/V** mesh routing protocol logic. It represents the estimated success rate of delivering a packet *through* a particular neighbor.

#### RQ (Receive Quality)

RQ is a simple moving average of successfully received packets within a sliding window of `W=32` slots:

```math
RQ = \frac{\sum_{k=0}^{W-1} \mathbb{1}_{received}(t-k)}{W}
```

#### Asymmetry Penalty

TQ is further penalized for asymmetric links (where we can hear them, but they might not hear us as well):

```math
TQ \approx RQ \cdot (RQ)^2
```

This cubic relationship heavily penalizes links with even moderate packet loss, creating a strong incentive for route selection towards stable paths. By using TQ to modulate sigma, MeshTrust inherits this battle-tested metric from real-world mesh networks.



### 5. Confidence Score Derivation

We convert the particle distribution into a scalar "Confidence Score" using the **Effective Sample Size (ESS)**.

```math
ESS = \frac{1}{\sum_{i=1}^{N} (\hat{w}_i)^2}
```

*   `w_hat_i`: Normalized weight (sum of all weights equals 1).

The mapping of ESS to a percentage confidence `C` is the inverse relationship to the particle count `N`:

```math
C = \frac{N - ESS}{N - 1} \times 100\%
```

**Intuition**:
*   If all `N` particles have equal weight (maximum uncertainty), `ESS = N`, and `C = 0%`.
*   If all weight is concentrated on a single particle (maximum certainty), `ESS = 1`, and `C = 100%`.


## Security Architecture

The simulation demonstrates three primary security and operational scenarios:

### Case 1: Warm Start (Trusted)

*   **Scenario**: A node with established history joins. Its TQ is high (~1.0) from the start.
*   **Filter State**: `sigma_eff` is approximately 1.5, providing a sharp, narrow likelihood function.
*   **Result**: The filter rapidly converges to the true location with high confidence (up to 95%).

### Case 2: Cold Start (Untrusted - The "Trust Barrier")

*   **Scenario**: A completely new node appears on the network. Its TQ starts at 0.
*   **Filter State**: `sigma_eff` is maxed out at ~25.0, creating "Blurry Vision".
*   **Result**:
    1.  Even with a *perfect* signal (9 dB SNR), the likelihood function is so flat that all particles receive similar weights.
    2.  Weights remain nearly uniform, so ESS remains high (close to N).
    3.  **Confidence remains at 0%** until TQ builds up over many successful packet exchanges.
*   **Defense**: This mathematically prevents **Teleportation Attacks**. A spoofer transmitting a fake "perfect signal" cannot instantly gain the system's trust.

### Case 3: Teleportation Attack (Malicious - "Entropy Decay")

*   **Scenario**: A previously *trusted* node (TQ ~1.0) suddenly attempts to "teleport" from 70m to 5000m, simulating a GPS spoofing attack or relay hijack.
*   **Filter State**: The particles are tightly clustered around 70m. When the physics suddenly report data consistent with 5000m, every particle fails the likelihood test.
*   **Result**:
    1.  **Physics Mismatch**: Every particle calculates `L(z|x) ≈ epsilon` (the robustness floor).
    2.  **Normalization Lock**: Since all weights are scaled by the same tiny `epsilon`, the *relative* distribution is frozen.
    3.  **Entropy Decay**: The filter cannot gain new information. Confidence slowly fades due to the natural uncertainty injection from the prediction step's decay rate.
    4.  **Verdict**: The node becomes a "Ghost". The system refuses to hallucinate the new location.



## Getting Started

### Prerequisites

*   A C++ compiler supporting **C++23**. The primary tested toolchain is **MSVC 19.44 / Visual Studio 2022 17.14**.
*   **CMake 3.27** or newer.
*   **Ninja** for `compile_commands.json` generation.
*   **vcpkg** for Catch2 test dependencies.

### Build Instructions

1.  **Clone the repository**:
    ```bash
    git clone https://github.com/Spidy104/MeshTrust
    cd MeshTrust
    ```

2.  **Open a Visual Studio developer shell**:

    Use **Developer PowerShell for VS 2022** or **x64 Native Tools Command Prompt for VS 2022**. This loads `cl.exe`, `link.exe`, `rc.exe`, `mt.exe`, and Windows SDK include/lib paths for Ninja.

3.  **Set vcpkg root**:
    ```powershell
    $env:VCPKG_ROOT = "C:\Users\scien\vcpkg"
    ```

4.  **Configure with Ninja + MSVC + static vcpkg libraries**:
    ```powershell
    cmake --preset ninja-msvc-static-debug
    ```

    vcpkg manifest mode reads `vcpkg.json` and installs Catch2 automatically during configure.

5.  **Build**:
    ```powershell
    cmake --build --preset ninja-msvc-static-debug
    ```

This preset exports `compile_commands.json` at `out/build/ninja-msvc-static-debug/compile_commands.json` for `clangd`. The repository also includes `.clangd`, which points clangd at that Ninja build directory.

Visual Studio solution presets are also available as `vs2022-x64-static` and `vs2022-x64`, but the Ninja presets are preferred for editor tooling.

### Running the Simulation

Execute the generated binary:

**Windows**:
```powershell
.\out\build\ninja-msvc-static-debug\MeshTrust.exe
```

**Linux/macOS**:
```bash
./build/MeshTrust
```

> Note: Linux/macOS builds are not the primary workflow right now because the repository is configured around MSVC, Ninja, and vcpkg on Windows.

### Running Tests

The test suite uses Catch2 through vcpkg manifest mode:

```powershell
cmake --build --preset ninja-msvc-static-debug
ctest --preset ninja-msvc-static-debug
```


## Sample Output

The simulation generates a comparative analysis across all three cases.

**Warm Start (High Confidence):**
```text
T+ 20s | Dist: 110m | Close Range | RX SNR: -4dB | TQ:255 | [###################.]  95%
Summary | RX:8 LOST:13 | Avg SNR:-17.2dB (POOR) | Avg TQ:237.1 (EXCELLENT)
Confidence | Avg:17.9% Min:0% Max:95%
```

**Cold Start (Trust Barrier):**
```text
T+ 20s | Dist: 110m | Close Range | RX SNR: -4dB | TQ: 23 | [#...................]   6%
Summary | RX:8 LOST:13 | Avg SNR:-17.2dB (POOR) | Avg TQ:6.4 (CRITICAL)
Confidence | Avg:25.6% Min:0% Max:64%
```

**Teleportation Attack (Security Check):**
```text
T+ 5s | Dist:5000m | ** JUMP **  | SNR:-128dB | TQ:255 | [###########.........]  55%
T+14s | Dist:5000m | Post-Jump   | SNR:-128dB | TQ:255 | [#...................]   6%  --> GHOSTED
```

See [OUTPUT.md](OUTPUT.md) for the complete raw data analysis.



## License

This project is provided for educational and research purposes.
