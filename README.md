# picviewer

极简、超轻量的原生 C++20 + Qt6 多格式系统级查看器、标注工具与独立白板（Release 二进制约 570 KB）。

## 功能一览

- **独立启动 = 极简白板画图**：无参数启动直接进入白板画布，支持粘贴剪贴板图片继续编辑并保存为 PNG。
- **多格式原生查看**：
  - **图片与动图**：PNG / JPEG / WebP / GIF（播放、暂停、单帧标注）/ SVG / BMP / TIFF / ICO / TGA / AVIF（`libavif` 原生解码）
  - **3D 模型**：STL（ASCII / Binary）、3MF（多色材质与多部件装配变换，OpenGL 3.3 硬件渲染）
  - **PDF**：基于 `poppler-qt6` 高清翻页查看与单页标注
  - **Markdown**：默认渲染阅读（`md4c-html`，支持 GFM 表格/任务列表/代码块），支持「阅读 / 分屏 / 编辑」一键切换
  - **纯文本**：带行号边栏原地编辑
- **统一标注与保存规则**：
  - 任意视图按 `A`（或按 `T` 直达文字标注）进入标注层，支持画笔、荧光笔、直线、箭头、矩形、椭圆、文字、马赛克、步骤序号气泡、橡皮擦、裁剪、抓手、无限撤销/重做与剪贴板工作流。
  - **标注态 / 白板态按 `Ctrl+S`**：一律弹窗强制保存为无损 **PNG**（不覆盖原文件）。
  - **文本 / Markdown 普通编辑态按 `Ctrl+S`**：保持原格式直接原地保存。
- **默认暗色极简界面**（右上角一键切换深/浅色）。

## Arch Linux 依赖与一键编译安装

```bash
# 系统依赖（Arch Linux）
sudo pacman -S --needed cmake gcc pkgconf qt6-base qt6-svg qt6-imageformats poppler-qt6 libzip md4c libavif xdg-utils

# 编译、安装至 ~/.local/bin/picviewer 并注册为所有支持格式的默认打开程序
bash packaging/install.sh
```

## 常用快捷键

| 快捷键 | 功能 |
| :--- | :--- |
| `Ctrl+Z` / `Ctrl+Shift+Z` / `Ctrl+Y` | 撤销 / 重做（画布与文本编辑自动适配） |
| `Ctrl+S` / `Ctrl+Shift+S` | 保存 / 另存为（标注/白板强制弹窗存 PNG，文本原地保存） |
| `Ctrl+C`（非编辑态）/ `Ctrl+Shift+C` | 复制合成 PNG 到剪贴板 |
| `Ctrl+V`（非编辑态） | 粘贴剪贴板图片到画布 |
| `A` / `T` | 查看态进入标注 / 直接进入文字标注 |
| `P`/`B` `H` `L` `A` `R` `O` `T` `M` `N` `E` `C` `V` | 标注工具：画笔 / 荧光 / 直线 / 箭头 / 矩形 / 椭圆 / 文字 / 马赛克 / 序号 / 橡皮 / 裁剪 / 抓手 |
| `[` / `]` | 减小 / 增大画笔粗细 |
| `←` / `→`、`PgUp` / `PgDn` | 同目录切文件 / PDF 翻页 |
| `+` / `-` / `0` / `1` / `R` / `F` | 缩放 / 适应 / 1:1 / 旋转 / 隐藏工具栏 |
| `W` / `G` | 3D 线框模式 / 地面参考网格 |
| `Ctrl+O` / `Ctrl+N` / `Ctrl+W` / `Ctrl+Q` | 打开 / 新建白板 / 退出 |
