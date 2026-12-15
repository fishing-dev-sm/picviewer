#!/usr/bin/env python3
"""End-to-end verification suite for picviewer.

Runs the installed /home/sim/.local/bin/picviewer binary inside an isolated Xvfb
X11 display, exercises all supported file formats, annotation -> PNG save dialog
flow, whiteboard flow, plain-text in-place save flow, and xdg-mime default
file-association checks, producing repeatable screenshots and a JSON/Markdown
verification report.
"""

from __future__ import annotations

import json
import os
import shutil
import struct
import subprocess
import sys
import time
import zipfile
from pathlib import Path

from PIL import Image, ImageChops, ImageDraw

PROJECT_DIR = Path(__file__).resolve().parent.parent
FIXTURES_DIR = PROJECT_DIR / "tests" / "fixtures"
ARTIFACTS_DIR = PROJECT_DIR / "tests" / "artifacts"
BINARY = Path.home() / ".local" / "bin" / "picviewer"


def run_cmd(cmd: list[str], env: dict[str, str] | None = None, check: bool = True) -> subprocess.CompletedProcess:
    return subprocess.run(cmd, env=env, check=check, text=True, capture_output=True)


def generate_fixtures() -> dict[str, Path]:
    FIXTURES_DIR.mkdir(parents=True, exist_ok=True)
    ARTIFACTS_DIR.mkdir(parents=True, exist_ok=True)

    # 1. PNG
    png_path = FIXTURES_DIR / "sample.png"
    img = Image.new("RGB", (640, 400), (248, 250, 252))
    draw = ImageDraw.Draw(img)
    draw.rectangle([40, 40, 280, 220], fill=(37, 99, 235), outline=(15, 23, 42), width=4)
    draw.ellipse([340, 80, 580, 320], fill=(16, 185, 129), outline=(15, 23, 42), width=4)
    draw.polygon([(120, 350), (260, 250), (360, 360)], fill=(245, 158, 11))
    img.save(png_path, "PNG")

    # 2. SVG
    svg_path = FIXTURES_DIR / "sample.svg"
    svg_path.write_text(
        """<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 400 260">
  <rect width="400" height="260" rx="18" fill="#ffffff" stroke="#cbd5e1" stroke-width="4"/>
  <circle cx="110" cy="130" r="64" fill="#3b82f6" opacity="0.88"/>
  <rect x="200" y="66" width="140" height="128" rx="16" fill="#10b981" opacity="0.88"/>
  <text x="200" y="235" text-anchor="middle" font-size="22" font-family="sans-serif" fill="#0f172a">picviewer SVG Vector</text>
</svg>
""",
        encoding="utf-8",
    )

    # 3. Animated GIF (4 frames)
    gif_path = FIXTURES_DIR / "sample.gif"
    frames = []
    colors = [(239, 68, 68), (59, 130, 246), (16, 185, 129), (245, 158, 11)]
    for idx, col in enumerate(colors):
        fr = Image.new("RGB", (320, 220), (255, 255, 255))
        d = ImageDraw.Draw(fr)
        x = 30 + idx * 55
        d.ellipse([x, 60, x + 90, 150], fill=col, outline=(15, 23, 42), width=3)
        frames.append(fr)
    frames[0].save(gif_path, save_all=True, append_images=frames[1:], duration=180, loop=0)

    # 4. Binary STL (unit cube scaled to 40x30x25 mm)
    stl_path = FIXTURES_DIR / "sample_cube.stl"
    lx, ly, lz = 40.0, 30.0, 25.0
    v = [
        (0, 0, 0), (lx, 0, 0), (lx, ly, 0), (0, ly, 0),
        (0, 0, lz), (lx, 0, lz), (lx, ly, lz), (0, ly, lz),
    ]
    tris = [
        (0, 2, 1), (0, 3, 2),  # bottom
        (4, 5, 6), (4, 6, 7),  # top
        (0, 1, 5), (0, 5, 4),  # front
        (2, 3, 7), (2, 7, 6),  # back
        (1, 2, 6), (1, 6, 5),  # right
        (3, 0, 4), (3, 4, 7),  # left
    ]
    with open(stl_path, "wb") as f:
        header = b"picviewer e2e binary stl cube".ljust(80, b"\x00")
        f.write(header)
        f.write(struct.pack("<I", len(tris)))
        for i0, i1, i2 in tris:
            f.write(struct.pack("<3f", 0.0, 0.0, 0.0))
            for idx in (i0, i1, i2):
                f.write(struct.pack("<3f", *v[idx]))
            f.write(struct.pack("<H", 0))

    # 5. 3MF (valid multi-color pyramid/prism with basematerials & build transform)
    threemf_path = FIXTURES_DIR / "sample_colored.3mf"
    rels_xml = """<?xml version="1.0" encoding="UTF-8"?>
<Relationships xmlns="http://schemas.openxmlformats.org/package/2006/relationships">
  <Relationship Target="/3D/3dmodel.model" Id="rel0" Type="http://schemas.microsoft.com/3dmanufacturing/2013/01/3dmodel"/>
</Relationships>
"""
    model_xml = """<?xml version="1.0" encoding="UTF-8"?>
<model unit="millimeter" xmlns="http://schemas.microsoft.com/3dmanufacturing/core/2015/02">
  <resources>
    <basematerials id="1">
      <base name="Crimson" displaycolor="#E11D48"/>
      <base name="Cobalt" displaycolor="#2563EB"/>
      <base name="Emerald" displaycolor="#16A34A"/>
      <base name="Amber" displaycolor="#F59E0B"/>
    </basematerials>
    <object id="2" type="model" pid="1" pindex="0">
      <mesh>
        <vertices>
          <vertex x="0" y="0" z="0"/>
          <vertex x="40" y="0" z="0"/>
          <vertex x="40" y="40" z="0"/>
          <vertex x="0" y="40" z="0"/>
          <vertex x="20" y="20" z="35"/>
        </vertices>
        <triangles>
          <triangle v1="0" v2="2" v3="1" pid="1" p1="3"/>
          <triangle v1="0" v2="3" v3="2" pid="1" p1="3"/>
          <triangle v1="0" v2="1" v3="4" pid="1" p1="0"/>
          <triangle v1="1" v2="2" v3="4" pid="1" p1="1"/>
          <triangle v1="2" v2="3" v3="4" pid="1" p1="2"/>
          <triangle v1="3" v2="0" v3="4" pid="1" p1="3"/>
        </triangles>
      </mesh>
    </object>
  </resources>
  <build>
    <item objectid="2" transform="1 0 0 0 1 0 0 0 1 0 0 0"/>
  </build>
</model>
"""
    content_types = """<?xml version="1.0" encoding="UTF-8"?>
<Types xmlns="http://schemas.openxmlformats.org/package/2006/content-types">
  <Default Extension="rels" ContentType="application/vnd.openxmlformats-package.relationships+xml"/>
  <Default Extension="model" ContentType="application/vnd.ms-package.3dmanufacturing-3dmodel+xml"/>
</Types>
"""
    with zipfile.ZipFile(threemf_path, "w", compression=zipfile.ZIP_DEFLATED) as zf:
        zf.writestr("[Content_Types].xml", content_types)
        zf.writestr("_rels/.rels", rels_xml)
        zf.writestr("3D/3dmodel.model", model_xml)

    # 6. Multi-page PDF (2 pages via Pillow)
    pdf_path = FIXTURES_DIR / "sample.pdf"
    p1 = Image.new("RGB", (600, 820), (255, 255, 255))
    d1 = ImageDraw.Draw(p1)
    d1.rectangle([40, 40, 560, 120], fill=(37, 99, 235))
    d1.rectangle([40, 160, 560, 740], outline=(148, 163, 184), width=3)
    d1.ellipse([180, 300, 420, 540], fill=(239, 68, 68))

    p2 = Image.new("RGB", (600, 820), (255, 255, 255))
    d2 = ImageDraw.Draw(p2)
    d2.rectangle([40, 40, 560, 120], fill=(16, 185, 129))
    d2.rectangle([90, 220, 510, 620], fill=(245, 158, 11), outline=(15, 23, 42), width=4)
    p1.save(pdf_path, "PDF", resolution=100.0, save_all=True, append_images=[p2])

    # 7. Markdown
    md_path = FIXTURES_DIR / "sample.md"
    md_path.write_text(
        """# picviewer Markdown 渲染验证

这是一个极简、原生、亮色主题的 **Markdown** 查看与批注演示。

> 无论打开图片、3D 模型、PDF 还是 Markdown，进入标注模式保存均导出为无损 PNG。

## 核心能力清单

- [x] 图片与动图浏览（PNG / JPG / WebP / GIF / SVG / AVIF）
- [x] STL & 3MF 硬件加速 3D 查看
- [x] PDF 多页浏览与高清标注
- [x] Markdown 渲染 / 分屏 / 文本原格式编辑

| 格式 | 模式 | 标注导出 |
| :--- | :--- | :--- |
| PNG / SVG | 图像浏览 | PNG |
| STL / 3MF | 3D 视图 | PNG |
| TXT / MD | 文本编辑 | 文本原格式 / 标注 PNG |

```cpp
// Ultra-lightweight native Qt6 + C++20
int main() { return 0; }
```
""",
        encoding="utf-8",
    )

    # 8. Plain text (copied per test run)
    txt_path = FIXTURES_DIR / "sample.txt"
    txt_path.write_text("picviewer 文本原格式编辑验证\nLine 1: hello\n", encoding="utf-8")

    # 9. AVIF (try ImageMagick convert/magick if available)
    avif_path = FIXTURES_DIR / "sample.avif"
    magick_bin = shutil.which("magick") or shutil.which("convert")
    if magick_bin:
        res = run_cmd([magick_bin, str(png_path), str(avif_path)], check=False)
        if res.returncode != 0 or not avif_path.exists():
            avif_path = None
    else:
        avif_path = None

    return {
        "png": png_path,
        "svg": svg_path,
        "gif": gif_path,
        "stl": stl_path,
        "3mf": threemf_path,
        "pdf": pdf_path,
        "md": md_path,
        "txt": txt_path,
        "avif": avif_path,
    }


