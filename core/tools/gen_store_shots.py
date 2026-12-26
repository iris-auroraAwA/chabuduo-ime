#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""生成 vivo 应用商店展示图（1080x1920）的 HTML 源文件，随后用 Chrome 无头模式渲染为 PNG。"""
import os

ICON = '''<svg width="{size}" height="{size}" viewBox="0 0 1024 1024" xmlns="http://www.w3.org/2000/svg">
  <rect x="0" y="0" width="1024" height="1024" rx="230" fill="#F2A03D"/>
  <path d="M320 240 H704 A120 120 0 0 1 824 360 V610 A120 120 0 0 1 704 730 H548 L350 886 V730 H320 A120 120 0 0 1 200 610 V360 A120 120 0 0 1 320 240 Z" fill="#FFFFFF"/>
  <path d="M330 432 C360 398 390 398 420 432 C450 466 480 466 510 432 C534 405 558 401 590 422" fill="none" stroke="#F2A03D" stroke-width="50" stroke-linecap="round"/>
  <path d="M330 592 C360 558 390 558 420 592 C450 626 480 626 510 592 C534 565 558 561 590 582" fill="none" stroke="#F2A03D" stroke-width="50" stroke-linecap="round"/>
</svg>'''

BASE_CSS = '''
* { box-sizing: border-box; margin: 0; padding: 0; }
html, body { width: 1080px; height: 1920px; overflow: hidden; }
body { font-family: "Microsoft YaHei", "PingFang SC", "Noto Sans CJK SC", sans-serif; background: #F6F1E7; color: #2B2B2B; position: relative; }
.muted { color: #8A7F6A; }
.amber { color: #B9650F; }
.hl { background: #FFF3DC; color: #B9650F; border-radius: 12px; padding: 2px 10px; font-weight: 700; }
'''


def page(title, body, extra_css=""):
    return f'''<!DOCTYPE html>
<html lang="zh-CN"><head><meta charset="utf-8"><title>{title}</title><style>{BASE_CSS}{extra_css}</style></head>
<body>{body}</body></html>'''


def shot_cover():
    chips = "".join(
        f'<span style="padding:16px 36px;border-radius:999px;background:rgba(255,255,255,.22);font-size:34px;">{c}</span>'
        for c in ["默认离线", "云同步可选", "输入内容永不上传"]
    )
    body = f'''
<div style="width:1080px;height:1920px;background:#F2A03D;color:#fff;display:flex;flex-direction:column;align-items:center;justify-content:center;text-align:center;padding:0 80px;">
  <div style="filter: drop-shadow(0 24px 40px rgba(120,70,0,.25));">{ICON.format(size=400)}</div>
  <div style="font-size:112px;font-weight:800;letter-spacing:8px;margin-top:56px;">差不多输入法</div>
  <div style="font-size:48px;margin-top:28px;opacity:.96;letter-spacing:4px;">越用越不懂你</div>
  <div style="font-size:42px;margin-top:84px;opacity:.92;">打对是意外，改错是常态</div>
  <div style="display:flex;gap:22px;margin-top:96px;flex-wrap:wrap;justify-content:center;">{chips}</div>
  <div style="position:absolute;bottom:90px;font-size:28px;opacity:.75;">v1.1.0 · Android / Windows / macOS</div>
</div>'''
    return page("cover", body)


