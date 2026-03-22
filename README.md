# Modular Mechanics Toolkit for Unreal Engine 5 [C++/Blueprints]

https://youtu.be/Q3blflcx8gA?si=wPoP40m_YXAX0cv0

## 🌟 Overview

The **Modular Mechanics Toolkit** is a highly optimized, AAA-quality interaction system built for Unreal Engine 5. It provides a seamless hybrid C++ and Blueprint architecture to solve complex gameplay math and data persistence challenges. This toolkit serves as a strong demonstration of performant геймплей-программирования, focus on tactile "game feel," and scalable world serialization.

*This code is provided for portfolio demonstration purposes under the MIT license. Commercial assets (meshes, audio) are excluded.*

## ⚙️ Core Technical Modules

### 1. Advanced Grid-Free Building System (C++)
A mathematical alternative to rigid grid mechanics.
* **Pivot-Agnostic Alignment:** C++ driven `SandboxBuildingComponent` uses relative transformation math, staggered offsets, and bounding box evaluations to calculate intelligent, continuous snap points dynamically.
* **Optimized Manipulation:** Features high-performance C++ functions like `RemovePieceUnderCrosshair` for instant geometry management.

### 2. Physics Grabber with Tactile "Juice" (C++)
Replaces standard Physics Handles with dynamic, weight-simulating interaction.
* **Haptic Simulation:** Implements inertial sway and lag based on camera rotation velocity, providing objects with convincing physical mass.
* **Feedback Loops:** `PhysicsGrabberComponent` manages a strain feedback threshold, auto-dropping objects if yanked behind cover or if the connection force is exceeded.

### 3. Sandbox World Manager (Persistent State) (C++)
A robust, massive-scale world save and load architecture.
* **C++ Serialization:** Utilizes custom C++ classes (`SandboxWorldManager`, `SandboxSaveGame`) for high-speed serialization of Class, Transform, and Identity data.
* **Data Asset Integration:** Designed for scalability, tracking thousands of dynamic objects via the `SandboxItemData` Data Asset framework.

### 4. Chaos Destruction Synergy
Engineered for compatibility with UE5's Chaos sub-system, utilizing `BPC_BuildThrowC4` for directional physical impulses on destructible Geometry Collections.

## 🛠 Project Structure & Technology

* **Language:** Hybrid (8 Performance-critical C++ Classes, 18 Workflow Blueprints)
* **Unreal Engine Version:** 5.7
* **System Requirements:** Win64
* **Input:** Full Enhanced Input System integration (1 Context, 14 Actions).


## 📝 License

This project is human-authored and human-verified. Code is licensed under the MIT License. See `LICENSE` for details.
