# 弧线实验室 · RALLY LAB

一款 Windows 单人第一人称增量乒乓游戏，使用 Unreal Engine 5.8.4 和原生 C++ 实现。

![正式包第一人称实机画面](Docs/Gameplay.png)

[8 秒实机演示](Docs/Gameplay.mp4)由自动测试球手操作，击球音效按这段球局的事件时间混入。

**开始游戏**　从 [v1.0.0 发布页](https://github.com/gelou8011/rally-lab/releases/tag/v1.0.0) 下载 `RallyLab-Win64.zip`，解压后打开 `RallyLab-Win64/RallyLab.exe`，按 Enter 开始第一份 60 秒训练合同。自行构建的版本位于 `Builds/Windows/RallyLab.exe`。

**第一球**　观察球在自己一侧落台。鼠标上下、左右移拍，拍面亮青时点左键。第一次训练可以把对面青色准星留在台心，先找准接球的时机。每次合法回球都赚训练币，打中琥珀色目标圈还有额外奖励。

| 操作 | 按键 |
| --- | --- |
| 移动近端球拍，挥拍 | 鼠标移动，左键 |
| 调整对面瞄准点 | A/D 左右，W/S 深浅 |
| 切换平击和上旋 | 右键 |
| 器材室，购买对应器材 | Tab，数字 1 / 2 / 3 |
| 暂停、继续 | P 或 Esc |
| 选择已解锁的合同 | 局外 Q / E |
| 开始、再来一轮 | Enter |
| 退出 | 在菜单、暂停或结算画面按 X |

依次完成累计 6 个合法回球、命中 3 个指定落区、同一回合连回 5 球三个合同。升级甜区胶皮更容易接球，回球分析仪提高每拍收益，自动陪练台每级每 12 秒产 1 币，单次离线最多结算 30 分钟。设备、余额、解锁、个人纪录和奖章自动保存在两个轮换的本地存档槽中。进行中的单局从发球开始重开。

## 打开和构建工程

UE 编辑器打开 `RallyLab.uproject` 后点击 Play 可开始训练。工程内含训练馆地图与六个原声音效资产。场馆、灯光、球拍和机器人由原生代码搭建。构建机使用 MSVC 14.44 和 Windows SDK 10.0.26100。

在工程目录使用 Windows PowerShell 执行以下命令。脚本会从 Epic Launcher 安装记录找到引擎，也接受 `-EngineRoot 'E:\ue\UE_5.8'`。

```powershell
powershell -ExecutionPolicy Bypass -File Tools/Rally.ps1 -Action Test
powershell -ExecutionPolicy Bypass -File Tools/Rally.ps1 -Action Play
powershell -ExecutionPolicy Bypass -File Tools/Rally.ps1 -Action Package
```

`Build` 只编译开发编辑器模块，`Editor` 编译并打开编辑器，`Package` 使用 Unreal Automation Tool 生成 Win64 Shipping 版。以上命令只在各自 PowerShell 进程使用指定执行策略。

## 验收与设计

两个纯 C++ 测试覆盖固定步长球路、可接范围、下网与出台、旋转、经济上限、时钟回拨与离线结算。成品接受 `-RallyVerify -RallyReportDir="绝对输出目录" -RenderOffScreen -windowed -ResX=1280 -ResY=720` 执行整局验收，创建独立的临时存档，跑完三个合同、升级和重载并输出结果及实机截图。

本次交付的 Windows Shipping 包经顶层启动器在 1920×1080 离屏运行，通过三个合同、购买和读档。另用 Python 3.12 标准库执行 `python Tools/Playtest.py`，在独立 Windows 桌面通过正常窗口输入取得首球 180 分、连击 ×1 和合同进度 1/6，并观察到右键切换拍法、Tab 进出器材室、P 暂停恢复和 X 退出。该桌面无法投递真实鼠标设备的相对位移，移拍灵敏度与新手学习时间仍待真人试玩。

[成品整局记录](Docs/QA/Shipping.txt) · [键鼠验收报告](Docs/QA/Input/result.json) · [首球实机截图](Docs/QA/Input/04-playing.png)

[开发规划与可调参数](Docs/Design.zh-CN.md) · [Epic 的 Unreal Engine 打包文档](https://dev.epicgames.com/documentation/en-us/unreal-engine/packaging-your-project?application_version=5.8)
