#ifndef TREE_CODEC_HPP
#define TREE_CODEC_HPP

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace trees {

constexpr int null_index = -1;
constexpr std::size_t max_nodes = 100'000;
constexpr std::size_t max_wire_bytes = 4'000'000;

struct Node {
    std::int32_t value;
    int left = null_index;
    int right = null_index;
};

struct Tree {
    std::vector<Node> nodes;
    int root = null_index;
};

struct DecodeStats {
    std::size_t tokens = 0;
    std::size_t work_items = 0;
    std::size_t peak_pending = 0;
    std::size_t index_entries = 0;
};

std::string encode_markers(const Tree& tree);
Tree decode_markers(std::string_view wire, DecodeStats* stats = nullptr);
std::string encode_pair(const Tree& tree);
Tree decode_pair(std::string_view wire, DecodeStats* stats = nullptr);

}  // namespace trees
#endif
