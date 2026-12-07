# LightLaunchpad 2.0 全面重构总体规划书

> 综合评审团队：**Astra 6.2 Ultra（前端视觉与产品）** × **M4 Max（Apple HIG 动效与极简体验）** × **Astra 6.2 Ultra（底层 C++/Win32/DX11/安全架构）**

## 1. 现状诊断与重构动因

| 痛点维度 | 当前真实债务 | 2.0 重构目标 |
| :--- | :--- | :--- |
| **主文件单体膨胀** | `LightLaunchpad.NativeUi.cpp` 达 **13,246 行**，含 80+ 全局 `g_*`、1,387 行废弃旧 Win32 Settings、7 套内联 Probe | 拆分为 `core / platform / render / features / ui`，`main.cpp <= 150 行`，无单文件 > 1,500 行 |
| **双轨脆弱构建** | 生产版靠 `prepare-host.ps1` 对主文件做 14 处字符串补丁；主线残留 7,856 行旧 `MaterialRenderer.cpp` + 489 KB 旧 shader | 收编 `liquidDX11` 为一等公民；CMake + Ninja + PCH + 离线 `fxc.exe` 预编译 Shader（摘除 `d3dcompiler`）；净删 **~23,200 行死代码** |
| **视觉管线三分裂** | Spotlight (DX11)、剪贴板 (静态抓屏 D2D)、Settings (实底 D2D)、连点器/倒计时 HUD (纯 GDI `RoundRect` 锯齿黑条) | 统一 **Liquid Glass 2.0 三级设计令牌** + `SharedGraphicsDevice` + `DCompGlassWindow`；彻底消灭 GDI 浮窗 |
| **交互密度失衡** | 7 套前缀需记忆、剪贴板行尾硬塞 5 个按钮、托盘 11 项、设置页 7 页 | **动态作用域胶囊 + `Tab` 二级动作面板 + 4 层显隐收敛 + 唯一灵动胶囊（Dynamic Pill）+ 设置收拢为 4 页** |
| **缺失跨平台密钥闭环** | 浏览器密码互不互通，QQ/邮箱/桌面软件无法自动识别保存与填充 | 落地纯原生 **DPAPI + AES-256-GCM 密钥库（Vault）+ 后台 MTA UIA 跨浏览器域名提取 + 防风控 Auto-Type** |

---

## 2. 前端视觉、空间动效与产品收敛设计（Astra 前端 × M4 Max 共识）

### 2.1 四层显隐收敛法则（拒绝变成迷你 PowerToys）
- **L0 隐形于无形**：内联计算/单位/进制、离线开发微工具（UUID/Base64/MD5/SHA256/JSON/高熵密码）、窗口分屏/置顶/透明、剪贴板智能上下文推荐（如剪贴板刚复制了 JSON/色值，唤起 Spotlight 直接浮现动作卡）。
- **L1 统一入口直达（Command Discovery + `Tab` 动作面板）**：
  - **动态作用域胶囊**：输入 `f ` / `w ` / `kill ` / `cb ` / `=` / `>` / `pw ` 自动折叠为语义彩色胶囊，按一次 `Backspace` 解绑；空输入时底部常驻可点击/`Ctrl+Tab` 切换的 Scope Dock；`>`/`=` 后显示 35% 透明度幽灵参数语法提示。
  - **统一 `Tab` 二级动作面板**：选中任意条目按 `Tab` 滑出 Liquid Glass 动作抽屉（例如窗口对象下收编分屏/置顶/透明度/结束进程；剪贴板行尾释放 90+ DIP，把贴图/OCR/队列/纯文本粘贴收拢进 `Tab` 同时保留 `F3`/`Shift+Enter` 快捷键）。