def shot_keyboard():
    rows = [
        ("qwertyuiop", 1.0, 1.0),
        ("asdfghjkl", 1.0, 1.0),
    ]
    key_css = '''
.key { background:#fff; border:2px solid #E0D8C8; border-radius:18px; height:112px; display:flex; align-items:center; justify-content:center; font-size:52px; color:#2B2B2B; margin:0 6px; }
.row { display:flex; margin-top:14px; padding:0 8px; }
'''
    html_rows = ""
    for chars, side, _ in rows:
        pad = "padding:0 26px;" if len(chars) == 9 else "padding:0 6px;"
        html_rows += f'<div class="row" style="{pad}">' + "".join(
            f'<div class="key" style="flex:1;">{c}</div>' for c in chars
        ) + "</div>"
    html_rows += '<div class="row" style="padding:0 6px;"><div class="key" style="flex:1.4;font-size:40px;">英</div>' + "".join(
        f'<div class="key" style="flex:1;">{c}</div>' for c in "zxcvbnm"
    ) + '<div class="key" style="flex:1.4;font-size:44px;">⌫</div></div>'
    html_rows += '<div class="row" style="padding:0 6px;"><div class="key" style="flex:1.2;">，</div><div class="key" style="flex:4.6;font-size:40px;">空格</div><div class="key" style="flex:1.2;">。</div><div class="key" style="flex:1.6;font-size:40px;">换行</div></div>'

    body = f'''
<div style="padding:70px 60px 0;">
  <div style="display:flex;align-items:center;gap:26px;">
    {ICON.format(size=120)}
    <div>
      <div style="font-size:58px;font-weight:800;letter-spacing:2px;">差不多输入法</div>
      <div style="font-size:32px;color:#8A7F6A;margin-top:6px;">打几个拼音试试，比如 shoudao</div>
    </div>
  </div>

  <div style="background:#fff;border-radius:36px;padding:44px 46px;margin-top:46px;border:2px solid #E4DCCB;">
    <div style="font-size:28px;color:#8A7F6A;letter-spacing:2px;">输入框 · 实际输出</div>
    <div style="font-size:60px;font-weight:700;margin-top:20px;line-height:1.5;">
      <span class="hl">好滴</span>，<span class="hl">瘦到</span>，<span class="hl">妈上到</span>
    </div>
    <div style="font-size:32px;color:#8A7F6A;margin-top:18px;">本来想打：好的，收到，马上到</div>
  </div>

  <div style="display:flex;align-items:center;justify-content:space-between;background:#FFF3DC;border:2px solid #E8912D;border-radius:26px;padding:26px 30px;margin-top:40px;">
    <div style="font-size:36px;color:#7A4E0B;font-weight:700;">已为您优化：收到 → 瘦到</div>
    <div style="font-size:30px;color:#fff;background:#E8912D;border-radius:999px;padding:16px 30px;font-weight:700;white-space:nowrap;">将就原版（不推荐）</div>
  </div>
</div>

<div style="position:absolute;left:0;right:0;bottom:0;background:#EDE7DA;padding-top:6px;padding-bottom:36px;border-radius:40px 40px 0 0;overflow:hidden;">
  <div style="background:#fff;margin:0 0 6px 0;padding:0 24px;height:128px;display:flex;align-items:center;gap:20px;border-bottom:2px solid #E4DCCB;">
    <span style="font-size:34px;color:#9A917F;">shoudao</span>
    <span style="font-size:44px;font-weight:800;color:#C26A12;background:#FFF0D6;border:2px solid #F4C88C;border-radius:16px;padding:6px 18px;">瘦到</span>
    <span style="font-size:44px;color:#C26A12;background:#FFF0D6;border:2px solid #F4C88C;border-radius:16px;padding:6px 18px;">受到</span>
    <span style="font-size:44px;color:#C26A12;background:#FFF0D6;border:2px solid #F4C88C;border-radius:16px;padding:6px 18px;">收岛</span>
    <span style="font-size:44px;color:#6B6456;">收到</span>
  </div>
  {html_rows}
</div>'''
    return page("keyboard", body, key_css)


