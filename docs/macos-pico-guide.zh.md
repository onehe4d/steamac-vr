# 在 macOS 上用 Pico 4 玩 Steamac VR（含全身追踪）

这是一份面向普通用户的逐步指南：在 Mac 上以无线方式用 **Pico 4** 玩 **VRChat**，并支持 **Pico 体感追踪器（Pico Motion
Trackers）** 带来的**全身追踪（FBT）**和**手势追踪**。

你不需要了解 Linux、虚拟机或 SteamVR —— 这些都是由应用自动完成的。先看清单，然后按顺序完成每一步。

> **这是开发者版本。** 它使用 ad hoc 签名（未经 Apple 公证），所以 macOS 第一次启动时会要求你确认。它没有自动
> 更新：要升级就下载新的 release，并重复第一部分。

下载：<https://github.com/onehe4d/steamac-vr/releases>

---

## 你需要准备

- **Apple 芯片 Mac**（M1 或更新），macOS 15 或更新。内存至少 16 GB，24 GB 以上体验明显更好。
- **Pico 4 / Pico 4 Pro / Pico 4 Ultra** 头显。
- **Pico 体感追踪器**（Pico Motion Trackers）：两个可追踪双脚；*Waist*（腰部）版本可加腰部。更多追踪器
  （Pico 4 Ultra 最多五个）可加胸部、膝盖或手肘。
- **5 GHz Wi-Fi**，Mac 和头显在同一网络。Mac 用网线更好。
- **Steam 账号**和 **VRChat**（免费）—— 应用会在自带的小型 Linux 系统里安装 Steam。
- Mac 上约 **15 GB** 空闲空间（系统镜像），外加系统内 VRChat 的约 8 GB。

---

## 第一部分 —— 在 Mac 上安装应用

1. 从 release 页面下载最新的 **.dmg** 并打开。
2. 把 **FX Steam Launcher** 拖进 **Applications（应用程序）**，然后打开它。
3. **第一次启动会被 macOS 拦截**（版本未公证）：
   - 右键（或 Control 点按）应用 → **打开** → 再次 **打开**，**或者**
   - *系统设置 → 隐私与安全性*，向下滚动，点 **仍要打开（Open Anyway）**，**或者**
   - 在终端执行：`xattr -dr com.apple.quarantine "/Applications/FX Steam Launcher.app"`
4. 当 macOS 询问时，允许 **本地网络（Local Network）**（头显通过 Wi‑Fi 连接）和 **麦克风**。
5. 打开应用设置：
   - **Settings → Advanced → Memory：10 GB**（不要选 *Automatic*）。实测比 12 GB 更流畅。
   - **Settings → Advanced → Graphics path：DXMT**（VR 需要它）。
6. 打开 **Settings → VR**，设置：
   - **VR (experimental)**：开
   - **Let new headsets ask to pair**：开（第一次连接需要）
   - **Preset：Custom**
   - **Render resolution（渲染分辨率）：70 %**
   - **Upscaler：Bilinear（双线性）**（VRChat 运行时 MetalFX 每帧要多花 12–15 ms GPU 时间）
   - **Sharpening（锐化）：0 %**（由头显端锐化，见第四部分）
   - **Codec：Automatic**（HEVC）
   - **Bitrate（比特率）：50 Mbit/s**
   - **Game audio in the headset（头显内游戏声音）**：开
7. 启动虚拟机（大按钮）。第一次启动要几分钟，它会创建系统镜像。
8. 进入系统后：登录 Steam，然后在 Steam 商店安装 **VRChat**（免费）。

---

## 第二部分 —— 在 Pico 上安装 WiVRn

Mac 只使用 **26.11 版**的 WiVRn 协议 —— 头显上的应用必须正好是这个版本。

1. 在 Pico 上开启开发者模式：*设置 → 通用 → 关于*，连续点按软件版本号，或在电脑上使用 Pico 开发者中心。
2. 从 <https://github.com/WiVRn/WiVRn/releases/tag/v26.11> 下载 **WiVRn v26.11**（`WiVRn-release.apk`）。
3. 用 **SideQuest**（把 APK 拖进 SideQuest 的安装框）或 `adb install WiVRn-release.apk` 安装到头显。
4. 之后**不要**更新 WiVRn。版本不对会显示 *"server version not suitable"* 并拒绝连接。

---

## 第三部分 —— 在 Pico 上设置全身追踪

1. 在 Pico 设置里配对 **Pico 体感追踪器**（*运动追踪 / 追踪器*），并佩戴：两只脚各一个，如果有 *Waist* 就戴在腰部。
2. 按 Pico 的提示校准（站直不动，然后按屏幕步骤操作）。
3. 确认全身追踪可用：打开 **WiVRn → 设置**。只有在头显报告支持全身追踪时，才会出现 **Body tracking** 开关。
   如果没有，请更新 Pico 系统，并确认追踪器已配对且处于开启状态。

