# Rox-Engine

[![CI](https://github.com/Torox-Labs/rox-engine/actions/workflows/ci.yml/badge.svg)](https://github.com/Torox-Labs/rox-engine/actions/workflows/ci.yml)
[![License](https://img.shields.io/badge/license-All%20Rights%20Reserved-lightgrey.svg)](LICENSE.md)
[![Status](https://img.shields.io/badge/status-alpha-orange.svg)](#project-status)
[![C++17](https://img.shields.io/badge/C%2B%2B-17-blue.svg)](#prerequisites)
[![Stars](https://img.shields.io/github/stars/Torox-Labs/rox-engine.svg?style=social&label=Star)](https://github.com/Torox-Labs/rox-engine)

**Rox-Engine** is a modular **C++17** game engine focused on combining a lightweight native desktop runtime with a **permaweb-native content pipeline** (Arweave) and a **chain-agnostic on-chain ownership layer** (supporting Arweave/AO, Solana, and Ethereum L2 backends).

Our goal is to provide a clean, decoupled C++ engine where scenes, meshes, and asset templates can be content-addressed via Arweave (`ar://<txId>`), physics and ledger integrations remain swappable behind strict interfaces, and authoring tools keep core editor logic cleanly separated from UI.

> [!NOTE]
> **Rox-Engine is in active Alpha development.** Today the repository contains the core C++17 runtime foundation (`RoxCore` and `RoxGraphics`): Win32 and Linux X11/GLX platform adapters, input, logging, math (including 3D ray picking), memory utilities, a composite virtual resource provider, and an OpenGL renderer and scene layer. The world framework (`RoxWorld`), swappable physics (`RoxPhysics`), permaweb/ledger services (`RoxNet`, `RoxChain`), and sandbox editor (`RoxEditorCore` / `RoxEditorUI`) are currently being designed and built. See [Project Status](#project-status) for details.

Related repositories in the Torox-Labs organization:

- [Rox-Engine](https://github.com/Torox-Labs/rox-engine) (this repository)
- [Torox-Math](https://github.com/Torox-Labs/torox-math)
- [Torox-SDK](https://github.com/Torox-Labs/torox-sdk)
- [Orox-Token](https://github.com/Torox-Labs/orox-token)
- [Sample App Repository (`p2p-game-sample`)](https://github.com/Torox-Labs/p2p-game-sample) — current CMake rendering and ray-picking test project

## Table of Contents

- [Project Status](#project-status)
- [Current Focus & Goal](#current-focus--goal)
- [Architecture Overview](#architecture-overview)
  - [Layered Module Architecture](#layered-module-architecture)
  - [Architectural Principles](#architectural-principles)
  - [Permaweb Content & Async Ownership Flow](#permaweb-content--async-ownership-flow)
  - [Planned Subsystems](#planned-subsystems)
- [Sandbox Editor](#sandbox-editor)
- [Repository Layout](#repository-layout)
- [Getting Started](#getting-started)
  - [Prerequisites](#prerequisites)
  - [Build](#build)
  - [Basic Usage](#basic-usage)
  - [Troubleshooting](#troubleshooting)
- [Roadmap](#roadmap)
- [Long-Term Research](#long-term-research)
- [Glossary](#glossary)
- [License & Usage](#license--usage)
- [Contact](#contact)

---

## Project Status

| Area | Status | Notes |
| --- | --- | --- |
| Core (`Engine/RoxCore`) | Working / Active | App lifecycle (`RoxApp`), input, logging, math (`RoxRay`, `RoxAabb`, `RoxQuaternion`, `RoxFrustum`), memory utilities, asset formats, and composite VFS (`RoxCompositeResourcesProvider`, `RoxFileResourcesProvider`, `RoxMemoryResourcesProvider`). |
| Graphics (`Engine/RoxGraphics`) | Working / Active | `IRoxRenderAPI` + OpenGL backend (bundled `glad`), `RoxFBO`, `RoxDebugDraw`, and `RoxScene` (meshes, skeletal animation, AABBs, triangle raycasting, materials, cameras, particles, post-processing). |
| Windows desktop (Win32) | Working | Native Win32 platform adapter (`RoxWindowsAdapter`). Verified in GitHub Actions CI (Debug & Release). |
| Linux desktop (X11 / GLX) | Working | Native X11/GLX platform adapter (`RoxLinuxAdapter`). Verified in GitHub Actions CI on Ubuntu 24.04 (Debug & Release). |
| macOS / iOS / Android / WebAssembly | Deferred | Early CMake scaffolding exists; current focus is frozen on Windows and Linux Desktop (OpenGL 3.3). |
| Gameplay framework (`RoxWorld`) | Planned | Component-based entity/archetype layer, fixed-timestep loop, JSON scene loader/serializer, and event bus. |
| Physics (`RoxPhysics`) | Planned | Backend-agnostic `IRoxPhysicsWorld` interface with Jolt Physics and Null/headless backends. |
| Permaweb & Ledger (`RoxNet`, `RoxChain`) | Planned | `IRoxContentStore` (`ArweaveResourcesProvider` + local cache) and async `IRoxLedger` (Mock, Arweave/AO, Solana, Ethereum L2). |
| Sandbox Editor (`RoxEditorCore`, `RoxEditorUI`) | Concept / Planned | Pure C++17 editor core with a thin Dear ImGui + ImGuizmo presentation shell. |
| P2P networking, anonymity networks, ZKPs | Long-Term Research | Outside current active scope; see [Long-Term Research](#long-term-research). |

---

## Current Focus & Goal

Rather than promising every Web3 primitive at once, active development is focused on a concrete, shippable engine architecture built around four pillars:

1. **Solid Desktop Runtime:** Keep Windows (Win32) and Linux (X11/GLX) OpenGL 3.3 builds green in CI, add a fixed-timestep simulation loop, and introduce a glTF asset import path.
2. **Composable World & Swappable Physics:** Build a lightweight component-based `RoxWorld` framework and a backend-agnostic `RoxPhysics` interface (`IRoxPhysicsWorld`) backed by **Jolt Physics** and a headless **Null** backend verified by shared conformance tests.
3. **Permaweb-Native Content & Chain-Agnostic Ownership:** Chain an `ArweaveResourcesProvider` into the existing `RoxCompositeResourcesProvider` so scenes and asset templates resolve cleanly via `ar://<txId>` with local disk caching and `sha256` verification, while `IRoxLedger` handles non-blocking ownership claims across **Arweave/AO**, **Solana**, or **Ethereum L2** backends (with a local `MockLedger` for offline development).
4. **Decoupled Sandbox Editor:** Separate pure C++17 editor state, undo/redo commands, ray-picked selection, and JSON scene serialization (`RoxEditorCore`) from a thin **Dear ImGui + ImGuizmo** viewport shell (`RoxEditorUI`).

---

## Architecture Overview

### Layered Module Architecture

Rox-Engine follows a strict layered dependency model where every dependency points downward and swappable backends implement pure engine interfaces:

```mermaid
flowchart TB
    subgraph Apps["Applications (Top Layer)"]
        GameApp["Game / Runtime App"]
        RoxEditorApp["RoxEditor App"]
    end

    subgraph Backends["Swappable Backends (Third-Party Isolated)"]
        JoltBackend["RoxPhysicsJolt (Jolt Physics)"]
        NullBackend["RoxPhysicsNull (Headless / Tests)"]
        ArweaveStore["ArweaveContentStore (ar:// + Disk Cache)"]
        LedgerBackends["Ledger Backends (Mock / Arweave AO / Solana / Ethereum L2)"]
    end

    subgraph Editor["Editor Layer (Planned)"]
        RoxEditorUI["RoxEditorUI (Thin Dear ImGui + ImGuizmo Shell)"]
        RoxEditorCore["RoxEditorCore (Pure C++17: Context, Commands, Serializer)"]
        RoxEditorUI --> RoxEditorCore
    end

    subgraph Framework["Framework Layer (Planned)"]
        RoxWorld["RoxWorld (Components, Prefabs, Fixed-Timestep Systems, Event Bus)"]
    end

    subgraph Services["Service Interfaces (Planned)"]
        RoxPhysics["RoxPhysics (IRoxPhysicsWorld + Opaque Handles)"]
        RoxChain["RoxChain (IRoxContentStore, IRoxLedger)"]
        RoxNet["RoxNet (HTTP Client)"]
        RoxAudio["RoxAudio (Optional Audio Interface)"]
        RoxChain --> RoxNet
    end

    subgraph Foundation["Existing Engine Foundation"]
        RoxGraphics["RoxGraphics (IRoxRenderAPI, OpenGL, RoxScene, RoxFBO, RoxDebugDraw)"]
        RoxCore["RoxCore (RoxApp, Win32/X11, RoxMath, RoxInput, RoxResources VFS, RoxMemory)"]
        RoxGraphics --> RoxCore
    end

    GameApp --> RoxWorld
    RoxEditorApp --> RoxEditorUI
    RoxEditorUI --> RoxGraphics
    RoxEditorCore --> RoxWorld

    RoxWorld --> RoxPhysics
    RoxWorld --> RoxChain
    RoxWorld --> RoxAudio
    RoxWorld --> RoxGraphics

    RoxPhysics --> RoxCore
    RoxNet --> RoxCore
    RoxAudio --> RoxCore

    JoltBackend -.->|implements| RoxPhysics
    NullBackend -.->|implements| RoxPhysics
    ArweaveStore -.->|implements| RoxChain
    ArweaveStore -.->|plugs into VFS| RoxCore
    LedgerBackends -.->|implements| RoxChain
```

### Architectural Principles

1. **Strict one-way dependencies:** `RoxCore` depends on nothing else in the engine. Game/runtime applications never link editor targets.
2. **Backend isolation:** Third-party headers (Jolt Physics, HTTP/RPC libraries, Dear ImGui) are restricted strictly to backend or UI targets. Public engine interfaces expose only `RoxMath` types, plain structs, and opaque handles (`BodyHandle`, `CharacterHandle`).
3. **Composition over deep inheritance:** `RoxWorld` builds entities and prefabs from composable components rather than rigid C++ class hierarchies, communicating across systems via a lightweight event bus so simulation code never calls network or ledger code directly.
4. **Offline-first operation:** Local disk caches, `sha256` manifest verification, local asset fallbacks, and a `MockLedger` ensure applications and tests run reliably without network or devnet availability.
5. **No private keys in the native client:** Content reads use standard HTTPS against Arweave gateways. Ownership writes run asynchronously behind `IRoxLedger` (via a local mock or an external relayer/oracle service), keeping wallet key management out of the C++ client and avoiding frame hitches on chain finality.

### Permaweb Content & Async Ownership Flow

Asset loading and on-chain ownership are intentionally separated into two distinct paths: **content-addressed reads** from Arweave and **non-blocking writes** through a chain-agnostic ledger adapter.

```mermaid
sequenceDiagram
    participant App as Runtime (RoxWorld)
    participant VFS as RoxResources VFS + ArweaveProvider
    participant Cache as Local Disk Cache
    participant Arweave as Arweave Gateway
    participant Ledger as IRoxLedger (Mock / Oracle)
    participant Chain as Arweave AO / Solana / EVM L2

    Note over App,Arweave: Content-Addressed Scene & Asset Read Path
    App->>VFS: Request scene manifest or template (ar://{txId})
    VFS->>Cache: Check cached immutable blob by txId
    alt Cache Hit
        Cache-->>VFS: Return cached bytes immediately
    else Cache Miss
        VFS->>Arweave: HTTPS GET /{txId}
        Arweave-->>VFS: Immutable JSON manifest / asset data
        VFS->>Cache: Store immutable copy by txId
    end
    VFS-->>App: Verified payload (sha256 checked against manifest)
    App->>App: Instantiate entities, meshes, and physics bodies

    Note over App,Chain: Asynchronous Asset Ownership Write Path
    App->>Ledger: requestClaim(playerAddress, templateTxId, metadata)
    alt Offline / Local Dev (MockLedger)
        Ledger-->>App: Immediate local claim receipt (Mock tokenId)
    else On-Chain Backend
        Ledger->>Chain: Submit claim / mint tx (metadata URI = ar://{templateTxId})
        Chain-->>Ledger: Confirmed ledgerTokenId + claimTxSignature
        Ledger-->>App: Async pollClaim() → OwnershipState::Owned
    end
```

### Planned Subsystems

#### Gameplay Framework (`RoxWorld`)
- **Component-based world & prefabs:** Entities are identified by generational IDs (`EntityId`) with stable GUIDs for serialization and composed from plain data components (`Transform`, `MeshRenderer`, `PhysicsBody`, `Interactable`, and custom application components).
- **Single source of truth for transforms:** `RoxWorld` owns authoritative entity transforms; `RoxPhysics` updates dynamic and character transforms on fixed timesteps, and the render pass syncs them to `RoxScene::RoxMesh`.
- **Fixed-timestep loop & event bus:** Simulation steps run on a fixed-dt accumulator decoupled from variable frame rates, while systems communicate through an event bus to keep gameplay logic independent of networking and ledger adapters.

#### Pluggable Physics (`RoxPhysics`)
- **Minimal `IRoxPhysicsWorld` contract:** Exposes static/kinematic/dynamic bodies, capsule character movement, trigger volumes, raycast and sphere-overlap queries, main-thread-safe buffered contact events (`drainContactEvents`), and debug draw routed through `RoxDebugDraw`.
- **Backends:** **Jolt Physics** (C++17, MIT, including `CharacterVirtual`) as the primary backend, alongside a lightweight **Null / Simple** backend for headless tests and verifying interface decoupling via a shared conformance suite.

#### Permaweb Content & Ledger (`RoxNet` + `RoxChain`)
- **Content store (`IRoxContentStore`):** Wraps HTTPS fetching behind an `ArweaveResourcesProvider` chained into the existing `RoxCompositeResourcesProvider` (`Disk Cache → Arweave Gateway → Local Fallback`). Supports JSON scene manifests with `sha256` verification of referenced assets. Uploading/publishing stays in external tooling (`tools/rox-publish`), keeping the runtime read-only for content.
- **Ownership ledger (`IRoxLedger`):** Cleanly separates immutable **Asset Templates** (`templateTxId` stored on Arweave) from runtime **Owned Instances** (`ledgerTokenId`, `claimTxSignature`, and `OwnershipState`: `Unclaimed`, `PendingClaim`, `Owned`, `Failed`). Because `IRoxLedger` is an interface, backends for **Arweave/AO**, **Solana**, **Ethereum L2s**, or local **`MockLedger`** can be selected at startup without touching game or world code.

---

## Sandbox Editor

The planned **Rox Sandbox Editor** is split into two strictly decoupled layers:

- **`RoxEditorCore` (pure C++17, zero UI headers):** Owns the active `EditorContext` / `WorldScene`, selection state and viewport ray-picking (reusing existing `RoxMath::RoxRay` and `RoxScene` raycasting), a Command-pattern undo/redo stack, play-in-editor state snapshot/restore, JSON scene serialization (shared with the runtime), and publishing hooks for Arweave manifests. Designed to run headless unit tests without a window or UI toolkit.
- **`RoxEditorUI` (thin presentation shell):** Built on **Dear ImGui** (docking) and **ImGuizmo**, rendering the live 3D scene via `RoxFBO` inside an interactive viewport alongside Hierarchy, Inspector, Asset Browser, and Console panels.

The image below is a **design preview** of the planned Sandbox Editor workspace:

![Sandbox Editor Design Preview](docs/sandbox-ui.png)

---

## Repository Layout

```text
rox-engine/
├── CMakeLists.txt              # Top-level CMake build configuration (C++17)
├── .github/workflows/ci.yml    # GitHub Actions CI (Ubuntu 24.04 & Windows, Debug / Release)
├── Dependencies/               # Third-party libraries (currently glad; planned: Jolt, ImGui, JSON)
├── Engine/
│   ├── rox_engine.h/.cpp       # Top-level rox_engine shared library target
│   ├── RoxCore/                # (Existing) RoxApp (Win32/X11), Input, Logger, Math, Memory, Resources VFS, Formats, System
│   ├── RoxGraphics/            # (Existing) RoxRender (OpenGL, FBO, DebugDraw) and RoxScene (meshes, ray picking, particles)
│   ├── RoxPhysics/             # (Planned) IRoxPhysicsWorld + Jolt / Null backends
│   ├── RoxNet/                 # (Planned) HTTP client abstraction
│   ├── RoxChain/               # (Planned) IRoxContentStore (Arweave + cache) & IRoxLedger (Mock / AO / Solana / EVM L2)
│   ├── RoxWorld/               # (Planned) Component-based world, prefabs, fixed-timestep systems, JSON scene loader
│   └── RoxAudio/               # (Optional / Planned) Audio abstraction
├── Editor/                     # (Planned) RoxEditorCore (pure C++17) + RoxEditorUI (Dear ImGui + ImGuizmo)
├── docs/                       # Documentation assets and design previews
├── tools/                      # Asset pipeline exporters, utilities, and planned glTF / Arweave publishing tools
├── LICENSE.md
└── README.md
```

---

## Getting Started

### Prerequisites

- **Operating System:** Windows 10+ (Win32) or Linux (X11/GLX, verified on Ubuntu 24.04).
- **Compiler:** C++17 compiler (MSVC 2019+, GCC 9+, or Clang 10+).
- **Build System:** [CMake](https://cmake.org/download/) 3.21 or higher.
- **Graphics & Windowing:** OpenGL-capable GPU/driver. The OpenGL loader (`glad`) is bundled in `Dependencies/`. On Linux, X11 development headers (`libx11-dev`) are required at compile time; OpenGL/GLX is loaded dynamically at runtime via `libGL.so.1`.

Install build prerequisites on Ubuntu / Debian:

```bash
sudo apt-get update
sudo apt-get install build-essential cmake git libx11-dev
```

### Build

```bash
git clone https://github.com/Torox-Labs/rox-engine.git
cd rox-engine

# 1. Configure (Debug or Release)
cmake -S . -B build -DCMAKE_BUILD_TYPE=Debug

# 2. Build
cmake --build build --parallel

# Optional: Release build
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release --parallel
```

Compiled static libraries and the `rox_engine` shared library are placed under `build/lib/<Config>/` (for example `build/lib/Debug/` or `build/lib/Release/`).

> [!NOTE]
> The repository does not use Git submodules, so no `git submodule` initialization step is required.

### Basic Usage

> [!WARNING]
> The engine API is evolving rapidly while `RoxWorld` and the service layers are under active design. For a working CMake sample using the current rendering and 3D ray-picking APIs, see [Torox-Labs/p2p-game-sample](https://github.com/Torox-Labs/p2p-game-sample) (`cube_test_cmake/`).

At the current foundation layer, an application derives from `RoxApp::RoxApp` and overrides its lifecycle callbacks:

```cpp
#include <RoxApp/RoxApp.h>
#include <RoxLogger/RoxLogger.h>
#include <RoxRender/RoxRender.h>

class MyApp : public RoxApp::RoxApp
{
private:
    bool onSplash() override
    {
        RoxRender::setClearColor(0.15f, 0.18f, 0.24f, 1.0f);
        RoxRender::clear(true, true);
        return true;
    }

    void onInit() override
    {
        // Load resources and initialize scene state
    }

    void onFrame(unsigned int dt) override
    {
        // Update simulation and render frame (`dt` is elapsed time in ms)
    }

    void onFree() override
    {
        // Release resources
    }
};

int main()
{
    MyApp app;
    RoxLogger::log() << "Starting Rox-Engine application\n";
    app.startWindowed(100, 100, 1280, 720, 0); // x, y, width, height, antialiasing
    return 0;
}
```

Check [`Engine/RoxCore/RoxApp/RoxApp.h`](Engine/RoxCore/RoxApp/RoxApp.h) for the full set of current lifecycle hooks (`onResize`, `onSuspend`, `onRestore`, etc.).

### Troubleshooting

| Problem | Fix |
| --- | --- |
| `Could NOT find X11` on Linux | Install X11 development headers: `sudo apt-get install libx11-dev`. |
| `CMake 3.21 or higher is required` | Upgrade CMake from [cmake.org](https://cmake.org/download/) (or `pip install cmake`). |
| `No CMAKE_CXX_COMPILER could be found` | Install `build-essential` on Linux, or "Desktop development with C++" in Visual Studio on Windows. |
| Build is slow | Use parallel compilation: `cmake --build build --parallel`. |
| Stale CMake cache or build errors | Remove the `build/` directory and re-run `cmake -S . -B build`. |

---

## Roadmap

Legend: `[x]` completed, `[ ]` planned or in progress.

### Stage 1: Core Runtime & Platform Foundation
- [x] Establish modular C++17 codebase and CMake build configuration (`RoxCore`, `RoxGraphics`).
- [x] Implement Windows (Win32) and Linux (X11/GLX) platform adapters.
- [x] Set up GitHub Actions CI across Ubuntu 24.04 and Windows (Debug & Release).
- [x] Build OpenGL rendering backend (`IRoxRenderAPI`), scene graph, skeletal animation, FBOs, debug draw, and 3D ray picking.
- [x] Implement composite virtual resource provider architecture (`RoxCompositeResourcesProvider`).
- [ ] Finalize open-source license transition (see [License & Usage](#license--usage)).

### Stage 2: World Framework & Swappable Physics
- [ ] Add a fixed-timestep simulation accumulator to the main update loop.
- [ ] Implement `RoxWorld` (component/archetype entity layer, JSON scene loader/serializer, and internal event bus).
- [ ] Implement `RoxPhysics` (`IRoxPhysicsWorld` interface, Jolt Physics backend, Null/headless backend, and shared conformance tests).
- [ ] Add a glTF asset import path alongside existing asset pipeline tools.

### Stage 3: Permaweb Content Pipeline & Async Ledger Layer
- [ ] Implement `RoxNet` HTTP client layer.
- [ ] Implement `RoxChain` content store (`IRoxContentStore`, `ArweaveResourcesProvider` chained with local disk cache, `sha256` manifest verification, and local fallback).
- [ ] Add `tools/rox-publish` for uploading scene manifests and asset templates to Arweave.
- [ ] Implement async `IRoxLedger` interface with local `MockLedger` and pluggable devnet backends (Arweave/AO, Solana, Ethereum L2).

### Stage 4: Sandbox Editor & Documentation
- [ ] Implement `RoxEditorCore` (pure C++17 document context, ray-picked selection, command-pattern undo/redo, play-in-editor snapshot/restore, JSON serialization, and headless tests).
- [ ] Implement `RoxEditorUI` (thin Dear ImGui + ImGuizmo shell over `RoxFBO`).
- [ ] Add optional `RoxAudio` abstraction.
- [ ] Expand API documentation, architecture guides, and developer tutorials.

---

## Long-Term Research

The following areas remain part of Torox-Labs' long-term vision but are **explicitly outside current active development** so the core engine, permaweb content pipeline, and editor can be delivered cleanly first:

- **Peer-to-Peer (P2P) Multiplayer Networking:** Decentralized state synchronization, NAT traversal, and server-less networking topologies.
- **Privacy & Anonymity Networks:** Experimental routing over networks such as Tor or I2P to reduce player metadata exposure.
- **Zero-Knowledge Proofs (ZKPs) & On-Chain Verification:** Moving beyond trusted relayer/oracle validation toward verifiable gameplay proofs and privacy-preserving asset verification.
- **Expanded Platform Targets:** Full platform support for macOS, iOS, Android, and WebAssembly beyond the current Windows and Linux desktop focus.

---

## Glossary

| Term | Meaning |
| --- | --- |
| **Fixed-timestep loop** | Running physics and simulation updates at a constant step size (e.g., 60 Hz) using a time accumulator, independent of display frame rate. |
| **OpenGL / `glad`** | Cross-platform graphics API (`OpenGL`) and the bundled runtime function loader (`glad`) used by `RoxRender`. |
| **Composite VFS** | Layered virtual file system (`RoxCompositeResourcesProvider`) that resolves asset paths across multiple providers in priority order (e.g., disk cache → Arweave → local files). |
| **Arweave / Permaweb (`txId`)** | Permanent, content-addressed storage network where immutable JSON manifests, meshes, and asset templates are referenced by transaction ID (`ar://<txId>`). |
| **Asset Template vs. Ledger Instance** | An immutable item/asset definition stored on Arweave (`templateTxId`) versus a specific player-owned instance minted asynchronously on a ledger (`ledgerTokenId`, `claimTxSignature`). |
| **Opaque Handle** | Lightweight numeric ID (e.g., `BodyHandle`, `CharacterHandle`) used across engine boundaries so third-party backend pointers never leak into gameplay code. |
| **Arweave/AO, Solana, Ethereum L2** | Target blockchain ecosystems supported behind the swappable `IRoxLedger` interface for on-chain asset ownership. |
| **ZKP (Zero-Knowledge Proof)** | Cryptographic proof that a statement is valid without revealing the underlying data (long-term research). |

---

## License & Usage

Rox-Engine is currently **All Rights Reserved** and is publicly visible for viewing and portfolio purposes only; no permission is granted to use, copy, modify, or distribute the source code. Please read [LICENSE.md](LICENSE.md) for the full notice.

> [!NOTE]
> An open-source license transition is planned as part of the upcoming foundations work. Until that transition is finalized, code contributions and pull requests cannot be accepted under an open license. Architectural feedback, bug reports, and questions are welcome via [GitHub Issues](https://github.com/Torox-Labs/rox-engine/issues).

---

## Contact

- **Email:** [support@torox.org](mailto:support@torox.org)
- **Website:** [torox.org](https://torox.org)
- **GitHub Issues:** [Submit an issue](https://github.com/Torox-Labs/rox-engine/issues)
