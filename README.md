# UE Codex Assistant

在 Unreal Engine 5.8 的 **AI Assistant** 窗口中使用 Codex。将内容浏览器里的资产拖进对话，让 Codex 读取当前资产，或通过编辑器的 Model Context Protocol（MCP）工具修改它。每位使用者用自己的 Codex 账号登录。

## 使用范围

| 场景 | 可做的事 |
| --- | --- |
| 蓝图 | 读取变量，新增布尔变量，编译并检查结果。可用操作取决于当前引擎的 EditorToolset。 |
| 材质 | 读取或修改 Two Sided 属性，在材质图中添加常量节点并读回结果。 |
| 其他资产 | 拖入后可把资产名、类型和路径传入对话。能编辑哪些内容，取决于当前编辑器为该资产类型提供的工具。 |
| 人工确认 | 连接本机 Codex 时通过编辑器确认。对话中可允许或拒绝工具请求、停止生成。支持编辑器事务的操作可在 UE 中撤销。 |

**适用环境**为 Windows x64、UE **5.8.4** 编辑器（已验证 BuildId **55116800**）。插件仅在编辑器中加载。打包游戏、PIE 运行时逻辑、macOS、Linux 和其他引擎版本均不在本版验证范围内。AI Assistant 使用 Epic 托管的网页，助手对话还需要连接 Codex 服务。将资产拖入对话并调用工具时，资产名称、路径及按需读取的内容可能进入模型上下文。

## 安装准备

- 本机的 UE 5.8.4，含 **Engine Source**、编辑器和可用的 Windows C++ 编译工具链。
- 有权访问的 Epic 官方 UnrealEngine 源码，版本 **5.9.0-preview-2**（提交 `2f66b3f91297f7ad9261f18a70c836fa5472d645`）。只用作组装输入，无需安装或构建 5.9 编辑器。[Epic 官方 GitHub 接入说明](https://www.unrealengine.com/en-US/ue-on-github)
- Python 3.9+、Git、Windows x64 Node.js 22（含 npm）和可使用 Codex 的账号。

这里提供适配层、启动器、锁定版本的 npm 依赖清单，以及从两版引擎组装插件的配方。Epic 提供的源码、图标和编辑器二进制由使用者从自己的引擎副本取得。组装工具核对输入文件哈希，版本不匹配时会提示具体文件。[Unreal Engine 许可协议](https://www.unrealengine.com/eula/unreal)

## 组装与编译

关闭目标编辑器，在本仓库根目录打开 PowerShell。把下面三个示例路径换成实际路径。前两个目录都应直接包含 **Engine** 子目录。

```powershell
$engine = 'D:\Engines\UE_5.8'
$donor = 'D:\Sources\UnrealEngine-5.9.0-preview-2'
$project = 'D:\Projects\Example\Example.uproject'
$plugin = Join-Path (Split-Path -LiteralPath $project) 'Plugins\AIAssistant'
python .\assemble.py --engine "$engine" --donor "$donor" --output "$plugin"
```

组装器只写入新目录。如目标项目已有同名插件，请先备份并移走原目录，或先在空白工程中验证。组装成功后，在同一个 PowerShell 中编译。下例适用于蓝图工程；自有 C++ 编辑器目标的工程可将 UnrealEditor 换成工程的编辑器目标名，例如 ExampleEditor。

```powershell
& "$engine\Engine\Build\BatchFiles\Build.bat" UnrealEditor Win64 Development "-Project=$project" -Module=AIAssistant -NoHotReloadFromIDE
```

插件依赖引擎随附的 EditorToolset、ToolsetRegistry、ModelContextProtocol、PythonScriptPlugin 和 EditorScriptingUtilities。若工程显式禁用了其中某项，请先检查项目插件设置。

## 启动和使用

```powershell
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .\Open-Editor.ps1 -ProjectFile "$project" -EngineRoot "$engine"
```

1. 首次启动会安装锁定版本的 Codex ACP 适配器（2.13.0）。如需登录，按浏览器提示用自己的账号授权。依赖缓存在当前 Windows 用户目录。
2. 编辑器打开后按 **Alt + F1**，选择 **Codex** 并确认连接。启动器为本次编辑器分配本机回环端口，资产工具指向当前实例。
3. 从内容浏览器把一份测试蓝图拖进窗口，等资产名出现。先发送 **请列出这个蓝图的资产路径和已有变量**，核对目标。
4. 再发送 **请新增布尔变量 bExample，默认值为 false，编译并报告结果，先留给我检查和保存**。按提示确认工具操作，然后在蓝图编辑器的 **我的蓝图 → 变量** 中核对，决定是否保存。

**材质示例**：拖入材质副本，要求读取 Two Sided，开启后再次读取。核对材质编辑器中的实际属性，也可以用 **编辑 → 撤销** 验证还原。修改资产、保存文件和提交版本控制由使用者分别决定。

## 验证与排错

| 现象 | 检查方法 |
| --- | --- |
| 组装提示 Source version mismatch | 核对 5.8.4 安装和 5.9 源码提交，确认对应源码文件没有本地修改。 |
| 缺少模块或 BuildId 不匹配 | 用目标项目实际使用的引擎重新编译，再通过同一引擎启动。 |
| 窗口中没有 Codex | 用上面的启动器重新打开工程，确认 npm 安装和登录成功，并等待 Epic 助手页加载。 |
| 能对话，但无法修改资产 | 确认选中了 Codex，窗口里显示正确资产，工具请求已获准。先要求读回属性，再判断写入结果。 |

给启动命令末尾加 `-CheckOnly` 可以只检查引擎、模块、适配器和登录状态。已登录时加 `-SmokeTest` 会启动编辑器，运行窗口拖放测试并退出。测试使用引擎自带的 Cube，报告写入工程的 `Saved/CodexSmoke`。
