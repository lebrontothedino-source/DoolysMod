#pragma once
// Learns decoration from example blocks and reapplies it by neighbour shape.
#include <cmath>
#include <map>
#include <random>
#include <set>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

namespace style {
using Pos = std::pair<int,int>;
struct Item { float x, y; std::string data; };

inline int mask(std::set<Pos> const& b, Pos p) {
    auto [x, y] = p;
    return (b.count({x, y+30}) ? 1 : 0) | (b.count({x+30, y}) ? 2 : 0) |
           (b.count({x, y-30}) ? 4 : 0) | (b.count({x-30, y}) ? 8 : 0);
}

// Replaces position and editor layer in an object string.
inline std::string place(std::string const& obj, float x, float y, int layer) {
    std::stringstream in(obj);
    std::string k, v, out;
    bool layered = false;
    while (std::getline(in, k, ',') && std::getline(in, v, ',')) {
        if (!v.empty() && v.back() == ';') v.pop_back();
        if (k == "2") v = std::to_string(x);
        if (k == "3") v = std::to_string(y);
        if (k == "20") { v = std::to_string(layer); layered = true; }
        out += (out.empty() ? "" : ",") + k + "," + v;
    }
    if (!layered) out += ",20," + std::to_string(layer);
    return out;
}

// One line per example block: shape, then "dx|dy|object" for each decoration.
inline std::string learn(std::set<Pos> const& blocks, std::vector<Item> const& decos) {
    std::map<Pos, std::string> found;
    for (auto const& d : decos) {
        float best = 46.f * 46.f;
        Pos anchor{};
        bool ok = false;
        for (auto const& b : blocks) {
            float dx = d.x - b.first, dy = d.y - b.second, dist = dx*dx + dy*dy;
            if (dist < best) { best = dist; anchor = b; ok = true; }
        }
        if (ok) found[anchor] += "\t" + std::to_string(d.x - anchor.first) + "|" +
                                 std::to_string(d.y - anchor.second) + "|" + d.data;
    }
    std::string out;
    for (auto const& [pos, items] : found) out += std::to_string(mask(blocks, pos)) + items + "\n";
    return out;
}

inline std::string apply(std::string const& saved, std::set<Pos> const& all, std::set<Pos> const& targets,
                         int layer, unsigned seed, int& count,
                         int density = 100, bool noRepeat = true) {
    std::vector<std::pair<int, std::string>> variants;
    std::stringstream in(saved);
    std::string line;
    while (std::getline(in, line)) {
        auto tab = line.find('\t');
        if (tab != std::string::npos) variants.push_back({std::stoi(line.substr(0, tab)), line.substr(tab+1)});
    }
    std::string out;
    std::mt19937 rng(seed);
    if (variants.empty()) return out;
    std::map<Pos, std::string const*> used;
    for (auto const& p : targets) {
        int shape = mask(all, p), best = 99;
        std::vector<std::string const*> pick;
        for (auto const& [m, items] : variants) {
            int diff = 0;
            for (int bit = 0; bit < 4; ++bit) diff += ((m ^ shape) >> bit) & 1;
            if (diff < best) { best = diff; pick.clear(); }
            if (diff == best) pick.push_back(&items);
        }
        if (static_cast<int>(rng() % 100) >= density) continue;
        std::size_t index = rng() % pick.size();
        if (noRepeat) {
            // Try not to match the block to the left or below.
            for (std::size_t tries = 0; tries < pick.size(); ++tries) {
                auto left = used.find({p.first-30, p.second}), below = used.find({p.first, p.second-30});
                if ((left == used.end() || *left->second != *pick[index]) &&
                    (below == used.end() || *below->second != *pick[index])) break;
                index = (index + 1) % pick.size();
            }
        }
        used[p] = pick[index];
        std::stringstream items(*pick[index]);
        std::string item;
        while (std::getline(items, item, '\t')) {
            auto a = item.find('|'), b = item.find('|', a+1);
            out += place(item.substr(b+1), p.first + std::stof(item.substr(0, a)),
                         p.second + std::stof(item.substr(a+1, b-a-1)), layer) + ";";
            ++count;
        }
    }
    return out;
}

// Built-in styles: 0 tech, 1 hell, 2 modern.
inline std::string builtin(int kind) {
    std::string out;
    auto item = [](float dx, float dy, float sx, float sy, int color, int z, int rot) {
        auto n = [](float v) { return std::to_string(v); };
        return "\t" + n(dx) + "|" + n(dy) + "|1,1,2,0,3,0,121,1,128," + n(sx) + ",129," + n(sy) +
               ",21," + std::to_string(color) + ",24," + std::to_string(z) + ",6," + std::to_string(rot);
    };
    int const main = kind == 1 ? 10 : 11, accent = kind == 1 ? 11 : 10;
    for (int m = 0; m < 16; ++m) {
        for (int v = 0; v < 3; ++v) {
            std::string line = std::to_string(m);
            float const thick = kind == 2 ? .06f : .14f;
            if (!(m & 1)) line += item(0, 13.5f, 1, thick, 10, 3, 0);
            if (!(m & 2)) line += item(13.5f, 0, thick, 1, 10, 3, 0);
            if (!(m & 4)) line += item(0, -13.5f, 1, thick, 10, 3, 0);
            if (!(m & 8)) line += item(-13.5f, 0, thick, 1, 10, 3, 0);
            if (kind == 0) line += v == 0 ? item(0, 0, .6f, .6f, main, 3, 0) + item(0, 0, .2f, .2f, accent, 5, 0)
                                 : v == 1 ? item(0, 5, .7f, .1f, accent, 3, 0) + item(0, -5, .7f, .1f, accent, 3, 0)
                                          : item(0, 0, .1f, 1, main, 3, 45);
            if (kind == 1) line += item(0, 0, .25f * (v+1), .25f * (v+1), accent, 3, 45);
            if (kind == 1 && !(m & 1) && v == 2) line += item(0, 22, .3f, .3f, main, -1, 45);
            if (kind == 2) line += item(0, 0, .75f - .15f * v, .75f - .15f * v, main, 3, 0);
            out += line + "\n";
        }
    }
    return out;
}
}
