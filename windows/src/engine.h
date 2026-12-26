#pragma once

#include <array>
#include <random>
#include <string>
#include <unordered_map>
#include <vector>

struct ChabuduoWord {
    std::wstring word;
    int score;
};

/**
 * 差不多引擎（Windows 端）：
 *   - 加载与 Android/macOS 共用的 chabuduo.dict.tsv / chabuduo.rules.tsv
 *   - 前缀查找候选（错词已被反向加权到前排）
 *   - 三档纠错规则查找 + 「越用越不懂你」词频记忆
 */
class ChabuduoEngine {
public:
    bool Load(const std::wstring& dir);
    bool loaded() const { return loaded_; }

    std::vector<std::wstring> Candidates(const std::wstring& input, size_t limit = 60) const;
    std::wstring VariantFor(const std::wstring& word, int level) const;
    bool ShouldCorrupt(int level, bool smartLearning, int useCount);
    void RecordUse(const std::wstring& word) { ++useCounts_[word]; }
    int UseCount(const std::wstring& word) const;

private:
    bool loaded_ = false;
    std::unordered_map<std::wstring, std::vector<ChabuduoWord>> table_;
    std::vector<std::wstring> keys_;
    std::array<std::unordered_map<std::wstring, std::vector<std::wstring>>, 3> rules_;
    std::unordered_map<std::wstring, int> useCounts_;
    mutable std::mt19937 rng_{std::random_device{}()};
};
