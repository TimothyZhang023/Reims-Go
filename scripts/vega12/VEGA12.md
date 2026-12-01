# Vega v12：单 Runtime 消融测试

固定基线：reims-vgpu master 3731afd9b13416a24f74ec27a90b3913aef2dcc0，metal2vulkan master 89fb4207967f7a354d3ae96b9d5f09d3ba852ad4（均在创建分支时确认）。v7 在用户 Windows 1002:1638 / 26.5.2 上可以运行；v11 可以开机但会死机，缩放窗口可能黑屏。v12 默认完整复现 v7 兼容策略，只有日志降噪、配置快照、独立 cache 和 stage key 命名空间不同。

在运行时 qemu/bin/ 下的 vega12.conf 设置 1（启用对应规避）或 0（恢复上游）。先关闭 VM，修改后重新启动 VM，不用重启 Windows、不用换 Runtime。脚本：
```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File .\set-vega12.ps1 -Preset v7
powershell -NoProfile -ExecutionPolicy Bypass -File .\set-vega12.ps1 -Disable staged_present
powershell -NoProfile -ExecutionPolicy Bypass -File .\set-vega12.ps1 -Show
```
每轮单项消融使用 -Preset v7 -Disable FEATURE，避免上一轮影响下一轮；确认可用后逐步组合关闭。-Preset v11 模拟 v11 的功能组合（GPU ID 范围沿用 v7，非逐字相同），-Preset all-noopt 仅保留 D3D11 + 三类编译规避，-Preset native 关闭全部规避（已知存在黑屏/Device Lost 风险，最后测试）。每项必须冷启动、登录、拖动窗口/改变分辨率、视频、观察至少数分钟；有黑屏、卡死、ERROR_DEVICE_LOST 则恢复 v7。QMP 探针仅截图触发，可以优先关闭。
配置按进程冻结，helper 继承同一 mask，stage key 包含 mask，持久 shader cache 每个 mask 单独目录。没有额外环境变量需要用户配置；非目标 GPU 忽略配置。缺失/无效文件回退 0x1ff 并记录错误，不会静默采用危险的全关闭。各配置初次编译可能慢，性能对比使用暖缓存。缓存目录每种 mask 按上游原容量限制管理，避免无意义地穷举 512 种组合。
初始消融顺序：qmp_probe → staged_present → storage_first → ordinary_shapes → shadow_reads → own_noopt → compute_noopt → graphics_noopt；D3D11 最后（已知独立 Device Lost 风险）。compute_noopt 同时控制 guest compute 与 helper，不能独立切换，否则 shader cache helper 可能产生不同的编译结果。
日志 marker: Issue #181 v12: active compatibility mask=0x...。
临时下游试验，非上游正式 PR。上游禁止永久 GPU ID 分流，消融完成后提炼结构性修复；不发布 stable。
