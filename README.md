# MeshTrust Simulation

**MeshTrust** is a high-fidelity simulation engine designed to analyze trust dynamics and link quality in mesh networks. It specifically models signal degradation in "Urban Canyon" environments, providing a comparative analysis between **Warm Start** (history-aware) and **Cold Start** scenarios.

For a deep dive into the simulation output analysis, please refer to [OUTPUT.md](OUTPUT.md).

## Key Features

*   **Urban Canyon Modeling**: Simulates realistic signal attenuation and noise based on distance and environmental factors.
*   **Confidence Estimation System**:
    *   Real-time tracking of Packet Loss, SNR (Signal-to-Noise Ratio), and Link Quality (TQ).
    *   Visual confidence bars rendered directly in the terminal.
*   **Comparative Analysis**: Automatically runs side-by-side simulations.
*   **Detailed Metrics**: Outputs granular telemetry for every tick of the simulation.

## The Physics of Trust (Rigorous)

MeshTrust is governed by a set of precise mathematical models that dictate how signal quality translates into trust.

### 1. RF Propagation Models
The simulation calculates the **Path Loss** ($L_{path}$) for every packet based on the distance ($d$) between nodes. We strictly adhere to the **Log-Distance Path Loss Model** augmented with a linear environment drag.

#### Governing Equation

$$ L_{path}(d) = L_{FSPL}(d) + L_{env}(d) $$

Where $L_{FSPL}$ (Free Space Path Loss) is defined as:

$$ L_{FSPL}(d) = 20 \log_{10}(d) + 20 \log_{10}(f_{MHz}) - 27.55 $$

*   $d$: Distance in meters.
*   $f_{MHz}$: Frequency (915 MHz).

And $L_{env}$ (Environmental Loss) introduces the "Canyon Effect":

$$ L_{env}(d) = \alpha \cdot d $$

#### Coefficients Table
| Model | $\alpha$ (Linear Drag) | $L_{sys}$ (System Loss) | Description |
| :--- | :--- | :--- | :--- |
| **Urban Canyon** | $0.25 \text{ dB/m}$ | $44.0 \text{ dB}$ | **Heavy Decay**. Concrete/Steel interference. |
| **Suburban** | $0.08 \text{ dB/m}$ | $50.0 \text{ dB}$ | **Light Decay**. Residential/Foliage interference. |

#### Expected SNR Calculation
The Expected Signal-to-Noise Ratio ($SNR_{exp}$) is derived by subtracting the total loss and noise floor from the Transmission Power ($P_{tx} \approx 20\text{ dBm}$):

$$ SNR_{exp}(d) = P_{tx} - L_{path}(d) - L_{sys} - N_{floor} $$

*   $N_{floor}$: Thermal noise floor ($-120 \text{ dBm}$).

### 2. Bayesian Particle Filter
The core of MeshTrust is a **Sequential Monte Carlo (SMC)** filter (Particle Filter). It estimates the posterior probability density of the node's location.

#### Weight Update Rule
For each particle $i$ at state $x_i$, the weight $w_i$ is updated recursively:

$$ w_i^{(t)} \propto w_i^{(t-1)} \cdot \mathcal{L}(z_t | x_i^{(t)}) $$

#### Gaussian Likelihood Function
The Likelihood $\mathcal{L}$ of observing measurement $z_t$ (current SNR) given particle state $x_i$ (distance) is modeled as a Gaussian function with a **Robustness Floor**:

$$ \mathcal{L}(z_{SNR} | d_i) = \exp\left( -\frac{(SNR_{exp}(d_i) - SNR_{obs})^2}{2\sigma_{eff}^2} \right) + \epsilon $$

*   $\epsilon = 10^{-4}$: **Robustness Constant**. Prevents weight collapse (numeric underflow) during outliers.
*   $\sigma_{eff}$: **Effective Variance** (The "Trust Width").

### 3. Adaptive Variance (The Eye of Trust)
The variance of the filter is **not constant**. It adapts dynamically based on the **Link Quality (TQ)**. This is the mechanism that creates the "Trust Barrier".

$$ \sigma_{eff} = \sigma_{min} + (1 - TQ_{norm}) \cdot (\sigma_{max} - \sigma_{min}) $$

