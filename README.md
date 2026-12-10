# ImGui-OverlayDX12

**OverlayDX12** is a lightweight transparent overlay framework for Windows, built with **DirectX 12**, **DirectComposition**, and **Dear ImGui**.
It creates an independent transparent overlay window that can follow a target application window, render ImGui interfaces, and dynamically switch between mouse click-through and interactive modes.

## Features
- **DirectX 12 Rendering** — Hardware-accelerated UI rendering using D3D12.
- **Transparent Overlay** — Independent transparent window using DirectComposition.
- **Target Window Tracking** — Automatically follows the position and size of the target window.
- **Mouse Click-Through** — Allows mouse input to pass through the overlay to underlying windows.
- **Interactive UI** — Dynamically switches between click-through and interactive modes based on ImGui input.
- **Frame Synchronization** — Uses D3D12 fences and frame latency synchronization.
- **Dear ImGui Integration** — Ready-to-use ImGui rendering and input handling.
## Requirements

- Windows
- DirectX 12 compatible GPU
- Visual Studio
- Windows SDK
- Dear ImGui

## Usage

```cpp
// Create an overlay attached to a target window
Overlay overlay(targetHwnd);

while (overlay.UpdateMsgAndRender())
{
    overlay.ImguiBegin("Overlay Menu");

    ImGui::Text("Hello, OverlayDX12!");

    overlay.ImguiEnd();
}
```

## Dependencies
- [Dear ImGui](https://github.com/ocornut/imgui)
- Direct3D 12
- DirectComposition
- DXGI
- Win32 API
---

# OverlayDX12（中文介绍）
**OverlayDX12** 是一个基于 **DirectX 12、DirectComposition 和 Dear ImGui** 开发的轻量级 Windows 透明 Overlay 框架。
项目通过创建独立的透明窗口实现 UI 渲染，支持跟随指定目标窗口、鼠标穿透以及交互模式动态切换。

## 功能特性
- **DirectX 12 渲染**：使用 D3D12 实现硬件加速 UI 渲染。
- **透明 Overlay 窗口**：通过 DirectComposition 创建独立透明窗口。
- **目标窗口跟随**：自动同步目标窗口的位置和尺寸。
- **鼠标穿透**：允许鼠标事件穿过 Overlay，传递给底层窗口。
- **交互式 UI**：根据 ImGui 的输入状态动态切换鼠标穿透和交互模式。
- **帧同步**：使用 D3D12 Fence 和帧延迟同步机制。
- **Dear ImGui 集成**：提供现成的 ImGui 渲染与输入处理接口。
## 依赖项目
- [Dear ImGui](https://github.com/ocornut/imgui)
- Direct3D 12
- DirectComposition
- DXGI
- Win32 API