def shot_levels():
    cards = [
        ("差不多", "同音错字，错得很有礼貌", ["收到", "瘦到"], ["可以", "阔以"], ["是不是", "四不四"]),
        ("差很多", "形近错字，越看越不对劲", ["已经", "己经"], ["未来", "末来"], ["今天", "令天"]),
        ("完全不像", "语义翻转，答非所问", ["可以", "不行"], ["好的", "不好"], ["马上到", "不来了"]),
    ]
    cards_html = ""
    for name, desc, *pairs in cards:
        rows = "".join(
            f'<div style="display:flex;align-items:center;gap:26px;font-size:46px;margin-top:24px;">'
            f'<span style="color:#8A7F6A;min-width:210px;">{a}</span>'
            f'<span style="color:#D8CFBC;font-size:38px;">→</span>'
            f'<span style="font-weight:800;color:#B9650F;">{b}</span></div>'
            for a, b in pairs
        )
        cards_html += f'''
  <div style="background:#fff;border-radius:36px;padding:40px 48px;border:2px solid #E4DCCB;margin-top:34px;">
    <div style="display:flex;align-items:baseline;gap:24px;">
      <span style="font-size:50px;font-weight:800;">{name}</span>
      <span style="font-size:32px;color:#8A7F6A;">{desc}</span>
    </div>
    {rows}
  </div>'''
    body = f'''
<div style="padding:100px 64px 0;">
  <div style="font-size:72px;font-weight:800;letter-spacing:2px;">三档强度</div>
  <div style="font-size:44px;color:#8A7F6A;margin-top:18px;">越错越离谱，总有一档适合您</div>
  {cards_html}
  <div style="font-size:34px;color:#8A7F6A;text-align:center;margin-top:52px;">设置里随时切换 · 同一词连点三次「将就原版」才会放行</div>
</div>'''
    return page("levels", body)


def shot_privacy():
    stats = [("0", "字节输入内容上传"), ("0", "个广告/统计 SDK"), ("可选", "云同步")]
    stats_html = "".join(
        f'<div style="flex:1;background:#fff;border-radius:30px;padding:34px 20px;border:2px solid #E4DCCB;text-align:center;">'
        f'<div style="font-size:84px;font-weight:800;color:#E8912D;">{num}</div>'
        f'<div style="font-size:32px;color:#5F584A;margin-top:8px;">{label}</div></div>'
        for num, label in stats
    )
    body = f'''
<div style="padding:100px 64px 0;">
  <div style="display:flex;align-items:center;gap:24px;">
    {ICON.format(size=130)}
    <div style="font-size:46px;font-weight:800;">差不多输入法</div>
  </div>
  <div style="font-size:72px;font-weight:800;margin-top:70px;line-height:1.3;">默认纯本地运行<br>云同步可选</div>
  <div style="font-size:40px;color:#8A7F6A;margin-top:26px;line-height:1.6;">词库与规则随安装包分发，默认离线；云同步需主动开启并登录，仅同步设置与词频，输入内容永不上传。</div>

  <div style="display:flex;gap:24px;margin-top:56px;">{stats_html}</div>

  <div style="background:#fff;border-radius:36px;padding:44px 46px;border:2px solid #E4DCCB;margin-top:44px;">
    <div style="display:flex;align-items:center;justify-content:space-between;">
      <div>
        <div style="font-size:48px;font-weight:800;">越用越不懂你</div>
        <div style="font-size:32px;color:#8A7F6A;margin-top:12px;line-height:1.6;">你越常用的词越容易被改；同一个词用过三次以上，几乎必中。</div>
      </div>
      <div style="width:150px;height:84px;border-radius:999px;background:#E8912D;position:relative;flex:none;margin-left:30px;">
        <div style="position:absolute;right:10px;top:10px;width:64px;height:64px;border-radius:50%;background:#fff;"></div>
      </div>
    </div>
    <div style="height:2px;background:#EFE8DA;margin:36px 0;"></div>
    <div style="font-size:36px;color:#5F584A;line-height:1.8;">学习记录只保存在本机：只记“你选过哪个词、几次”，不记时间、位置和上下文。设置里一键清空，卸载即删除。</div>
  </div>

  <div style="font-size:32px;color:#8A7F6A;text-align:center;margin-top:46px;">无危险权限 · 云同步默认关闭 · 输入内容与上下文永不上传</div>
</div>'''
    return page("privacy", body)


def main():
    root = os.path.abspath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".."))
    out = os.path.join(root, "android", "store", "mockups")
    os.makedirs(out, exist_ok=True)
    pages = {
        "01_cover.html": shot_cover(),
        "02_keyboard.html": shot_keyboard(),
        "03_levels.html": shot_levels(),
        "04_privacy.html": shot_privacy(),
    }
    for name, html in pages.items():
        with open(os.path.join(out, name), "w", encoding="utf-8") as f:
            f.write(html)
    print("mockup html written to", out)


if __name__ == "__main__":
    main()
