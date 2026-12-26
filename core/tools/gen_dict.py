#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
差不多输入法 - 核心词库与纠错规则生成器

原料:
  jieba dict.txt  (word freq pos)

产物:
  chabuduo.dict.tsv    pinyin \t word \t score      候选词库(错词已反向加权到第一位)
  chabuduo.rules.tsv   right  \t wrong \t level     三档纠错规则
                        level 1 差不多(同音/近音)  2 差很多(形近)  3 完全不像(语义翻转)
  stats.json           统计信息

用法:
  python gen_dict.py --jieba ../data/jieba_dict.txt --out ../dict
"""
import argparse
import hashlib
import json
import os
import random
import unicodedata
from collections import defaultdict

from pypinyin import Style, lazy_pinyin
from pypinyin.pinyin_dict import pinyin_dict as _PINYIN_DICT

TOP_WORDS = 30000        # 进入候选词库的词数
L1_RULE_WORDS = 24000    # 差不多(同音)规则覆盖的词数
L2_WORD_LIMIT = 2500     # 差很多(形近)规则覆盖的词数
CAND_CHARS_PER_SYLLABLE = 16   # 每个音节参与造错词的同音字上限(越多变体越丰富)
VARIANTS_PER_WORD = 3    # 每个词生成的 L1 错词变体条数(1 个词可对应多个「差不多」变体)
BOOST_VARIANTS_PER_KEY = 6     # 每个拼音键加权到前排的错词变体数
SINGLE_CHAR_PER_SYLLABLE = 24  # 单字候选: 每个音节保留的常用字数量
TARGET_CANDS_PER_KEY = 27      # 每个常用拼音键的目标候选数(含错词/真词/合成同音词, 供翻页)
SYNTH_KEY_LIMIT = 15000        # 只为高频词对应的拼音键补足候选(控制词库体积)
SYNTH_SCORE_CAP = 2000         # 合成同音词的起始分上限, 避免盖过常用真词/单字

# ---------------------------------------------------------------------------
# 人工精修表: 让最高频的那批词错得最有梗
# ---------------------------------------------------------------------------
CURATED_L1 = {
    "收到": "瘦到", "好的": "好滴", "知道": "滋道", "支持": "滋持", "可以": "阔以",
    "是不是": "四不四", "这样": "酱紫", "谢谢": "蟹蟹", "什么": "神么", "怎么": "肿么",
    "没有": "木有", "不是": "不四", "是的": "四的", "已经": "以经", "现在": "先在",
    "今天": "金天", "明天": "名天", "时候": "时猴", "朋友": "盆友", "问题": "文题",
    "然后": "然猴", "感觉": "赶脚", "真的": "真滴", "为什么": "为神马", "没关系": "没关西",
    "对不起": "对不骑", "不知道": "不滋道", "知道了": "滋道了", "哈哈哈": "蛤蛤蛤",
    "晚安": "晚按", "早安": "早按", "加油": "加由", "厉害": "历害", "可爱": "可耐",
    "漂亮": "漂酿", "喜欢": "稀饭", "开心": "开森", "高兴": "高星", "吃饭": "次饭",
    "睡觉": "水觉", "手机": "手鸡", "电脑": "店脑", "老师": "老湿", "同学": "童鞋",
    "孩子": "孩纸", "女生": "女森", "男生": "男森", "事情": "四情", "时间": "时坚",
    "名字": "明字", "电话": "店话", "微信": "维信", "密码": "密马", "验证码": "验证马",
    "老板": "老版", "客户": "客护", "会议": "会意", "报告": "抱告", "方案": "芳案",
    "需求": "须求", "项目": "项木", "进度": "进渡", "上线": "上先", "测试": "策试",
    "发布": "发步", "工资": "工姿", "下班": "下般", "上班": "上般", "周末": "周莫",
    "假期": "架期", "过年": "过连", "红包": "红抱", "礼物": "礼雾", "生日": "生曰",
    "快乐": "块乐", "辛苦": "心苦", "马上": "妈上", "明白": "明百", "没问题": "没文题",
    "不客气": "不克气", "没事": "没四", "好的呢": "好滴呢", "马上到": "妈上到",
    "我爱你": "我挨你", "再见": "在见", "抱歉": "抱欠", "感谢": "感蟹", "恭喜": "工喜",
    # —— 更多日常 / 聊天 / 办公高频词 ——
    "在吗": "在嘛", "在不在": "在不", "干嘛": "甘嘛", "干嘛呢": "甘嘛呢", "忙吗": "盲吗",
    "吃饭了": "次饭了", "睡觉了": "水觉了", "起床": "起窗", "洗脸": "喜脸", "刷牙": "刷芽",
    "出门": "出们", "回家": "回加", "到家": "到加", "开车": "开扯", "堵车": "赌车",
    "迟到": "耻到", "请假": "清假", "加班": "加般", "打卡": "打咔", "发工资": "发工姿",
    "转账": "转张", "付款": "付宽", "收款": "收宽", "钱包": "钱饱", "快递": "快弟",
    "外卖": "外买", "点餐": "点参", "菜单": "采单", "咖啡": "咖非", "奶茶": "奶查",
    "蛋糕": "蛋羔", "水果": "水裹", "超市": "超视", "商场": "商厂", "电影": "电映",
    "唱歌": "唱哥", "游戏": "游系", "追剧": "追据", "聊天": "聊添", "群聊": "群辽",
    "朋友圈": "盆友圈", "点赞": "垫赞", "转发": "转法", "收藏": "手藏", "评论": "评伦",
    "私信": "私薪", "在线": "再线", "离线": "离先", "开机": "开鸡", "关机": "关鸡",
    "重启": "虫启", "流量": "流亮", "充电": "冲电", "电池": "电持", "耳机": "尔机",
    "屏幕": "平幕", "键盘": "建盘", "鼠标": "鼠表", "文件": "文见", "文件夹": "文见夹",
    "保存": "保村", "删除": "山除", "复制": "副制", "粘贴": "粘帖", "发送": "发松",
    "接收": "节收", "下载": "下在", "上传": "上穿", "链接": "连界", "网址": "网止",
    "搜索": "搜素", "登录": "登路", "注册": "注测", "账号": "账浩", "验证": "验正",
    "系统": "系同", "故障": "古障", "修复": "修付", "更新": "更信", "升级": "生级",
    "版本": "板本", "备份": "背份", "恢复": "回付", "清理": "青理", "内存": "内村",
    "硬盘": "硬判", "网速": "网塑", "信号": "信浩", "健康": "建康", "运动": "运栋",
    "跑步": "跑部", "减肥": "捡肥", "体重": "体众", "医院": "医完", "医生": "医升",
    "吃药": "吃要", "感冒": "感帽", "发烧": "发少", "休息": "休西", "熬夜": "熬液",
    "头发": "头法", "剪头发": "剪头法", "理发": "理法", "化妆": "花装", "拍照": "拍昭",
    "发票": "发漂", "报销": "抱销", "合同": "合童", "签字": "签子", "盖章": "盖张",
    "面试": "面视", "简历": "检历", "入职": "入执", "离职": "离执", "调休": "调体",
    "团建": "团见", "年终奖": "年中将", "绩效": "绩校", "复盘": "复磐", "沟通": "沟痛",
    "对齐": "对奇", "落地": "落弟", "闭环": "闭还", "抓手": "抓首", "赋能": "负能",
}

# 单字精修表: 常用单字也要错得有梗(level 1)
CURATED_L1_CHAR = {
    "我": "握", "你": "泥", "他": "她", "的": "得", "是": "似", "不": "布",
    "好": "号", "有": "又", "在": "再", "了": "乐", "人": "认", "来": "莱",
    "说": "缩", "就": "救", "去": "取", "看": "砍", "吃": "池", "睡": "谁",
    "买": "卖", "钱": "浅", "爱": "哎", "想": "响", "要": "药", "等": "灯",
    "给": "给", "做": "作", "走": "揍", "回": "会", "家": "加", "天": "添",
    "明": "名", "今": "金", "早": "枣", "晚": "碗", "快": "块", "慢": "漫",
    "对": "队", "错": "措", "真": "针", "假": "价", "多": "朵", "少": "小",
}

# 形近字表: "甲乙" 表示 甲 -> 乙
XIJIN_PAIRS = (
    "已己 未末 人入 大太 天夭 日曰 木本 白自 土士 刀力 乌鸟 免兔 候侯 折拆 微徽 拔拨 "
    "辩辨 即既 今令 住往 很狠 买卖 问间 晴睛 请情 清情 认人 从丛 全金 王玉 万方 干千 "
    "午牛 贝见 处外 内肉 田由 甲申 目日 喝渴 燥躁 账帐 幅福 密蜜 幕暮 蓝篮 座坐 做作 "
    "带戴 倒到 道导 低底 度渡 段断 反返 防访 分份 复覆 敢感 供贡 固故 关观 惯贯 广厂 "
    "归规 忽匆 化花 环坏 换唤 记纪 技枝 坚竖 检捡 建健 将奖 骄娇 竟竞 究穷 决绝 苦若 "
    "拉垃 浪狼 练炼 凉谅 零令 满瞒 迷谜 棉绵 摸模 摩磨 哪那 纳呐 脑恼 你您 怕拍 盘盆 "
    "培陪 篇偏 平苹 骑奇 气汽 浅线 求救 然燃 荣容 洒酒 沙纱 山出 烧浇 少小 神伸 师帅 "
    "使便 思恩 随隋 台抬 太犬 谈淡 堂常 特待 提堤 体休 跳逃 听厅 停亭 通痛 图国 团因 "
    "晚免 忘忙 望忘 围违 温湿 我找 西四 息思 相想 向问 象像 些此 谢射 心必 新亲 信言 "
    "性姓 休体 学字 雪雷 呀牙 言信 眼眠 阳阴 样洋 要耍 也她 夜液 因团 影景 用甩 又叉 "
    "于干 语悟 雨两 原愿 远运 院完 月用 再在 责贵 增赠 站占 张长 照昭 真直 正止 直真 "
    "指脂 至到 中申 主王 转传 装壮 准淮 资姿 字学 自白 组租 作做 坐座"
).split()

# 语义翻转表: 完全不像(level 3)
CURATED_L3 = {
    "好的": "不好", "可以": "不行", "收到": "没收", "在吗": "不在", "是的": "不是",
    "对的": "错的", "没有": "全有", "会的": "不会", "要的": "不要", "马上": "下辈子",
    "谢谢": "谢绝", "感谢": "记恨", "支持": "反对", "同意": "不同意", "没问题": "出大事了",
    "没关系": "有关系", "对不起": "不原谅", "抱歉": "不抱歉", "知道了": "不知道",
    "明白": "不明白", "明白了": "不明白", "我爱你": "我恨你", "想你": "忘了你",
    "晚安": "早安", "早安": "晚安", "恭喜": "可惜", "加油": "泄气", "辛苦": "活该",
    "厉害": "一般", "优秀": "凑合", "漂亮": "一般", "可爱": "可恨", "开心": "难过",
    "高兴": "伤心", "喜欢": "讨厌", "成功": "失败", "顺利": "坎坷", "马上到": "不来了",
    "我到了": "我迷路了", "哈哈哈": "呜呜呜", "好的呢": "不好呢", "行吧": "不行",
    "随便": "不行", "都可以": "都不行", "听你的": "听我的", "放心": "担心",
    "别担心": "担心", "等我": "别等", "一会儿": "下辈子", "今天": "昨天", "明天": "前天",
    "现在": "以前", "以后": "以前", "来了": "走了", "好的好的": "不好不好",
    "是的是的": "不是不是", "拜拜": "永别", "再见": "不见", "生日快乐": "生日不快乐",
    "新年快乐": "新年不快乐", "一路顺风": "一路逆风", "早点休息": "通宵吧",
    "多喝热水": "多喝冷水", "注意身体": "别管身体", "马上回来": "不回来了",
    "我马上到": "我不来了", "我在路上了": "我还没出门", "快到了": "还早呢",
    "真的吗": "假的", "太好了": "太糟了", "好主意": "馊主意", "你说得对": "你说得不对",
    "我同意": "我反对", "我请客": "你请客", "我买单": "你买单", "这就去": "不去了",
    "已经好了": "还没好", "马上就好": "永远不好", "快好了": "早着呢", "马上出发": "不出发了",
    "没问题啊": "问题大了", "辛苦了": "活该", "在干嘛": "没干嘛", "吃了吗": "没吃",
    "早点睡": "通宵吧", "注意安全": "自求多福", "恭喜发财": "破财消灾",
}


# 口语补充词: jieba 词表里没有、但聊天时天天打的短语
SUPPLEMENT = [
    "好的", "好的呢", "好的好的", "在吗", "行吧", "我到了", "我在路上了", "快到了", "马上到",
    "我马上到", "我请客", "我买单", "这就去", "马上回来", "哈哈哈", "嗯嗯", "拜拜", "吃了吗",
    "在干嘛", "早点睡", "多喝热水", "辛苦了", "没问题啊", "真的吗", "太好了", "好主意",
    "你说得对", "我同意", "我爱你", "想你", "放心", "别担心", "等我", "一会儿", "听你的",
    "随便", "都可以", "马上好", "马上就好", "快好了", "已经好了", "马上出发", "生日快乐",
    "新年快乐", "一路顺风", "注意安全", "恭喜发财", "早点休息", "注意身体", "马上办",
    "不客气", "没事", "是不是", "为什么", "没关系", "对不起", "不知道", "知道了", "在干嘛",
]


def strip_tone(s: str) -> str:
    s = unicodedata.normalize("NFD", s)
    s = "".join(c for c in s if unicodedata.category(c) != "Mn")
    return s.lower().strip()


def build_char_syllables():
    table = defaultdict(set)
    for cp, val in _PINYIN_DICT.items():
        ch = chr(cp)
        if not ("\u4e00" <= ch <= "\u9fff"):
            continue
        for py in val.split(","):
            syl = strip_tone(py)
            if syl.isascii() and syl.isalpha():
                table[syl].add(ch)
    return table


def is_cjk_word(w: str) -> bool:
    return 2 <= len(w) <= 4 and all("\u4e00" <= c <= "\u9fff" for c in w)


def load_jieba(path):
    freq = {}
    with open(path, encoding="utf-8") as f:
        for line in f:
            parts = line.split()
            if len(parts) < 2:
                continue
            w = parts[0]
            if not is_cjk_word(w):
                continue
            try:
                fr = int(parts[1])
            except ValueError:
                continue
            if fr > freq.get(w, 0):
                freq[w] = fr
    ordered = sorted(freq.items(), key=lambda kv: (-kv[1], kv[0]))
    return ordered


def common_chars():
    """GB2312 一级汉字(3755 个常用简体字), 用来过滤生僻字/繁体字。"""
    out = set()
    for hi in range(0xB0, 0xD8):
        for lo in range(0xA1, 0xFF):
            try:
                out.add(bytes([hi, lo]).decode("gb2312"))
            except Exception:
                pass
    return out


def load_char_freq(path):
    """从 jieba 词表里取出单字的词频, 用于给单音节输入提供单字候选。"""
    freq = {}
    with open(path, encoding="utf-8") as f:
        for line in f:
            parts = line.split()
            if len(parts) < 2:
                continue
            w = parts[0]
            if len(w) != 1 or not ("\u4e00" <= w <= "\u9fff"):
                continue
            try:
                fr = int(parts[1])
            except ValueError:
                continue
            if fr > freq.get(w, 0):
                freq[w] = fr
    return freq


def word_syllables(w: str):
    syls = lazy_pinyin(w, style=Style.NORMAL, errors="ignore")
    if len(syls) != len(w):
        return None
    if not all(s.isascii() and s.isalpha() for s in syls):
        return None
    return syls


def main():
    ap = argparse.ArgumentParser()
    here = os.path.dirname(os.path.abspath(__file__))
    ap.add_argument("--jieba", default=os.path.join(here, "..", "data", "jieba_dict.txt"))
    ap.add_argument("--out", default=os.path.join(here, "..", "dict"))
    args = ap.parse_args()

    os.makedirs(args.out, exist_ok=True)
    ordered = load_jieba(args.jieba)
    base = ordered[:TOP_WORDS]
    freq = dict(base)
    print(f"[load] jieba words kept: {len(freq)} (top {TOP_WORDS} of {len(ordered)})")

    # 常用字权重(取前 8000 词)
    char_weight = defaultdict(int)
    for w, fr in base[:8000]:
        for ch in set(w):
            char_weight[ch] = max(char_weight[ch], fr)

    chars_by_syl = build_char_syllables()

    def homo_chars(syl, exclude):
        cands = [c for c in chars_by_syl.get(syl, ()) if c != exclude and char_weight.get(c, 0) > 0]
        cands.sort(key=lambda c: (-char_weight[c], c))
        return cands[:CAND_CHARS_PER_SYLLABLE]

    def make_wrong1_variants(w, syls, limit=VARIANTS_PER_WORD):
        """同音错词变体列表: 真实同音词优先, 再按词哈希稳定补充合成变体, 尽量覆盖不同位置。"""
        variants = []
        for i, syl in enumerate(syls):
            for ch in homo_chars(syl, w[i]):
                v = w[:i] + ch + w[i + 1:]
                if v != w:
                    variants.append((i, v))
        if not variants:
            return []
        key = "".join(syls)
        # 过滤多音字误判: 变体用 lazy_pinyin 重算后必须与原词完全同音
        variants = [(i, v) for i, v in variants
                    if (lambda s: s is not None and "".join(s) == key)(word_syllables(v))]
        if not variants:
            return []
        rnd = random.Random(int(hashlib.md5(w.encode("utf-8")).hexdigest()[:8], 16))
        out = []
        seen = {w}

        real = [v for _, v in variants if v in freq and freq[v] <= freq[w] and v not in seen]
        real.sort(key=lambda v: (-freq[v], v))
        for v in real:
            out.append(v)
            seen.add(v)
            if len(out) >= limit:
                return out

        # 合成变体: 优先每个位置各取一个, 增加「错得不一样」的多样性
        by_pos = defaultdict(list)
        for i, v in variants:
            if v not in seen:
                by_pos[i].append(v)
        for pos in sorted(by_pos):
            pool = by_pos[pos]
            rnd.shuffle(pool)
            out.append(pool[0])
            seen.add(pool[0])
            if len(out) >= limit:
                return out
        # 还不足则把所有剩余打乱补足
        rest = [v for _, v in variants if v not in seen]
        rnd.shuffle(rest)
        for v in rest:
            out.append(v)
            seen.add(v)
            if len(out) >= limit:
                break
        return out

    # ---- 口语补充词 ----
    added = 0
    for w in SUPPLEMENT:
        if w in freq or not is_cjk_word(w) or not word_syllables(w):
            continue
        freq[w] = 6000
        base.append((w, 6000))
        added += 1
    print(f"[load] supplement phrases added: {added}")

    # ---- level 1 rules: 一个词对应多个「差不多」变体 ----
    rules1 = {}
    for w, wrong in CURATED_L1.items():
        if w in freq and wrong != w and word_syllables(w):
            # 精修词排第一位(带权随机时最常被选中), 再补自动变体增加多样性
            extra = [v for v in make_wrong1_variants(w, word_syllables(w)) if v != wrong]
            rules1[w] = [wrong] + extra[:VARIANTS_PER_WORD - 1]
    for w, fr in base[:L1_RULE_WORDS]:
        if w in rules1:
            continue
        syls = word_syllables(w)
        if not syls:
            continue
        variants = make_wrong1_variants(w, syls)
        if variants:
            rules1[w] = variants

    # ---- level 2 rules: 形近字 ----
    xijin = {a: b for a, b in (p for p in XIJIN_PAIRS if len(p) == 2)}
    rules2 = {}
    for w, fr in base[:L2_WORD_LIMIT]:
        for i, ch in enumerate(w):
            if ch in xijin:
                wrong = w[:i] + xijin[ch] + w[i + 1:]
                if wrong != w:
                    rules2[w] = wrong
                break

    # ---- level 3 rules: 语义翻转 ----
    rules3 = {w: v for w, v in CURATED_L3.items() if w in freq and v != w}

    # ---- dictionary ----
    entries = {}
    words_by_key = defaultdict(list)
    for w, fr in base:
        syls = word_syllables(w)
        if not syls:
            continue
        key = "".join(syls)
        entries[(key, w)] = max(entries.get((key, w), 0), fr)
        words_by_key[key].append((w, fr))

    # 每个拼音键把多个「差不多」错词变体加权到前排；有精修词时以精修词为主词
    # 精修变体(如 好滴/好的、阔以/可以)可能只是近音, 无条件按主词拼音加权;
    # 自动生成的变体必须严格同音才加权, 避免串到别的拼音下。
    boosted = 0
    for key, words in words_by_key.items():
        words.sort(key=lambda x: (-x[1], x[0]))
        head = words[0][0]
        for w, fr in words:
            if w in CURATED_L1:
                head = w
                break
        curated_wrong = CURATED_L1.get(head)
        pool = []
        if curated_wrong:
            pool.append(curated_wrong)
        for v in rules1.get(head, []):
            pool.append(v)
        for w, fr in words[:10]:
            if w == head:
                continue
            vs = rules1.get(w)
            if vs:
                pool.append(vs[0])

        seen = set()
        candidates = []
        for v in pool:
            if v in seen or v == head:
                continue
            seen.add(v)
            if v == curated_wrong:
                candidates.append(v)
            else:
                syls = word_syllables(v)
                if syls and "".join(syls) == key:
                    candidates.append(v)
            if len(candidates) >= BOOST_VARIANTS_PER_KEY:
                break
        if not candidates:
            continue
        top_score = words[0][1] * 3 + 5000
        span = max(1, (top_score - words[0][1]) // (BOOST_VARIANTS_PER_KEY + 2))
        for rank, wrong in enumerate(candidates):
            score = max(words[0][1] + 1, top_score - rank * span)
            entries[(key, wrong)] = max(entries.get((key, wrong), 0), score)
            boosted += 1

    # ---- 单字候选: 单音节输入也能像常规输入法一样选字 ----
    char_freq = load_char_freq(args.jieba)
    common = common_chars()

    pool_cache = {}

    def char_pool(syl):
        """该音节的常用同音字(按字频降序, 只用常用简体字, 排除多音误判)。"""
        if syl not in pool_cache:
            pool = []
            for c in chars_by_syl.get(syl, ()):
                if c not in common:
                    continue
                fr = char_freq.get(c, 0)
                if fr < 50:
                    continue
                py = lazy_pinyin(c, style=Style.NORMAL, errors="ignore")
                if py and py[0] == syl:
                    pool.append((fr, c))
            pool.sort(reverse=True)
            pool_cache[syl] = pool
        return pool_cache[syl]

    single_added = 0
    single_chars = set()
    for syl in chars_by_syl:
        for fr, ch in char_pool(syl)[:SINGLE_CHAR_PER_SYLLABLE]:
            if (syl, ch) not in entries:
                entries[(syl, ch)] = fr
                single_added += 1
            single_chars.add(ch)

    # 单字精修变体规则
    for ch, wrong in CURATED_L1_CHAR.items():
        if ch in single_chars and wrong != ch:
            rules1.setdefault(ch, []).insert(0, wrong)

    # ---- 合成同音词: 给常用拼音键补足候选, 让候选窗可以一页页翻 ----
    rank_of = {w: i for i, (w, _) in enumerate(base)}
    supplement_set = set(SUPPLEMENT)

    existing_by_key = defaultdict(set)
    lowest_by_key = {}
    for (k, w), sc in entries.items():
        existing_by_key[k].add(w)
        if k not in lowest_by_key or sc < lowest_by_key[k]:
            lowest_by_key[k] = sc

    synth_added = 0
    synth_keys = 0
    for key, words in words_by_key.items():
        common_key = min(rank_of.get(w, 10 ** 9) for w, _ in words) < SYNTH_KEY_LIMIT
        if not common_key and not any(w in supplement_set for w, _ in words):
            continue
        syls = word_syllables(words[0][0])
        if not syls or len(syls) < 2:
            continue
        pools = [[c for _, c in char_pool(s)[:8]] for s in syls]
        if any(len(p) < 2 for p in pools):
            continue
        existing = existing_by_key[key]
        want = TARGET_CANDS_PER_KEY - len(existing)
        if want <= 0:
            continue
        rnd = random.Random(int(hashlib.md5(("synth:" + key).encode("utf-8")).hexdigest()[:8], 16))
        score = min(lowest_by_key[key], SYNTH_SCORE_CAP)
        added_here = 0
        tries = 0
        while added_here < want and tries < want * 40:
            tries += 1
            combo = "".join(rnd.choice(p) for p in pools)
            if combo in existing:
                continue
            existing.add(combo)
            score = max(1, int(score * 0.9))
            entries[(key, combo)] = score
            added_here += 1
            synth_added += 1
        if added_here:
            synth_keys += 1

    # ---- write dict ----
    rows = sorted(entries.items(), key=lambda kv: (kv[0][0], -kv[1], kv[0][1]))
    dict_path = os.path.join(args.out, "chabuduo.dict.tsv")
    with open(dict_path, "w", encoding="utf-8", newline="\n") as f:
        for (key, word), score in rows:
            f.write(f"{key}\t{word}\t{score}\n")

    # ---- write rules ----
    rules_path = os.path.join(args.out, "chabuduo.rules.tsv")
    rule_rows = []
    for w, vs in rules1.items():
        for v in vs:  # 同一 (right, level 1) 可有多行, 第一个为精修/首选变体
            rule_rows.append((w, v, 1))
    for w, v in rules2.items():
        rule_rows.append((w, v, 2))
    for w, v in rules3.items():
        rule_rows.append((w, v, 3))
    # 同一 (level, right) 的多行保持插入顺序, 保证首选变体在前
    rule_rows.sort(key=lambda r: (r[2], r[0]))
    with open(rules_path, "w", encoding="utf-8", newline="\n") as f:
        for w, v, lv in rule_rows:
            f.write(f"{w}\t{v}\t{lv}\n")

    l1_variant_rows = sum(len(vs) for vs in rules1.values())
    stats = {
        "words_in_dict": len(entries),
        "pinyin_keys": len({k for k, _ in entries}),
        "single_char_entries": single_added,
        "synth_homophones": synth_added,
        "synth_keys": synth_keys,
        "boosted_wrong_candidates": boosted,
        "rules_level1_words": len(rules1),
        "rules_level1": l1_variant_rows,
        "avg_l1_variants_per_word": round(l1_variant_rows / max(1, len(rules1)), 2),
        "rules_level2": len(rules2),
        "rules_level3": len(rules3),
        "curated_l1_applied": sum(1 for w in CURATED_L1 if w in rules1),
        "curated_l3_applied": len(rules3),
        "supplement_added": added,
        "dict_bytes": os.path.getsize(dict_path),
        "rules_bytes": os.path.getsize(rules_path),
    }
    with open(os.path.join(args.out, "stats.json"), "w", encoding="utf-8") as f:
        json.dump(stats, f, ensure_ascii=False, indent=2)
    print(json.dumps(stats, ensure_ascii=False, indent=2))

    # ---- preview ----
    by_key = defaultdict(list)
    for (key, word), score in entries.items():
        by_key[key].append((score, word))
    for key in ("shoudao", "zhidao", "haode", "xianzai", "zhichi", "shibushi", "keyi", "jintian", "xiexie", "zaijian"):
        top = sorted(by_key.get(key, []), reverse=True)[:6]
        print(f"[cand] {key:<10} -> " + "  ".join(f"{w}({s})" for s, w in top))


if __name__ == "__main__":
    main()