- **L2 独立轻量视图**：将 `InputStats`（多维键鼠热力图与 64×36 空间热图）从设置中心剥离为独立战报面板；**SettingsStudio 从 7 页精简为 4 页**（通用与唤醒 / 材质与布局（光学 4 滑块折入 `Optics Lab` 抽屉） / 能力与密钥 / 目录与数据）；托盘菜单从 11 项砍回 5 项。
- **L3 唯一「灵动胶囊（Dynamic Pill）」**：
  - 合并防休眠、连点器、番茄倒计时、F3 贴图计数以及 **Vault 登录后询问保存** 为屏幕顶部居中唯一物理实体。
  - **默认全穿透（`WS_EX_TRANSPARENT`）绝不挡标签页**；非连点态下鼠标悬停 `220ms` 弹性展开控制卡（连点激活态锁定强制穿透防自锁，仅 `Ctrl+Alt+D` 急停）。

### 2.2 统一视觉令牌与弹簧物理引擎
- **Liquid Glass 2.0 三级令牌**：Tier 0 壳层（`16 DIP` 圆角 + 对角高光边）、Tier 1 卡片（`10 DIP`）、Tier 2 胶囊/HUD（`6 DIP` / `H/2` + 等宽数字 `Tabular Figures` 杜绝倒计时/CPS 跳动）。
- **解析解弹簧 `SpringSolver`**（替代固定时长 Tween，支持中途打断速度连续）：
  - `Buoyant (0.32s, 0.82)`：浮窗入场/退场
  - `Snappy (0.20s, 0.88)`：选中框滑行、灵动胶囊形变、Spotlight↔剪贴板同源变形、F3 贴图零闪烁缩放
  - `Tactile (0.18s, 0.72)`：光学按压与越界回弹
- **三类空间锚点（`AnchorSolver`）**：Spotlight 默认指针偏移微调至更护眼的 `36%`（保留可调）；上下文作业型（剪贴板/Vault 建议卡）优先锚定 UIA 光标/输入框正下方 `6 DIP` 并自动边缘翻转；灵动胶囊固定顶部安全槽。

---

## 3. 底层架构与安全密钥库（Vault）技术蓝图（Astra 系统总监对齐）

### 3.1 模块化目录与解耦
- **5 大域拆分**：`src/core`（`AppContext`、`SettingsModel`、`CommandRegistry`、`HotkeyManager`）、`src/platform`（`SingleInstanceIpc`、`TrayIconController`、`TextInputMethod`、`ShellBroker`）、`src/render`（`SharedGraphicsDevice`、`DCompGlassWindow`、`LiquidDx11Renderer`）、`src/features`（`catalog`、`search_providers`、`clipboard`、`quicktools`、`stats`、`vault`）、`src/ui`（`MainHostWindow`、`SettingsStudio`）。
- **7 套测试 Probe 彻底剥离**：迁至 `tests/probes/`，由 `-DLLP_ENABLE_PROBES=OFF` 在 Release 中零体积编译。

### 3.2 双层统一渲染管线
- **Tier-A 主聚焦窗**：独立 Worker 线程运行 `LiquidDx11Renderer`（保持 60Hz `P95 <= 16.7ms`，隐藏 15s 回落 ~17.5 MiB）。
- **Tier-B 共享玻璃基座**：UI 线程唯一 `SharedGraphicsDevice`（共享 D3D11/D2D1Device/DWrite/DComp/WIC + TextFormat 池）+ `DCompGlassWindow`（`WS_EX_NOREDIRECTIONBITMAP` + DComp Flip SwapChain + Win11 System Acrylic），统一承载灵动胶囊、取色器（GPU 硬采样消除每帧 121 次 GDI 画刷）、F3 贴图、剪贴板、SettingsStudio 与 Vault 浮窗。