def wait_for_window(env: dict[str, str], pid: int, timeout: float = 8.0) -> str:
    deadline = time.time() + timeout
    while time.time() < deadline:
        res = run_cmd(["xdotool", "search", "--onlyvisible", "--pid", str(pid)], env=env, check=False)
        wids = [w.strip() for w in res.stdout.splitlines() if w.strip()]
        if wids:
            return wids[-1]
        time.sleep(0.15)
    raise RuntimeError(f"Window for PID {pid} did not appear within {timeout}s")


def get_window_title(env: dict[str, str], wid: str) -> str:
    res = run_cmd(["xdotool", "getwindowname", wid], env=env, check=False)
    return res.stdout.strip()


def capture_window(env: dict[str, str], wid: str, out_path: Path) -> None:
    run_cmd(["import", "-window", wid, str(out_path)], env=env)


def trigger_save_dialog_and_confirm(env: dict[str, str], pid: int, main_wid: str, target_path: Path) -> None:
    run_cmd(["xdotool", "windowactivate", "--sync", main_wid], env=env, check=False)
    time.sleep(0.15)
    run_cmd(["xdotool", "key", "--clearmodifiers", "ctrl+s"], env=env)

    # Wait for the QFileDialog popup window belonging to the same PID
    dialog_wid = None
    deadline = time.time() + 6.0
    while time.time() < deadline:
        res = run_cmd(["xdotool", "search", "--onlyvisible", "--pid", str(pid)], env=env, check=False)
        wids = [w.strip() for w in res.stdout.splitlines() if w.strip()]
        others = [w for w in wids if w != main_wid]
        if others:
            dialog_wid = others[-1]
            break
        time.sleep(0.12)

    if not dialog_wid:
        raise RuntimeError("Save dialog did not open on Ctrl+S")

    time.sleep(0.25)
    run_cmd(["xdotool", "windowactivate", "--sync", dialog_wid], env=env, check=False)
    time.sleep(0.15)
    # In Qt's non-native QFileDialog, filename edit box already has focus
    run_cmd(["xdotool", "key", "--clearmodifiers", "ctrl+a"], env=env)
    time.sleep(0.08)
    run_cmd(["xdotool", "type", "--delay", "8", str(target_path)], env=env)
    time.sleep(0.15)
    run_cmd(["xdotool", "key", "--clearmodifiers", "Return"], env=env)
    time.sleep(0.45)