*   $\sigma_{min} = 1.5$: High Trust. Sharp, precise filtering.
*   $\sigma_{max} = 25.0$: Low Trust. Broad, diffuse filtering ("Blurry Vision").
*   $TQ_{norm} \in [0, 1]$: Normalized Link Quality score.

### 4. BATMAN-adv TQ Mechanics
The $TQ$ value is derived from the **B.A.T.M.A.N. IV/V** routing protocol logic.

1.  **RQ (Receive Quality)**: Moving average of received packets in a window $W=32$.

$$ RQ = \frac{\sum_{k=0}^{W-1} \mathbb{1}_{received}(t-k)}{W} $$

2.  **Asymmetry Penalty**:

$$ TQ \approx RQ \cdot (RQ)^2 $$

*(This penalizes asymmetric links where we hear them but they can't hear us).*

### 5. Confidence Score Derivation
We convert the particle distribution into a scalar "Confidence Score" using the **Effective Sample Size (ESS)**.

$$ ESS = \frac{1}{\sum_{i=1}^{N} (\hat{w}_i)^2} $$

*   $\hat{w}_i$: Normalized weight ($\sum \hat{w}_i = 1$).

The Confidence $C$ is the inverse mapping of ESS relative to the particle count $N$:

$$ C = \frac{N - ESS}{N - 1} \times 100\% $$

## Security Architecture

Simulation handles two primary security scenarios:

### Case 1: Warm Start (Trusted)
*   **Scenario**: Node has history ($TQ \approx 1.0$).
*   **Result**: $\sigma_{eff} \approx 1.5$. The filter locks onto the signal with high precision.

### Case 2: Cold Start (Untrusted - Anti-Teleportation)
*   **Scenario**: New node appears ($TQ \approx 0.0$).
*   **Result**:
    1.  $\sigma_{eff} \to 25.0$ ("Blurry Vision").
    2.  Likelihood function becomes flat.
    3.  Weights remain uniform $\to$ ESS remains high ($N$).
    4.  **Confidence remains 0%**.
*   **Defense**: This mathematically prevents **Teleportation Attacks**. Even if a spoofer transmits a "Perfect 70m" signal, the implementation refuses to collapse the variance until $TQ$ builds up over time.

### Case 3: Teleportation Attack (Malicious - Entropy Decay)
*   **Scenario**: A trusted node ($TQ \approx 1.0$) suddenly "jumps" 5km ($SNR_{obs} \approx -128 \text{ dB}$).
*   **Result**:
    1.  **Physics Mismatch**: Every particle calculates $\mathcal{L}(z|x) \approx 0$ (hitting $\epsilon$).
    2.  **Normalization Lock**: Since all weights are scaled equally by $\epsilon$, the relative distribution is preserved (frozen).
    3.  **Entropy Decay**: The filter gains no new information. The confidence slowly fades due to the prediction step's uncertainty injection.
    4.  **Verdict**: The node becomes a "Ghost". The system refuses to hallucinate the new location.

## Getting Started

### Prerequisites

*   A C++ compiler supporting **C++23**.
*   **CMake 4.1** or newer.

### Build Instructions

1.  **Clone the repository**:
    ```bash
    git clone https://github.com/Spidy104/MeshTrust
    cd MeshTrust
    ```

2.  **Configure**:
    ```bash
    cmake -S . -B build
    ```

3.  **Build**:
    ```bash
    cmake --build build --config Release
    ```

### Running the Simulation

Execute the generated binary:

**Windows**:
```powershell
.\build\Release\MeshTrust.exe
```

**Linux/macOS**:
```bash
./build/MeshTrust
```

## Sample Output

The simulation generates a comparative analysis.

**Warm Start (High Confidence):**
```text
T+ 20s | Dist: 110m | ... | [###################.]  95%
```

**Cold Start (Low Confidence):**
```text
T+ 20s | Dist: 110m | ... | [....................]   0%
```

**Teleportation Attack (Security Check):**
```text
T+ 5s | Dist:5000m | ** JUMP **  | SNR:-120dB | ... | [....................]   3% 
```

See [OUTPUT.md](OUTPUT.md) for the complete raw data analysis.