### 3.3 跨浏览器 / QQ / 邮箱 密钥库（Vault）安全架构
1. **信封加密 + 零元数据泄漏**：`BCryptGenRandom` 生成 256-bit DEK -> 默认 Windows DPAPI (`CryptProtectData` 用户 SID 绑定)，可选叠加主密码 PBKDF2-HMAC-SHA256 (310,000 次迭代) -> 整库 AES-256-GCM 加密写入 `vault.dat`（Header 入 AAD，原子写盘 + `.bak` 自愈）。
2. **内存取证防护**：禁用 `std::wstring` 存密码，使用 `SecureCharBuffer`（`SecureZeroMemory` + `CryptProtectMemory` 字段级内存混淆）；监听 `WTS_SESSION_LOCK` 锁屏与空闲超时即时擦除；Vault 浮窗强制开启 `WDA_EXCLUDEFROMCAPTURE` 录屏免疫。
3. **后台 MTA `IUIAutomation` 跨浏览器域名提取**：
   - 主线程事件钩子仅推入 120ms 防抖单槽队列，由后台 MTA 线程读取 Chrome / Edge / Firefox / Brave / 360 / Arc 地址栏（**严格跳过 `UIA_DocumentControlTypeId` 网页 DOM 防内存暴涨**，400ms 超时熔断）。
   - 内置 4 KB 公共后缀表提取 `eTLD+1` 根域名，同时按 `exactHost > eTLD+1` 分层排序；非浏览器客户端直接识别为 `app:QQ` / `app:Foxmail`。
4. **登录捕获与防风控 Auto-Type**：
   - 合规无键盘钩子：通过 UIA 密码框焦点 + 提交/跳转状态机触发；借壳顶部**灵动胶囊**下滑询问保存（6.5s 悬停暂停，全屏游戏/视频经 `SHQueryUserNotificationState` 自动熔断）；受保护控件（QQ 等）自动预填应用与账号，补填一次密码即永久入库。
   - 填充方式：默认 `KEYEVENTF_UNICODE` 彻底免疫中文 IME 干扰；QQ 自绘框支持降级关闭 IME + `KEYEVENTF_SCANCODE`；极端安全控件提供 10 秒自毁受保护剪贴板粘贴（带 `ExcludeClipboardContentFromMonitorProcessing`）。
   - **Focus Guard + 隐私互锁**：发键前微秒级校验前台窗口防漏敲进聊天框；填充与密码框聚焦期间自动触发 `InputStats::SetTransientSuppress(true)` 与剪贴板静默跳过。

---

## 4. 分阶段零回归执行路线图（Phase 1 → Phase 4）

| 阶段 | 核心交付 | 硬性验收门禁 |
| :--- | :--- | :--- |
| **Phase 1：统一构建与死代码清零** | 收编 `liquidDX11`、废除 `prepare-host.ps1`、建立 CMake+Ninja+PCH+离线 `fxc` Shader、删除 ~23,200 行死代码 | 单一构建命令产出 `<= 4.1 MB` EXE；60Hz `P95 <= 16.7ms`；隐藏内存 `< 20 MiB` |
| **Phase 2：巨兽拆包与命令总线** | 拆分 13,246 行主文件、消灭 80+ `g_*` 收口 `AppContext`、落地 `CommandRegistry` 与 `Tab` 动作面板基础 | `main.cpp <= 150 行`；无文件 `> 1,500 行`；增量编译 `< 2s`；全量单测绿 |
| **Phase 3：统一玻璃渲染与灵动胶囊** | 落地 `SharedGraphicsDevice` + `DCompGlassWindow` + `SpringSolver`；消灭所有 GDI HUD；上线唯一灵动胶囊 + 4 页设置中心 + 独立统计面板 | 0 GDI 泄漏；连续开关浮窗 50 次内存无爬坡；视觉实景截图零割裂 |
| **Phase 4：Vault 跨浏览器/QQ 密钥库** | 落地 DPAPI+GCM `VaultCrypto/Store` + MTA `BrowserDomainResolver` + `LoginDetector` + 防风控 `AutoTyper` + 隐私互锁 | 二进制 `<= 4.5 MB`；UIA 后台 CPU `< 0.5%`；Chrome/Edge/Firefox/QQ 实测通过且锁屏零明文残留 |