def image_has_non_uniform_pixels(path: Path) -> tuple[bool, tuple[int, int]]:
    with Image.open(path) as im:
        rgb = im.convert("RGB")
        extrema = rgb.getextrema()
        non_uniform = any(lo != hi for lo, hi in extrema)
        return non_uniform, rgb.size


def launch_app(env: dict[str, str], args: list[str]) -> tuple[subprocess.Popen, str]:
    proc = subprocess.Popen(
        [str(BINARY), *args],
        env=env,
        stdout=subprocess.PIPE,
        stderr=subprocess.PIPE,
    )
    try:
        wid = wait_for_window(env, proc.pid)
        time.sleep(0.45)
        run_cmd(["xdotool", "windowactivate", "--sync", wid], env=env, check=False)
        return proc, wid
    except Exception:
        proc.terminate()
        raise


def stop_app(proc: subprocess.Popen) -> None:
    if proc.poll() is None:
        proc.terminate()
        try:
            proc.wait(timeout=3.0)
        except subprocess.TimeoutExpired:
            proc.kill()
            proc.wait()


def run_suite() -> dict:
    assert BINARY.exists(), f"Binary not found: {BINARY}"
    fixtures = generate_fixtures()

    env = os.environ.copy()
    env["QT_QPA_PLATFORM"] = "xcb"
    env["QT_QPA_PLATFORMTHEME"] = ""
    env["XDG_CURRENT_DESKTOP"] = ""
    env["LIBGL_ALWAYS_SOFTWARE"] = "1"
    env["MESA_GL_VERSION_OVERRIDE"] = "3.3"

    results: list[dict] = []

    def record(name: str, passed: bool, detail: str, artifact: Path | None = None) -> None:
        entry = {"case": name, "passed": passed, "detail": detail}
        if artifact:
            entry["artifact"] = str(artifact)
        results.append(entry)
        status = "PASS" if passed else "FAIL"
        print(f"[{status}] {name}: {detail}")

    # --- Case 1: Empty launch -> Dark theme Whiteboard -> Draw -> Undo/Redo (Ctrl+Z / Ctrl+Shift+Z) -> 'T' text -> Ctrl+S dialog auto-.png ---
    wb_out_base = ARTIFACTS_DIR / "out_whiteboard"  # omit .png to verify auto-append
    wb_out_png = ARTIFACTS_DIR / "out_whiteboard.png"
    wb_out_png.unlink(missing_ok=True)
    proc, wid = launch_app(env, [])
    try:
        title = get_window_title(env, wid)
        # Draw a diagonal stroke on the whiteboard canvas
        run_cmd(["xdotool", "mousemove", "--window", wid, "320", "260"], env=env)
        run_cmd(["xdotool", "mousedown", "1"], env=env)
        run_cmd(["xdotool", "mousemove", "--window", wid, "760", "520"], env=env)
        run_cmd(["xdotool", "mouseup", "1"], env=env)
        time.sleep(0.2)
        shot_drawn = ARTIFACTS_DIR / "01a_wb_drawn.png"
        capture_window(env, wid, shot_drawn)

        # Ctrl+Z undo should revert the stroke
        run_cmd(["xdotool", "key", "--clearmodifiers", "ctrl+z"], env=env)
        time.sleep(0.2)
        shot_undone = ARTIFACTS_DIR / "01b_wb_undone.png"
        capture_window(env, wid, shot_undone)

        # Ctrl+Shift+Z redo should restore the stroke
        run_cmd(["xdotool", "key", "--clearmodifiers", "ctrl+shift+z"], env=env)
        time.sleep(0.2)
        shot_redone = ARTIFACTS_DIR / "01c_wb_redone.png"
        capture_window(env, wid, shot_redone)

        # Press 't' to activate Text tool, click canvas, type text, press Return
        run_cmd(["xdotool", "key", "--clearmodifiers", "t"], env=env)
        time.sleep(0.15)
        run_cmd(["xdotool", "mousemove", "--window", wid, "420", "220"], env=env)
        run_cmd(["xdotool", "click", "1"], env=env)
        time.sleep(0.2)
        run_cmd(["xdotool", "type", "--delay", "10", "HELLO_TEXT_TOOL"], env=env)
        time.sleep(0.12)
        run_cmd(["xdotool", "key", "--clearmodifiers", "Return"], env=env)
        time.sleep(0.25)

        shot = ARTIFACTS_DIR / "01_whiteboard.png"
        capture_window(env, wid, shot)

        # Verify dark topbar pixel (y=12, x=500 should be dark < 60 luma)
        with Image.open(shot) as im_top:
            r, g, b = im_top.convert("RGB").getpixel((500, 12))
            dark_ok = (r + g + b) / 3.0 < 60.0

        # Verify undo actually changed canvas and redo restored it, and text added pixels
        with Image.open(shot_drawn) as d_im, Image.open(shot_undone) as u_im, Image.open(shot_redone) as r_im, Image.open(shot) as t_im:
            undo_diff = ImageChops.difference(d_im.convert("RGB"), u_im.convert("RGB")).getbbox() is not None
            redo_diff = ImageChops.difference(u_im.convert("RGB"), r_im.convert("RGB")).getbbox() is not None
            text_diff = ImageChops.difference(r_im.convert("RGB"), t_im.convert("RGB")).getbbox() is not None

        trigger_save_dialog_and_confirm(env, proc.pid, wid, wb_out_base)
        ok = wb_out_png.exists()
        non_uniform, size = image_has_non_uniform_pixels(wb_out_png) if ok else (False, (0, 0))
        record(
            "whiteboard_dark_undo_redo_text_save_png",
            ok and non_uniform and dark_ok and undo_diff and redo_diff and text_diff and ("白板" in title),
            f"dark={dark_ok}, undo={undo_diff}, redo={redo_diff}, text_key_T={text_diff}, saved={wb_out_png.name}, size={size}",
            shot,
        )
    finally:
        stop_app(proc)

    # --- Case 2: Image open + Annotate ('A') + Draw + Ctrl+S dialog -> PNG ---
    img_out = ARTIFACTS_DIR / "out_image_annotated.png"
    img_out.unlink(missing_ok=True)
    orig_bytes = fixtures["png"].read_bytes()
    proc, wid = launch_app(env, [str(fixtures["png"])])
    try:
        shot_view = ARTIFACTS_DIR / "02_image_view.png"
        capture_window(env, wid, shot_view)
        run_cmd(["xdotool", "key", "--clearmodifiers", "a"], env=env)
        time.sleep(0.35)
        run_cmd(["xdotool", "mousemove", "--window", wid, "350", "260"], env=env)
        run_cmd(["xdotool", "mousedown", "1"], env=env)
        run_cmd(["xdotool", "mousemove", "--window", wid, "780", "480"], env=env)
        run_cmd(["xdotool", "mouseup", "1"], env=env)
        time.sleep(0.25)
        shot_annot = ARTIFACTS_DIR / "02b_image_annotated_ui.png"
        capture_window(env, wid, shot_annot)
        trigger_save_dialog_and_confirm(env, proc.pid, wid, img_out)
        untouched = fixtures["png"].read_bytes() == orig_bytes
        diff_ok = False
        if img_out.exists():
            with Image.open(fixtures["png"]) as a, Image.open(img_out) as b:
                diff = ImageChops.difference(a.convert("RGB"), b.convert("RGB"))
                diff_ok = diff.getbbox() is not None
        record(
            "image_view_annotate_save_png",
            img_out.exists() and untouched and diff_ok,
            f"original_untouched={untouched}, annotated_diff={diff_ok}, out={img_out.name}",
            shot_annot,
        )
    finally:
        stop_app(proc)

    # --- Case 3: SVG + Animated GIF + AVIF ---
    for fmt_key, shot_name in [("svg", "03_svg_view.png"), ("gif", "04_gif_view.png"), ("avif", "04b_avif_view.png")]:
        fpath = fixtures.get(fmt_key)
        if not fpath:
            continue
        proc, wid = launch_app(env, [str(fpath)])
        try:
            shot = ARTIFACTS_DIR / shot_name
            capture_window(env, wid, shot)
            non_uniform, size = image_has_non_uniform_pixels(shot)
            title = get_window_title(env, wid)
            record(
                f"open_{fmt_key}",
                non_uniform and fpath.name in title,
                f"title='{title}', window_size={size}",
                shot,
            )
        finally:
            stop_app(proc)

    # --- Case 4: STL 3D render + 3MF 3D render -> Annotate -> Save PNG ---
    proc, wid = launch_app(env, [str(fixtures["stl"])])
    try:
        time.sleep(0.4)
        # Orbit drag
        run_cmd(["xdotool", "mousemove", "--window", wid, "500", "380"], env=env)
        run_cmd(["xdotool", "mousedown", "1"], env=env)
        run_cmd(["xdotool", "mousemove", "--window", wid, "620", "320"], env=env)
        run_cmd(["xdotool", "mouseup", "1"], env=env)
        time.sleep(0.35)
        shot_stl = ARTIFACTS_DIR / "05_stl_3d.png"
        capture_window(env, wid, shot_stl)
        non_uniform, size = image_has_non_uniform_pixels(shot_stl)
        record("stl_3d_render_and_orbit", non_uniform, f"window_size={size}", shot_stl)
    finally:
        stop_app(proc)

    mf_out = ARTIFACTS_DIR / "out_3mf_annotated.png"
    mf_out.unlink(missing_ok=True)
    proc, wid = launch_app(env, [str(fixtures["3mf"])])
    try:
        time.sleep(0.45)
        shot_3mf = ARTIFACTS_DIR / "06_3mf_3d.png"
        capture_window(env, wid, shot_3mf)
        run_cmd(["xdotool", "key", "--clearmodifiers", "a"], env=env)
        time.sleep(0.35)
        run_cmd(["xdotool", "mousemove", "--window", wid, "360", "250"], env=env)
        run_cmd(["xdotool", "mousedown", "1"], env=env)
        run_cmd(["xdotool", "mousemove", "--window", wid, "760", "450"], env=env)
        run_cmd(["xdotool", "mouseup", "1"], env=env)
        time.sleep(0.25)
        trigger_save_dialog_and_confirm(env, proc.pid, wid, mf_out)
        ok = mf_out.exists()
        non_uniform, size = image_has_non_uniform_pixels(mf_out) if ok else (False, (0, 0))
        record("3mf_3d_annotate_save_png", ok and non_uniform, f"out={mf_out.name}, size={size}", shot_3mf)
    finally:
        stop_app(proc)

    # --- Case 5: PDF multi-page + page flip + annotate -> PNG ---
    pdf_out = ARTIFACTS_DIR / "out_pdf_annotated.png"
    pdf_out.unlink(missing_ok=True)
    proc, wid = launch_app(env, [str(fixtures["pdf"])])
    try:
        shot_pdf1 = ARTIFACTS_DIR / "07_pdf_page1.png"
        capture_window(env, wid, shot_pdf1)
        run_cmd(["xdotool", "key", "--clearmodifiers", "Next"], env=env)
        time.sleep(0.35)
        run_cmd(["xdotool", "key", "--clearmodifiers", "a"], env=env)
        time.sleep(0.35)
        run_cmd(["xdotool", "mousemove", "--window", wid, "420", "260"], env=env)
        run_cmd(["xdotool", "mousedown", "1"], env=env)
        run_cmd(["xdotool", "mousemove", "--window", wid, "680", "460"], env=env)
        run_cmd(["xdotool", "mouseup", "1"], env=env)
        time.sleep(0.25)
        trigger_save_dialog_and_confirm(env, proc.pid, wid, pdf_out)
        ok = pdf_out.exists()
        non_uniform, size = image_has_non_uniform_pixels(pdf_out) if ok else (False, (0, 0))
        record("pdf_flip_annotate_save_png", ok and non_uniform, f"out={pdf_out.name}, size={size}", shot_pdf1)
    finally:
        stop_app(proc)

    # --- Case 6: Markdown rendered view + annotate -> PNG (original .md untouched) ---
    md_out = ARTIFACTS_DIR / "out_md_annotated.png"
    md_out.unlink(missing_ok=True)
    md_orig = fixtures["md"].read_bytes()
    proc, wid = launch_app(env, [str(fixtures["md"])])
    try:
        shot_md = ARTIFACTS_DIR / "08_markdown_view.png"
        capture_window(env, wid, shot_md)
        run_cmd(["xdotool", "key", "--clearmodifiers", "a"], env=env)
        time.sleep(0.35)
        run_cmd(["xdotool", "mousemove", "--window", wid, "320", "240"], env=env)
        run_cmd(["xdotool", "mousedown", "1"], env=env)
        run_cmd(["xdotool", "mousemove", "--window", wid, "780", "420"], env=env)
        run_cmd(["xdotool", "mouseup", "1"], env=env)
        time.sleep(0.25)
        trigger_save_dialog_and_confirm(env, proc.pid, wid, md_out)
        ok = md_out.exists() and (fixtures["md"].read_bytes() == md_orig)
        non_uniform, size = image_has_non_uniform_pixels(md_out) if md_out.exists() else (False, (0, 0))
        record("markdown_render_annotate_save_png", ok and non_uniform, f"out={md_out.name}, size={size}", shot_md)
    finally:
        stop_app(proc)

    # --- Case 7: Plain text normal edit + Ctrl+S saves directly in original format ---
    edit_txt = ARTIFACTS_DIR / "edit_target.txt"
    shutil.copyfile(fixtures["txt"], edit_txt)
    proc, wid = launch_app(env, [str(edit_txt)])
    try:
        # Click inside the editor area and append a marker line, then Ctrl+S
        run_cmd(["xdotool", "mousemove", "--window", wid, "420", "240"], env=env)
        run_cmd(["xdotool", "click", "1"], env=env)
        time.sleep(0.15)
        run_cmd(["xdotool", "key", "--clearmodifiers", "ctrl+End", "Return"], env=env)
        run_cmd(["xdotool", "type", "--delay", "10", "E2E_TEXT_INPLACE_SAVED"], env=env)
        time.sleep(0.15)
        run_cmd(["xdotool", "key", "--clearmodifiers", "ctrl+s"], env=env)
        time.sleep(0.35)
        shot_txt = ARTIFACTS_DIR / "09_text_editor.png"
        capture_window(env, wid, shot_txt)
        content = edit_txt.read_text(encoding="utf-8")
        ok = "E2E_TEXT_INPLACE_SAVED" in content
        record("text_edit_inplace_original_format", ok, f"contains_saved_line={ok}, file={edit_txt.name}", shot_txt)
    finally:
        stop_app(proc)

    # --- Case 8: System default double-click (xdg-mime) checks ---
    mime_checks = [
        ("image/png", fixtures["png"]),
        ("image/svg+xml", fixtures["svg"]),
        ("image/gif", fixtures["gif"]),
        ("model/stl", fixtures["stl"]),
        ("model/3mf", fixtures["3mf"]),
        ("application/pdf", fixtures["pdf"]),
        ("text/markdown", fixtures["md"]),
        ("text/plain", fixtures["txt"]),
    ]
    if fixtures.get("avif"):
        mime_checks.append(("image/avif", fixtures["avif"]))

    mime_details = []
    all_mime_ok = True
    for expected_mime, fpath in mime_checks:
        gio_out = run_cmd(["gio", "info", "-a", "standard::content-type", str(fpath)]).stdout
        ft = ""
        for line in gio_out.splitlines():
            if "standard::content-type:" in line:
                ft = line.split("standard::content-type:", 1)[1].strip()
                break
        xdg_default = run_cmd(["xdg-mime", "query", "default", ft]).stdout.strip()
        gio_default_line = run_cmd(["gio", "mime", ft]).stdout.splitlines()[0]
        is_ok = (xdg_default == "picviewer.desktop") and ("picviewer.desktop" in gio_default_line)
        if not is_ok:
            all_mime_ok = False
        mime_details.append(f"{fpath.name}({ft})->{xdg_default}")
    record("xdg_mime_default_associations", all_mime_ok, "; ".join(mime_details))

    summary = {
        "binary": str(BINARY),
        "binary_size_bytes": BINARY.stat().st_size,
        "total": len(results),
        "passed": sum(1 for r in results if r["passed"]),
        "failed": sum(1 for r in results if not r["passed"]),
        "cases": results,
    }

    report_json = ARTIFACTS_DIR / "e2e_report.json"
    report_json.write_text(json.dumps(summary, ensure_ascii=False, indent=2), encoding="utf-8")

    lines = [
        "# picviewer 端到端验证报告",
        "",
        f"- 二进制路径：`{BINARY}` ({BINARY.stat().st_size // 1024} KB)",
        f"- 通过率：**{summary['passed']} / {summary['total']}**",
        "",
        "| 测试项 | 结果 | 详情 |",
        "| :--- | :---: | :--- |",
    ]
    for r in results:
        badge = "PASS" if r["passed"] else "FAIL"
        lines.append(f"| `{r['case']}` | **{badge}** | {r['detail']} |")
    report_md = ARTIFACTS_DIR / "e2e_report.md"
    report_md.write_text("\n".join(lines) + "\n", encoding="utf-8")

    print(f"\n==> E2E Summary: {summary['passed']}/{summary['total']} passed.")
    print(f"    Report: {report_md}")
    if summary["failed"] > 0:
        sys.exit(1)
    return summary


if __name__ == "__main__":
    run_suite()
