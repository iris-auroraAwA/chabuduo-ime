#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""生成三端共用的品牌图标:Android 各密度 mipmap、商店 512 图标、Windows .ico、macOS PNG。"""
import math
import os

from PIL import Image, ImageDraw

AMBER = (242, 160, 61, 255)
WHITE = (255, 255, 255, 255)


def render(size: int, shape: str = "rounded") -> Image.Image:
    k = 4
    w = size * k
    img = Image.new("RGBA", (w, w), (0, 0, 0, 0))
    d = ImageDraw.Draw(img)

    if shape == "square":
        d.rectangle([0, 0, w, w], fill=AMBER)
    elif shape == "circle":
        d.ellipse([0, 0, w - 1, w - 1], fill=AMBER)
    else:
        d.rounded_rectangle([0, 0, w - 1, w - 1], radius=int(w * 0.225), fill=AMBER)

    s = w / 1024.0

    def p(x, y):
        return (x * s, y * s)

    # 气泡
    d.rounded_rectangle([200 * s, 240 * s, 824 * s, 730 * s], radius=120 * s, fill=WHITE)
    d.polygon([p(350, 690), p(350, 886), p(548, 716)], fill=WHITE)

    # 两条波浪 = 「≈」(差不多)；沿线密集画圆得到平滑的粗线条
    def wave(y0, amp, x0=330, x1=710, periods=2):
        radius = 25.0 * s
        n = 420
        for i in range(n + 1):
            x = x0 + (x1 - x0) * i / n
            y = y0 + amp * math.sin(2 * math.pi * periods * (x - x0) / (x1 - x0))
            px, py = p(x, y)
            d.ellipse([px - radius, py - radius, px + radius, py + radius], fill=AMBER)

    wave(432, 34)
    wave(592, 34)
    return img.resize((size, size), Image.LANCZOS)


def main():
    root = os.path.abspath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".."))
    res = os.path.join(root, "android", "app", "src", "main", "res")
    densities = [("mdpi", 48), ("hdpi", 72), ("xhdpi", 96), ("xxhdpi", 144), ("xxxhdpi", 192)]
    for name, px in densities:
        folder = os.path.join(res, "mipmap-" + name)
        os.makedirs(folder, exist_ok=True)
        render(px, "rounded").save(os.path.join(folder, "ic_launcher.png"))
        render(px, "circle").save(os.path.join(folder, "ic_launcher_round.png"))

    store = os.path.join(root, "android", "store")
    os.makedirs(store, exist_ok=True)
    render(512, "square").save(os.path.join(store, "icon_512.png"))

    win_dir = os.path.join(root, "windows", "installer")
    os.makedirs(win_dir, exist_ok=True)
    master = render(1024, "rounded")
    master.save(
        os.path.join(win_dir, "icon.ico"),
        format="ICO",
        sizes=[(16, 16), (24, 24), (32, 32), (48, 48), (64, 64), (128, 128), (256, 256)],
    )
    render(256, "rounded").save(os.path.join(win_dir, "icon_256.png"))

    mac_res = os.path.join(root, "macos", "Resources")
    os.makedirs(mac_res, exist_ok=True)
    render(1024, "rounded").save(os.path.join(mac_res, "icon_1024.png"))
    render(512, "rounded").save(os.path.join(mac_res, "icon_512.png"))

    print("icons generated.")


if __name__ == "__main__":
    main()
