#include "tree_codec.hpp"

#include <charconv>
#include <stdexcept>
#include <unordered_map>
#include <unordered_set>

namespace trees {
namespace {

struct Slot {
    int parent;
    bool right = false;
};

struct Frame {
    Slot slot;
    std::size_t begin;
    std::size_t end;
};

class Tokens {
public:
    explicit Tokens(std::string_view input) : remaining(input) {}

    bool next(std::string_view& token) {
        constexpr std::string_view whitespace = " \t\r\n\f\v";
        const auto start = remaining.find_first_not_of(whitespace);
        if (start == std::string_view::npos) {
            return false;
        }
        remaining.remove_prefix(start);
        const auto end = remaining.find_first_of(whitespace);
        token = remaining.substr(0, end);
        remaining.remove_prefix(token.size());
        return true;
    }

private:
    std::string_view remaining;
};

void check_wire_size(std::string_view wire) {
    if (wire.size() > max_wire_bytes) {
        throw std::invalid_argument("wire byte limit exceeded");
    }
}

std::int32_t read_value(std::string_view token) {
    std::int32_t value = 0;
    const auto end = token.data() + token.size();
    const auto result = std::from_chars(token.data(), end, value);
    if (result.ec != std::errc{} || result.ptr != end) {
        throw std::invalid_argument("invalid signed 32-bit integer");
    }
    return value;
}

void append_word(std::string& part, std::string_view word) {
    if (!part.empty()) {
        part.push_back(' ');
    }
    part.append(word);
}

int attach(Tree& tree, Slot slot, std::int32_t value) {
    if (tree.nodes.size() == max_nodes) {
        throw std::invalid_argument("node limit exceeded");
    }
    const auto index = static_cast<int>(tree.nodes.size());
    tree.nodes.push_back({value});
    if (slot.parent == null_index) {
        tree.root = index;
    } else {
        auto& parent = tree.nodes[slot.parent];
        (slot.right ? parent.right : parent.left) = index;
    }
    return index;
}

void record_work(DecodeStats* stats, std::size_t pending) {
    if (stats != nullptr) {
        ++stats->work_items;
        if (pending > stats->peak_pending) {
            stats->peak_pending = pending;
        }
    }
}

}  // namespace

std::string encode_markers(const Tree& tree) {
    if (tree.nodes.size() > max_nodes) {
        throw std::invalid_argument("node limit exceeded");
    }
    std::string wire;
    std::vector<int> pending{tree.root};
    while (!pending.empty()) {
        const int index = pending.back();
        pending.pop_back();
        if (index == null_index) {
            append_word(wire, "#");
            continue;
        }
        const auto& node = tree.nodes[index];
        append_word(wire, std::to_string(node.value));
        pending.push_back(node.right);
        pending.push_back(node.left);
    }
    return wire;
}

Tree decode_markers(std::string_view wire, DecodeStats* stats) {
    check_wire_size(wire);
    if (stats != nullptr) {
        *stats = {};
    }
    Tree tree;
    std::vector<Slot> pending{{null_index}};
    Tokens tokens(wire);
    std::string_view token;
    while (tokens.next(token)) {
        if (pending.empty()) {
            throw std::invalid_argument("extra token after tree");
        }
        record_work(stats, pending.size());
        const auto slot = pending.back();
        pending.pop_back();
        if (token != "#") {
            const auto node = attach(tree, slot, read_value(token));
            pending.push_back({node, true});
            pending.push_back({node, false});
        }
    }
    if (!pending.empty()) {
        throw std::invalid_argument("tree ended with unfilled slots");
    }
    if (stats != nullptr) {
        stats->tokens = stats->work_items;
    }
    return tree;
}

std::string encode_pair(const Tree& tree) {
    if (tree.nodes.size() > max_nodes) {
        throw std::invalid_argument("node limit exceeded");
    }
    std::string preorder;
    std::string inorder;
    std::unordered_set<std::int32_t> seen;
    std::vector<int> pending;
    if (tree.root != null_index) {
        pending.push_back(tree.root);
    }
    while (!pending.empty()) {
        const auto& node = tree.nodes[pending.back()];
        pending.pop_back();
        if (!seen.insert(node.value).second) {
            throw std::invalid_argument("pair encoding requires unique values");
        }
        append_word(preorder, std::to_string(node.value));
        if (node.right != null_index) {
            pending.push_back(node.right);
        }
        if (node.left != null_index) {
            pending.push_back(node.left);
        }
    }
    int current = tree.root;
    while (current != null_index || !pending.empty()) {
        while (current != null_index) {
            pending.push_back(current);
            current = tree.nodes[current].left;
        }
        current = pending.back();
        pending.pop_back();
        const auto& node = tree.nodes[current];
        append_word(inorder, std::to_string(node.value));
        current = node.right;
    }
    preorder.push_back('|');
    preorder += inorder;
    return preorder;
}

Tree decode_pair(std::string_view wire, DecodeStats* stats) {
    check_wire_size(wire);
    if (stats != nullptr) {
        *stats = {};
    }
    const auto separator = wire.find('|');
    if (separator == std::string_view::npos ||
        wire.find('|', separator + 1) != std::string_view::npos) {
        throw std::invalid_argument("expected one pair separator");
    }
    Tokens inorder(wire.substr(separator + 1));
    std::unordered_map<std::int32_t, std::size_t> positions;
    std::string_view token;
    while (inorder.next(token)) {
        if (positions.size() == max_nodes) {
            throw std::invalid_argument("node limit exceeded");
        }
        const auto next_position = positions.size();
        if (!positions.emplace(read_value(token), next_position).second) {
            throw std::invalid_argument("duplicate inorder value");
        }
    }

    Tree tree;
    tree.nodes.reserve(positions.size());
    Tokens preorder(wire.substr(0, separator));
    std::vector<Frame> pending;
    if (!positions.empty()) {
        pending.push_back({{null_index}, 0, positions.size()});
    }
    while (!pending.empty()) {
        record_work(stats, pending.size());
        const auto frame = pending.back();
        pending.pop_back();
        if (!preorder.next(token)) {
            throw std::invalid_argument("preorder ended with unfilled ranges");
        }
        const auto value = read_value(token);
        const auto position = positions.find(value);
        if (position == positions.end() || position->second < frame.begin ||
            position->second >= frame.end) {
            throw std::invalid_argument("preorder root outside its inorder range");
        }
        const auto pivot = position->second;
        const auto node = attach(tree, frame.slot, value);
        if (pivot + 1 < frame.end) {
            pending.push_back({{node, true}, pivot + 1, frame.end});
        }
        if (frame.begin < pivot) {
            pending.push_back({{node, false}, frame.begin, pivot});
        }
    }
    if (preorder.next(token)) {
        throw std::invalid_argument("extra preorder value");
    }
    if (stats != nullptr) {
        stats->tokens = 2 * tree.nodes.size();
        stats->index_entries = positions.size();
    }
    return tree;
}

}  // namespace trees