> 在 Pico 4 或 Pico 4 Pro 上，追踪器主要提供**双脚**，腰部由头显估算。Pico 4 Ultra 配合更多追踪器可获得更完整的
> 身体。无论哪种情况，VRChat 收到的都是带角色的普通 SteamVR 追踪器（腰部、左脚、右脚……），并由 VRChat 自己校准。

---

## 第四部分 —— 连接头显

1. 确认应用正在运行且已开启 **VR**（第一部分第 6 步）。VR 面板会显示服务器名称和 PIN。
2. 在 Pico 上启动 **WiVRn**。列表里会出现你的 Mac（以 Mac 的名字命名）。点它。
3. 第一次会要求输入 **6 位 PIN** —— 它显示在应用的 VR 面板上。输入后头显会被记住，以后不再询问。
4. **开始玩之前**，先改 WiVRn 设置（需要先断开连接 —— 串流过程中这些设置是灰色的）：
   - **Video → Hand tracking（手势追踪）：开**
   - **Body tracking（全身追踪）：开**
   - **Virtual body trackers（虚拟身体追踪器）**：勾选需要的部位（Waist 腰部、Left foot 左脚、Right foot 右脚，
     如果追踪器覆盖，还可选 Chest 胸部、膝盖、手肘）
   - **Streaming → Foveated encoding：30 %**（这是串流分辨率；百分比越低画面越清晰）
   - **Bitrate：50**
   - **Post-processing → Sharpening（锐化）：Normal**（头显端对最终画面锐化，不占 Mac 性能）
5. 重新连接。

---

## 第五部分 —— 玩 VRChat

1. 在虚拟机里：**Steam → VRChat → Play**，选择 **VR 模式**。
2. 等 VRChat 载入主世界；放开手柄，试试手 —— 手指应该会动。检查方式：*主菜单 → Settings → Controls →
   **Accurate** hands*。捏合时指尖应当相触。
3. **全身追踪**：打开 **Action Menu**，点 **Calibrate FBT**。会出现小球显示 VRChat 看到的追踪器位置；把它们与身体
   对齐（通常：脚放在地面标记上，腰部对齐髋部），然后同时扣下两个扳机确认。之后头像就会跟随你的腿和腰。
4. 如果 VRChat 没有 *Calibrate FBT*，说明它没有看到追踪器：检查第三部分和第四部分的 *Virtual body trackers* 勾选。

---

## 第六部分 —— 保持流畅

- 头显保持在 **72 Hz**。在这个分辨率下 90 Hz 超出 Mac 编码器能力。
- 串流不要高于 **Foveated encoding 30 %**（约为头显分辨率的 70 %）：此时编码器约用 11.5 ms，预算只有 13.9 ms。
- **Render resolution（渲染分辨率）保持 70 %**，让游戏正好绘制串流所需的像素。
- 开玩前关闭 Mac 上的其他应用，尤其是浏览器 —— Mac 的内存要留给虚拟机。
- 无风扇的 Mac 几分钟后可能降帧（发热）。用支架或风扇会好一些。

---

## 遇到问题时

| 现象 | 处理 |
|---|---|
| macOS 不打开应用 | 右键 → **打开**，或 *系统设置 → 隐私与安全性 → 仍要打开* |
| WiVRn 列表里没有 Mac | 同一 Wi‑Fi？5 GHz？给应用允许 **本地网络**；在头显上重启 WiVRn |
| **"Server version not suitable"** | WiVRn 不是 **v26.11**。按第二部分安装 v26.11 |
| 每次都要输 PIN | 在应用 VR 面板打开 **Let new headsets ask to pair** |
| 黑屏或画面卡住 | 等 10–20 秒（世界载入）；检查头显电量；查看日志 `~/Library/Logs/es.fxgam.steamac/steamac-vrhost.log` |
| 手势不追踪 | WiVRn 的 **Hand tracking** 打开；放下手柄；在头显上允许手势追踪 |
| WiVRn 里没有 **Body tracking** 开关 | Pico 系统太旧或追踪器未配对：配对并校准，更新 Pico 系统 |
| VRChat 没检测到 FBT | 打开 **Body tracking**，勾选 **Virtual body trackers**，然后在 VRChat 里 **Calibrate FBT** |
| 画面有马赛克或卡顿 | **Bitrate** 降到 40，Foveation 保持 30 %，关闭 Mac 上其他应用 |
| 几分钟后帧率很低 | 发热：给 Mac 降温，**Render resolution** 降到 60 % |

日志：`~/Library/Logs/es.fxgam.steamac/steamac-vrhost.log`（串流主机），以及应用自带的日志窗口。
问题反馈：<https://github.com/onehe4d/steamac-vr/issues>
