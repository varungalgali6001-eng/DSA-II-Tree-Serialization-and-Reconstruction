#include "tree_codec.hpp"

#include <algorithm>
#include <chrono>
#include <iomanip>
#include <iostream>
#include <limits>
#include <stdexcept>

using namespace trees;

namespace {

using Decoder = Tree (*)(std::string_view, DecodeStats*);

void require(bool condition, std::string_view description) {
    if (!condition) {
        throw std::runtime_error(std::string(description));
    }
}

bool rejects(Decoder decoder, std::string_view wire, std::string_view reason) {
    try {
        decoder(wire, nullptr);
    } catch (const std::invalid_argument& error) {
        return reason == error.what();
    }
    return false;
}

// Breadth-first value/shape fingerprint, used independently of preorder.
std::string level_order(const Tree& tree) {
    std::vector<int> queue{tree.root};
    std::vector<std::string> values;
    for (std::size_t front = 0; front < queue.size(); ++front) {
        const int index = queue[front];
        if (index == null_index) {
            values.emplace_back("#");
        } else {
            const auto& node = tree.nodes.at(index);
            values.push_back(std::to_string(node.value));
            queue.push_back(node.left);
            queue.push_back(node.right);
        }
    }
    while (values.size() > 1 && values.back() == "#") {
        values.pop_back();
    }
    std::string out;
    for (const auto& word : values) {
        if (!out.empty()) {
            out.push_back(' ');
        }
        out += word;
    }
    return out;
}

bool same_tree(const Tree& original, const Tree& decoded) {
    if (original.nodes.size() != decoded.nodes.size()) {
        return false;
    }
    std::vector<std::pair<int, int>> work{{original.root, decoded.root}};
    for (std::size_t front = 0; front < work.size(); ++front) {
        const auto [expected, actual] = work[front];
        if (expected == null_index || actual == null_index) {
            if (expected != actual) {
                return false;
            }
            continue;
        }
        const auto& a = original.nodes.at(expected);
        const auto& b = decoded.nodes.at(actual);
        if (a.value != b.value) {
            return false;
        }
        work.emplace_back(a.left, b.left);
        work.emplace_back(a.right, b.right);
    }
    return true;
}

enum class Shape { complete, left_chain, right_chain };

Tree fixture(int count, Shape shape) {
    Tree tree;
    if (count == 0) {
        return tree;
    }
    tree.root = 0;
    tree.nodes.reserve(count);
    for (int i = 0; i < count; ++i) {
        tree.nodes.push_back({i});
    }
    // Build by parent links, independently of either traversal algorithm.
    for (int child = 1; child < count; ++child) {
        if (shape == Shape::complete) {
            auto& parent = tree.nodes[(child - 1) / 2];
            (child % 2 == 1 ? parent.left : parent.right) = child;
        } else {
            auto& parent = tree.nodes[child - 1];
            (shape == Shape::left_chain ? parent.left : parent.right) = child;
        }
    }
    return tree;
}

void run_tests() {
    struct Example {
        const char* name;
        Tree tree;
        const char* markers;
        const char* pair;
        const char* bfs;
    };
    const Example examples[] = {
        {"empty", {}, "#", "|", "#"},
        {"one node", {{{42}}, 0}, "42 # #", "42|42", "42"},
        {"branching", {{{8, 1, 2}, {3, null_index, 3}, {10}, {6}}, 0},
         "8 3 # 6 # # 10 # #", "8 3 6 10|3 6 8 10", "8 3 10 # 6"},
        {"left skew", fixture(3, Shape::left_chain), "0 1 2 # # # #", "0 1 2|2 1 0", "0 1 # 2"},
        {"right skew", fixture(3, Shape::right_chain), "0 # 1 # 2 # #", "0 1 2|0 1 2", "0 # 1 # 2"},
        {"signed limits", {{{0, 1, 2}, {std::numeric_limits<std::int32_t>::min()},
                           {std::numeric_limits<std::int32_t>::max()}}, 0},
         "0 -2147483648 # # 2147483647 # #", "0 -2147483648 2147483647|-2147483648 0 2147483647",
         "0 -2147483648 2147483647"},
        {"duplicate left", {{{7, 1}, {7}}, 0}, "7 7 # # #", nullptr, "7 7"},
        {"duplicate right", {{{7, null_index, 1}, {7}}, 0}, "7 # 7 # #", nullptr, "7 # 7"},
    };
    int groups = 0;
    for (const auto& e : examples) {
        require(encode_markers(e.tree) == e.markers, e.name);
        require(level_order(decode_markers(e.markers)) == e.bfs, e.name);
        if (e.pair != nullptr) {
            require(encode_pair(e.tree) == e.pair, e.name);
            require(level_order(decode_pair(e.pair)) == e.bfs, e.name);
        } else {
            bool caught = false;
            try {
                encode_pair(e.tree);
            } catch (const std::invalid_argument& error) {
                caught = std::string_view(error.what()) == "pair encoding requires unique values";
            }
            require(caught, e.name);
        }
        std::cout << "PASS  " << e.name << "  | BFS " << e.bfs << '\n';
        ++groups;
    }
    require(level_order(decode_markers(" \t42  #\n# ")) == "42", "marker whitespace");
    require(level_order(decode_pair(" 42 \t|\n 42 ")) == "42", "pair whitespace");
    std::cout << "PASS  ASCII whitespace in both formats\n";
    ++groups;

    struct Invalid {
        const char* name;
        Decoder decode;
        const char* wire;
        const char* error;
    };
    const Invalid invalid[] = {
        {"missing root token", decode_markers, "", "tree ended with unfilled slots"},
        {"truncated", decode_markers, "8 #", "tree ended with unfilled slots"},
        {"extra token", decode_markers, "# 9", "extra token after tree"},
        {"overflow", decode_markers, "2147483648 # #", "invalid signed 32-bit integer"},
        {"underflow", decode_markers, "-2147483649 # #", "invalid signed 32-bit integer"},
        {"partial integer", decode_markers, "1x # #", "invalid signed 32-bit integer"},
        {"missing separator", decode_pair, "1 1", "expected one pair separator"},
        {"repeated separator", decode_pair, "1||1", "expected one pair separator"},
        {"duplicate inorder", decode_pair, "7 7|7 7", "duplicate inorder value"},
        {"duplicate preorder", decode_pair, "1 1|1 2", "preorder root outside its inorder range"},
        {"unequal sets", decode_pair, "1 3|1 2", "preorder root outside its inorder range"},
        {"inconsistent order", decode_pair, "1 3 2|2 1 3", "preorder root outside its inorder range"},
        {"short preorder", decode_pair, "1|1 2", "preorder ended with unfilled ranges"},
        {"long preorder", decode_pair, "1 2|1", "extra preorder value"},
        {"invalid inorder token", decode_pair, "1|#", "invalid signed 32-bit integer"},
    };
    for (const auto& e : invalid) {
        require(rejects(e.decode, e.wire, e.error), e.name);
        std::cout << "PASS  " << e.name << "  | " << e.error << '\n';
        ++groups;
    }
    const auto deep = fixture(static_cast<int>(max_nodes), Shape::left_chain);
    require(same_tree(deep, decode_markers(encode_markers(deep))), "maximum-depth marker tree");
    const auto pair_wire = encode_pair(deep);
    require(same_tree(deep, decode_pair(pair_wire)), "maximum-depth pair tree");
    std::cout << "PASS  100,000-node left chain in both formats\n";
    ++groups;

    std::string too_many;
    for (std::size_t i = 0; i <= max_nodes; ++i) {
        too_many += "0 ";
    }
    require(rejects(decode_markers, too_many, "node limit exceeded"), "marker node cap");
    require(rejects(decode_pair, pair_wire + " 100000", "node limit exceeded"), "pair node cap");
    std::cout << "PASS  rejection at 100,001 node tokens in both formats\n";
    ++groups;

    std::string wire(max_wire_bytes, ' ');
    wire.back() = '#';
    require(decode_markers(wire).nodes.empty(), "marker exact byte cap");
    wire.back() = '|';
    require(decode_pair(wire).nodes.empty(), "pair exact byte cap");
    wire.push_back(' ');
    require(rejects(decode_markers, wire, "wire byte limit exceeded"), "marker byte cap");
    require(rejects(decode_pair, wire, "wire byte limit exceeded"), "pair byte cap");
    std::cout << "PASS  byte cap boundary in both formats\n";
    ++groups;
    std::cout << "SUMMARY  " << groups << '/' << groups << " test groups passed\n";
}

void benchmark() {
    using Clock = std::chrono::steady_clock;
    struct Workload { const char* label; Shape shape; };
    struct Codec { const char* label; Decoder decode; };
    const Workload workloads[] = {{"complete", Shape::complete},
                                  {"left", Shape::left_chain},
                                  {"right", Shape::right_chain}};
    const Codec codecs[] = {{"markers", decode_markers}, {"pair", decode_pair}};
    std::cout << "shape,n,codec,trial,decode_us,bytes,value_or_null_tokens,"
                 "work_items,peak_pending,index_entries,status\n";
    std::cout << std::fixed << std::setprecision(3);
    for (const auto& workload : workloads) {
        for (int n : {127, 1023, 8191, 65535}) {
            const auto original = fixture(n, workload.shape);
            const std::string wire[] = {encode_markers(original), encode_pair(original)};
            DecodeStats stats[2];
            for (int i = 0; i < 2; ++i) {
                // This checked decode also warms up the allocator and collects counters.
                const auto restored = codecs[i].decode(wire[i], &stats[i]);
                require(same_tree(original, restored), "instrumented decode");
                const auto expected = i == 0 ? 2 * original.nodes.size() + 1 : original.nodes.size();
                require(stats[i].work_items == expected, "unexpected work count");
            }
            for (int trial = 1; trial <= 9; ++trial) {
                for (int order = 0; order < 2; ++order) {
                    const int i = (order + trial - 1) % 2;
                    const auto start = Clock::now();
                    const auto restored = codecs[i].decode(wire[i], nullptr);
                    const auto finish = Clock::now();
                    require(same_tree(original, restored), "timed decode");
                    const auto micros = std::chrono::duration<double, std::micro>(finish - start).count();
                    const auto& s = stats[i];
                    std::cout << workload.label << ',' << n << ',' << codecs[i].label << ','
                              << trial << ',' << micros << ',' << wire[i].size() << ','
                              << s.tokens << ',' << s.work_items << ',' << s.peak_pending
                              << ',' << s.index_entries << ",PASS\n";
                }
            }
        }
    }
}

void demo() {
    const Tree tree{{{8, 1, 2}, {3, null_index, 3}, {10}, {6}}, 0};
    const auto markers = encode_markers(tree);
    const auto pair = encode_pair(tree);
    std::cout << "Preorder with null markers: " << markers << '\n'
              << "Preorder and inorder:      " << pair << '\n'
              << "Rebuilt marker tree (BFS): " << level_order(decode_markers(markers)) << '\n'
              << "Rebuilt pair tree (BFS):   " << level_order(decode_pair(pair)) << '\n';
}

}  // namespace

int main(int argc, char** argv) {
    if (argc != 2) {
        std::cerr << "Usage: tree_study demo|test|bench\n";
        return 2;
    }
    try {
        const std::string_view mode = argv[1];
        if (mode == "demo") {
            demo();
        } else if (mode == "test") {
            run_tests();
        } else if (mode == "bench") {
            benchmark();
        } else {
            std::cerr << "Unknown command. Use demo, test, or bench.\n";
            return 2;
        }
    } catch (const std::exception& error) {
        std::cerr << "FAILED: " << error.what() << '\n';
        return 1;
    }
}
