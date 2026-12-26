#include "engine.h"

#include <windows.h>

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <unordered_set>

namespace {

std::wstring Utf8ToWide(const std::string& s) {
    if (s.empty()) return std::wstring();
    int len = MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0);
    std::wstring out(len, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), &out[0], len);
    return out;
}

bool ReadAllBytes(const std::wstring& path, std::string& out) {
    std::ifstream in{std::filesystem::path(path), std::ios::binary};
    if (!in) return false;
    in.seekg(0, std::ios::end);
    std::streamoff size = in.tellg();
    if (size <= 0) return false;
    in.seekg(0, std::ios::beg);
    out.resize((size_t)size);
    in.read(&out[0], size);
    return true;
}

std::vector<std::string> SplitTabs(const std::string& line) {
    std::vector<std::string> parts;
    size_t start = 0;
    while (true) {
        size_t pos = line.find('\t', start);
        if (pos == std::string::npos) {
            parts.push_back(line.substr(start));
            break;
        }
        parts.push_back(line.substr(start, pos - start));
        start = pos + 1;
    }
    return parts;
}

std::string TrimCr(std::string s) {
    while (!s.empty() && (s.back() == '\r' || s.back() == '\n')) s.pop_back();
    return s;
}

}  // namespace

bool ChabuduoEngine::Load(const std::wstring& dir) {
    if (loaded_) return true;

    std::string bytes;
    if (!ReadAllBytes(dir + L"\\chabuduo.dict.tsv", bytes)) return false;

    std::istringstream dictStream(bytes);
    std::string line;
    while (std::getline(dictStream, line)) {
        line = TrimCr(line);
        if (line.empty()) continue;
        auto parts = SplitTabs(line);
        if (parts.size() < 3) continue;
        int score = 0;
        try {
            score = std::stoi(parts[2]);
        } catch (...) {
            continue;
        }
        std::wstring key = Utf8ToWide(parts[0]);
        std::wstring word = Utf8ToWide(parts[1]);
        if (key.empty() || word.empty()) continue;
        table_[key].push_back({word, score});
    }

    keys_.reserve(table_.size());
    for (auto& kv : table_) {
        keys_.push_back(kv.first);
        auto& list = kv.second;
        std::sort(list.begin(), list.end(), [](const ChabuduoWord& a, const ChabuduoWord& b) {
            if (a.score != b.score) return a.score > b.score;
            return a.word < b.word;
        });
    }
    std::sort(keys_.begin(), keys_.end());

    bytes.clear();
    if (ReadAllBytes(dir + L"\\chabuduo.rules.tsv", bytes)) {
        std::istringstream rulesStream(bytes);
        while (std::getline(rulesStream, line)) {
            line = TrimCr(line);
            if (line.empty()) continue;
            auto parts = SplitTabs(line);
            if (parts.size() < 3) continue;
            int level = 0;
            try {
                level = std::stoi(parts[2]);
            } catch (...) {
                continue;
            }
            if (level < 1 || level > 3) continue;
            std::wstring right = Utf8ToWide(parts[0]);
            std::wstring wrong = Utf8ToWide(parts[1]);
            if (right.empty() || wrong.empty() || right == wrong) continue;
            rules_[level - 1][right].push_back(wrong);
        }
    }

    loaded_ = !table_.empty();
    return loaded_;
}

std::vector<std::wstring> ChabuduoEngine::Candidates(const std::wstring& input, size_t limit) const {
    std::vector<std::wstring> out;
    if (input.empty() || keys_.empty()) return out;

    auto it = std::lower_bound(keys_.begin(), keys_.end(), input);
    std::vector<ChabuduoWord> collected;
    collected.reserve(128);
    int matchedKeys = 0;
    for (; it != keys_.end() && matchedKeys < 24; ++it, ++matchedKeys) {
        if (it->compare(0, input.size(), input) != 0) break;
        auto found = table_.find(*it);
        if (found == table_.end()) continue;
        for (const auto& e : found->second) {
            collected.push_back(e);
            if (collected.size() >= 500) break;
        }
    }
    std::sort(collected.begin(), collected.end(), [](const ChabuduoWord& a, const ChabuduoWord& b) {
        if (a.score != b.score) return a.score > b.score;
        return a.word < b.word;
    });
    std::unordered_set<std::wstring> seen;
    seen.reserve(collected.size());
    for (const auto& e : collected) {
        if (seen.insert(e.word).second) {
            out.push_back(e.word);
            if (out.size() >= limit) break;
        }
    }
    return out;
}

std::wstring ChabuduoEngine::VariantFor(const std::wstring& word, int level) const {
    int lv = level < 1 ? 1 : (level > 3 ? 3 : level);
    for (int cur = lv; cur >= 1; --cur) {
        auto it = rules_[cur - 1].find(word);
        if (it == rules_[cur - 1].end() || it->second.empty()) continue;
        const auto& list = it->second;
        if (list.size() == 1) return list[0];
        // 首选变体带权 50%, 其余变体平分, 让同一个词每次改得不一样
        std::uniform_real_distribution<double> pick(0.0, 1.0);
        if (pick(rng_) < 0.5) return list[0];
        std::uniform_int_distribution<size_t> idx(1, list.size() - 1);
        return list[idx(rng_)];
    }
    return std::wstring();
}

bool ChabuduoEngine::ShouldCorrupt(int level, bool smartLearning, int useCount) {
    double base = 0.40;
    if (level == 2) base = 0.55;
    else if (level >= 3) base = 0.70;
    double p = base;
    if (smartLearning) {
        if (useCount >= 3) p += 0.50;
        else if (useCount >= 1) p += 0.15;
    }
    if (p > 1.0) p = 1.0;
    std::uniform_real_distribution<double> dist(0.0, 1.0);
    return dist(rng_) < p;
}

int ChabuduoEngine::UseCount(const std::wstring& word) const {
    auto it = useCounts_.find(word);
    return it == useCounts_.end() ? 0 : it->second;
}
