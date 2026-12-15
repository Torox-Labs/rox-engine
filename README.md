# Rox-Engine

[![License](https://img.shields.io/badge/license-Torox%20License-blue.svg)](LICENSE.md)
[![Status](https://img.shields.io/badge/status-alpha-orange.svg)](#project-status)
[![Contributors](https://img.shields.io/github/contributors/Torox-Labs/rox-engine.svg)](https://github.com/Torox-Labs/rox-engine/graphs/contributors)
[![Stars](https://img.shields.io/github/stars/Torox-Labs/rox-engine.svg?style=social&label=Star)](https://github.com/Torox-Labs/rox-engine)

> **"Games are built by developers, run by players, and owned by communities."**

Rox-Engine is a game engine/framework written in **C++17**, built with the long-term goal of making **Web3-native, decentralized games** easier to create. The vision is peer-to-peer multiplayer, privacy-preserving networking, zero-knowledge proofs and blockchain integration.

> [!NOTE]
> **Rox-Engine is in early Alpha.** Today the repository contains the foundation of the engine: the core (app/window, logging, math, memory, input, resources, formats), an OpenGL-based renderer and a scene layer. The Web3 features described under [Vision](#vision-key-features) are **planned, not implemented yet**. See [Project Status](#project-status) for an honest breakdown.

Related repositories in the Torox-Labs organization:

- [Rox-Engine](https://github.com/Torox-Labs/rox-engine) (this repository)
- [Torox-Math](https://github.com/Torox-Labs/torox-math)
- [Orox-Token](https://github.com/Torox-Labs/orox-token)
- [Torox-SDK](https://github.com/Torox-Labs/torox-sdk)
- [P2P Game Sample](https://github.com/Torox-Labs/p2p-game-sample)

Contributions from the community are highly encouraged!

## Table of Contents

- [Project Status](#project-status)
- [What We Are Doing Next](#what-we-are-doing-next)
- [Learning Path](#learning-path)
- [Vision (Key Features)](#vision-key-features)
- [Sandbox UI](#sandbox-ui)
- [Architecture Overview](#architecture-overview)
- [Repository Layout](#repository-layout)
- [Getting Started](#getting-started)
  - [Prerequisites](#prerequisites)
  - [Build](#build)
  - [Basic Usage](#basic-usage)
  - [Troubleshooting](#troubleshooting)
- [Documentation](#documentation)
- [Roadmap](#roadmap)
- [Glossary](#glossary)
- [Contributing](#contributing)
- [License](#license)
- [Contact](#contact)

---

## Project Status

| Area                                          | Status         | Notes                                                                 |
| --------------------------------------------- | -------------- | --------------------------------------------------------------------- |
| Core (app, logger, math, memory, input, etc.) | In progress    | Lives in `Engine/RoxCore`.                                            |
| OpenGL renderer and scene layer               | In progress    | Lives in `Engine/RoxGraphics`. Uses [glad](https://glad.dav1d.de/).   |
| Windows support                               | Working        | Native window via the Win32 platform adapter.                         |
| Linux support                                 | Partial        | The project configures and compiles with CMake and GCC. A Linux window adapter is not finished yet. |
| macOS / iOS / Android / WebAssembly           | Early scaffolding | Platform hooks exist in CMake; not verified.                       |
| P2P networking                                | Not started    | Planned.                                                              |
| Blockchain, wallets, ZKPs, anonymity networks | Not started    | Planned (see [Vision](#vision-key-features)).                         |
| Sandbox UI / editor                           | Concept        | The screenshot below is a design preview.                             |

_Last verified: December 11, 2026 (Linux build with GCC 13 / CMake)._

## What We Are Doing Next

Our current focus (Phase 1 of the [Roadmap](#roadmap)):

1. **Stabilize the core on every platform.** Finish the Linux window/platform adapter, then verify macOS.
2. **Make the project easy to build and learn.** Clear build steps, a working example, and better docs (this README is the first step).
3. **Add a minimal sample app** that opens a window and renders a triangle using `RoxApp` and the renderer.
4. **Prototype basic P2P networking** so two game instances can exchange messages.
5. **Design the blockchain abstraction layer** (interfaces first, no chain-specific code yet).

Want to help? Look at the list above and open an issue to say which item you would like to take.

## Learning Path

New to game engines, C++ or Web3? You do not have to understand everything at once. Follow this order:

1. **Build the project** using [Getting Started](#getting-started) and confirm it compiles.
2. **Read the [Architecture Overview](#architecture-overview)** and [Repository Layout](#repository-layout) to see how the pieces fit.
3. **Read `Engine/RoxCore/RoxApp`.** It is the entry point of every game: it creates the window and runs the main loop (`onInit`, `onFrame`, ...).
4. **Read `Engine/RoxGraphics/RoxRender`.** This is where drawing happens (OpenGL, shaders, textures, buffers).
5. **Read `Engine/RoxGraphics/RoxScene`.** Cameras, meshes, materials and transforms.
6. **Skim the [Glossary](#glossary)** whenever a Web3 or graphics term is unfamiliar.
7. **Pick a small task** (a typo, a doc improvement, a platform fix) and make your first pull request. See [Contributing](#contributing).

Useful background reading:

- [LearnOpenGL](https://learnopengl.com/) for rendering concepts.
- [CMake Tutorial](https://cmake.org/cmake/help/latest/guide/tutorial/index.html) for the build system.
- [Game Programming Patterns](https://gameprogrammingpatterns.com/) for the game loop and engine architecture.
- [Ethereum.org: Intro to Ethereum](https://ethereum.org/en/developers/docs/intro-to-ethereum/) and [Zero-Knowledge Proofs explained](https://ethereum.org/en/zero-knowledge-proofs/) for the Web3 vision.

## Vision (Key Features)

> [!IMPORTANT]
> Everything in this section describes **where Rox-Engine is going**, not what is available today.

### P2P Networking for Game Connectivity

- **Decentralized multiplayer:** direct peer-to-peer connections, with each game instance acting as a node.
- **Serverless architecture:** removes dependence on centralized servers, lowering cost and single points of failure.
- **Scalable networking:** designed to support many concurrent players efficiently.

### Anonymity Network Integration

- **Enhanced privacy:** planned integration with networks such as Tor or I2P to hide players' IP addresses and metadata.
- **Secure communication:** encrypted channels between nodes.
- **User safety:** protection from DDoS attacks and location tracking.

### Zero-Knowledge Proofs (ZKPs)

- **Secure verification:** experimental ZKP mechanisms so players can prove ownership of in-game assets without revealing sensitive data.
- **Anti-cheating:** verify player actions without exposing the underlying data.
- **Cryptographic research:** exploring techniques to improve game security and integrity.

_In short:_ a ZKP lets one party (the prover) convince another (the verifier) that a statement is true without revealing anything beyond that fact.

### Distributed Ledger Technology

- **Blockchain integration:** synchronize game state across nodes.
- **Consensus mechanisms:** e.g. Proof of Stake or Practical Byzantine Fault Tolerance, for fairness and consistency.
- **Immutable records:** a tamper-proof ledger of game events and transactions.

### Comprehensive Web3 Integration

- **Asset management:** NFTs and other blockchain-based assets.
- **Smart contract interaction:** interfaces for contracts on various chains.
- **Developer tools and SDKs:** C++ libraries to reduce complexity.

### Wallet Integration via Browser

- **Seamless wallet connections** through the player's web browser, similar to popular Web3 apps.
- **No in-game software changes** required to link a wallet.
- **Secure and cross-platform:** encrypted communication and support for major wallets and browsers.

## Sandbox UI

The Rox Engine will include a **Sandbox UI** for visually designing and testing Web3-native games. The image below is a **design preview** of the planned experience.

![Sandbox UI Demo](docs/sandbox-ui.png)

## Architecture Overview

The diagram shows the **target** architecture. Parts that already exist are the Runtime's rendering, and the core modules; networking and blockchain layers are planned.

```mermaid
graph LR
  Editor["Rox Editor"] -->|Exports| BuildPipeline["Build & Deployment Pipeline"]
  BuildPipeline -->|Smart Contract ABI| BAL["Blockchain Abstraction Layer"]
  BAL -->|RPC| Blockchain["Ethereum / Polygon / ..."]
  Editor -->|Game Assets| Runtime["Rox Runtime (C++ / WASM)"]
  Runtime -->|Rendering| GPU["Graphics API"]
  Runtime -->|Networking| P2P["Libp2p / Custom P2P"]
  Runtime -->|On-Chain Calls| BAL
```

![Rox Engine Architecture Overview](docs/architecture-overview.png)

Rox-Engine is modular. The planned modules are:

- **Game Engine Core** (exists): rendering, input handling, scene management, resources.
- **Networking Module** (planned): P2P connections and network topology.
- **Blockchain Module** (planned): transactions, smart contracts and assets.
- **Security Module** (planned): cryptography, ZKPs and anonymity features.
- **Wallet Integration Module** (planned): secure wallet connections via the browser.
- **SDK and APIs** (planned): tools for building and customizing games.

## Repository Layout

```text
rox-engine/
├── CMakeLists.txt          # Top-level build configuration
├── Dependencies/           # Third-party code (currently glad, the OpenGL loader)
├── Engine/
│   ├── rox_engine.h/.cpp   # The rox_engine shared library target
│   ├── RoxCore/            # App/window, logger, math, memory, input, resources, formats, system
│   └── RoxGraphics/        # RoxRender (OpenGL renderer) and RoxScene (scene graph)
├── docs/                   # Images and documentation assets
├── tools/                  # Asset pipeline scripts (.rms/.ran/.rsh exporters, OBJ converter, shader compiler)
├── LICENSE.md
└── README.md
```

## Getting Started

### Prerequisites

- **Operating system:** Windows 10+ (best supported), Linux (compiles; window support in progress). Other platforms are experimental.
- **Compiler:** a C++17 compiler (MSVC 2019+, GCC 9+ or Clang 10+).
- **Build system:** [CMake](https://cmake.org/download/) 3.21 or higher.
- **Graphics:** a GPU/driver with OpenGL support. The OpenGL loader (glad) is bundled in `Dependencies/`.

Nothing else needs to be installed to build the engine today. Boost, OpenSSL, Torox-Math and Orox-Token are **not required**; they may be integrated in later phases.

Quick install of the toolchain on Ubuntu/Debian:

```bash
sudo apt-get install build-essential cmake git
```

### Build

```bash
git clone https://github.com/Torox-Labs/rox-engine.git
cd rox-engine

# 1. Configure
cmake -S . -B build

# 2. Compile
cmake --build build

# Optional: choose a build type (Debug is the default)
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
```

On success you will find the static libraries and the `rox_engine` shared library under `build/lib/` (on Windows with Visual Studio, in `build/lib/Debug` or `build/lib/Release`).

> [!NOTE]
> The repository does not use Git submodules, so no `git submodule` step is needed.

### Basic Usage

> [!WARNING]
> The engine API is still changing and there is no project generator script yet. For a working game template, see the [P2P Game Sample](https://github.com/Torox-Labs/p2p-game-sample).

A game derives from `RoxApp::RoxApp` and overrides the lifecycle callbacks:

```cpp
#include <RoxApp/RoxApp.h>

class MyGame : public RoxApp::RoxApp
{
private:
    bool onSplash() override
    {
        // Return true to show a splash screen first
        return false;
    }

    void onInit() override
    {
        // Load resources, create the scene
    }

    void onFrame(unsigned int dt) override
    {
        // Update and draw. `dt` is the time since the last frame (ms).
    }
};

int main()
{
    MyGame game;
    RoxLogger::log() << "My Game\n";
    game.startWindowed(100, 100, 640, 480, 0); // x, y, width, height, antialiasing
    return 0;
}
```

_Notes:_

- The include path is currently `RoxApp/RoxApp.h`. We plan to rename it to `Rox/Rox.h` in a future release for consistency.
- This snippet shows the intended structure; check `Engine/RoxCore/RoxApp/RoxApp.h` for the exact, current signatures.

### Troubleshooting

| Problem                                        | Fix                                                                                          |
| ---------------------------------------------- | -------------------------------------------------------------------------------------------- |
| `CMake 3.21 or higher is required`             | Upgrade CMake from [cmake.org](https://cmake.org/download/) (or `pip install cmake`).        |
| `No CMAKE_CXX_COMPILER could be found`         | Install a compiler (`build-essential` on Linux, "Desktop development with C++" on Windows).  |
| Build is slow                                  | Use parallel builds: `cmake --build build -j 4`.                                             |
| Stale or confusing build errors                | Delete the `build/` folder and configure again.                                              |

Still stuck? [Open an issue](https://github.com/Torox-Labs/rox-engine/issues) with your OS, compiler and the full error output.

---

## Documentation

Documentation is still being developed. Planned content:

- **API reference** for all classes and modules.
- **Tutorials:** step-by-step guides for common tasks.
- **Sample projects** demonstrating engine capabilities.
- **Integration guides** for blockchains, anonymity services and wallet providers.

For now, the best documentation is this README and the source code under `Engine/`. The `/docs` directory currently only holds images. A documentation website at [docs.torox.org](https://docs.torox.org) is _coming soon_.

---

## Roadmap

Legend: `[x]` done, `[ ]` not done yet, **(in progress)** being worked on.

### Phase 1: Core Development (Current Stage)

- [x] Set up the project repository and development environment.
- [x] Establish the foundational codebase.
- [x] Build the project with CMake on Windows and Linux.
- [ ] **(in progress)** Develop core engine functionality (rendering, input handling, scene management) using OpenGL.
- [ ] **(in progress)** Complete Linux platform support (window adapter), then macOS and iOS.
- [ ] Add a minimal sample app (window + triangle).
- [ ] Implement basic P2P networking.
- [ ] Establish the initial blockchain interaction layer.
- [ ] Release an Alpha version for internal testing.

### Phase 2: Feature Expansion

- [ ] Improve P2P networking with NAT traversal and connection stability.
- [ ] Integrate [Torox-Math](https://github.com/Torox-Labs/torox-math) for advanced math.
- [ ] Add anonymity network support (Tor/I2P).
- [ ] Develop experimental ZKP functionality.
- [ ] Add smart contract interaction.
- [ ] Implement wallet integration via the browser.
- [ ] Evaluate SDL3 and Assimp.
- [ ] Release a Beta version for community testing.

### Phase 3: Optimization and Security

- [ ] Optimize performance across platforms.
- [ ] Run security audits and vulnerability assessments.
- [ ] Refine and test ZKP implementations.
- [ ] Improve consensus algorithms for ledger synchronization.
- [ ] Expand documentation and create developer tutorials.
- [ ] Support major wallet providers.
- [ ] Release Version 1.0.

### Phase 4: Community and Ecosystem Building

- [ ] Establish a community forum and support channels.
- [ ] Host developer workshops and webinars.
- [ ] Encourage community contributions and third-party integrations.
- [ ] Explore partnerships with blockchain platforms and gaming studios.
- [ ] Continuously improve the engine based on feedback.
- [ ] Develop a marketplace for Web3 assets and plugins.

---

## Glossary

| Term                          | Meaning                                                                                   |
| ----------------------------- | ----------------------------------------------------------------------------------------- |
| **Game loop**                 | The cycle that reads input, updates the game and draws a frame, many times per second.    |
| **OpenGL**                    | A cross-platform graphics API used to draw on the GPU.                                    |
| **glad**                      | A small library that loads OpenGL functions at runtime.                                   |
| **Shader**                    | A small program that runs on the GPU to decide how things look.                           |
| **P2P (peer-to-peer)**        | Players connect directly to each other instead of through a central server.               |
| **Blockchain / ledger**       | A shared, tamper-resistant record of transactions kept by many computers.                 |
| **Smart contract**            | A program that runs on a blockchain and enforces rules automatically.                     |
| **NFT**                       | A unique digital token on a blockchain, often used to represent in-game items.            |
| **ZKP (zero-knowledge proof)**| A way to prove something is true without revealing the underlying data.                   |
| **Tor / I2P**                 | Networks that hide users' IP addresses by routing traffic through multiple relays.        |
| **WASM (WebAssembly)**        | A format that lets compiled code (such as C++) run in web browsers.                       |

---

## Contributing

We are excited to collaborate with developers and enthusiasts who share our vision.

1. **Fork** the repository using the "Fork" button at the top right of this page.
2. **Create a feature branch:**

   ```bash
   git checkout -b feature/YourFeature
   ```

3. **Make your changes** and confirm the project still builds (see [Build](#build)).
4. **Commit** with a clear message:

   ```bash
   git commit -m "Add YourFeature"
   ```

5. **Push** to your fork:

   ```bash
   git push origin feature/YourFeature
   ```

6. **Open a pull request** describing what you changed and why.

New here? Documentation fixes, build testing on your platform and small bug fixes are great first contributions. A dedicated `CONTRIBUTING.md` is planned.

---

## License

Rox-Engine is **not** MIT-licensed. It uses the Torox dual-license system described in [LICENSE.md](LICENSE.md):

- a **Free Use License** for non-commercial and commercial use under specific conditions, and
- a **Commercial License** for use on proprietary platforms (for example PlayStation, Xbox and Nintendo systems).

Please read [LICENSE.md](LICENSE.md) for the full terms before using the engine in a product.

---

## Contact

- **Email:** [support@torox.org](mailto:support@torox.org)
- **Website:** [torox.org](https://torox.org)
- **GitHub Issues:** [Submit an issue](https://github.com/Torox-Labs/rox-engine/issues)

---

## Acknowledgments

Thank you to all contributors, supporters and the open-source community for your input and collaboration.

_Rox-Engine is in active development. Some features are conceptual or experimental, and we will keep the community updated through regular commits and roadmap adjustments._

_Last updated: December 11, 2026_
