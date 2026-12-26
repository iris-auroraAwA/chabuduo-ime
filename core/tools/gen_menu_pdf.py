#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""生成 macOS 输入法菜单栏小图标（16x16 矢量 PDF，气泡 + ≈）。"""
import os


def build_pdf(path):
    content = (
        "0 0 0 rg\n"
        "2.5 4 11 8 re f\n"
        "2.5 4 m 2.5 1.5 l 5.5 4 l f\n"
        "1 1 1 RG\n1.2 w 1 J\n"
        "3.8 9.2 m 4.9 10.5 6.1 7.9 7.2 9.2 c\n"
        "7.2 9.2 m 7.9 9.9 8.7 9.5 9.4 8.9 c S\n"
        "3.8 6.6 m 4.9 7.9 6.1 5.3 7.2 6.6 c\n"
        "7.2 6.6 m 7.9 7.3 8.7 6.9 9.4 6.3 c S\n"
    )
    objs = [
        "<< /Type /Catalog /Pages 2 0 R >>",
        "<< /Type /Pages /Kids [3 0 R] /Count 1 >>",
        "<< /Type /Page /Parent 2 0 R /MediaBox [0 0 16 16] /Contents 4 0 R /Resources << >> >>",
        f"<< /Length {len(content)} >>\nstream\n{content}endstream",
    ]
    out = "%PDF-1.4\n"
    offsets = []
    for i, obj in enumerate(objs, start=1):
        offsets.append(len(out))
        out += f"{i} 0 obj\n{obj}\nendobj\n"
    xref_pos = len(out)
    out += f"xref\n0 {len(objs) + 1}\n0000000000 65535 f \n"
    for off in offsets:
        out += f"{off:010d} 00000 n \n"
    out += f"trailer\n<< /Size {len(objs) + 1} /Root 1 0 R >>\nstartxref\n{xref_pos}\n%%EOF\n"
    with open(path, "wb") as f:
        f.write(out.encode("latin-1"))
    print("menu icon pdf ->", path, os.path.getsize(path), "bytes")


if __name__ == "__main__":
    root = os.path.abspath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".."))
    build_pdf(os.path.join(root, "macos", "Resources", "menu_icon.pdf"))
