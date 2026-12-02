// text.hpp - line-based three-way merge (diff3) for plain text files
#pragma once
#include <string>
#include <vector>

namespace tdfmm {

std::vector<std::string> split_lines(const std::string &s);  // each line keeps its '\n'
std::string join_lines(const std::vector<std::string> &v);
// matched line pairs of an LCS between a and b (Myers); false if the files differ too much to diff
bool lcs_pairs(const std::vector<std::string> &a, const std::vector<std::string> &b, std::vector<std::pair<int, int>> &out);
size_t diff_size(const std::vector<std::string> &a, const std::vector<std::string> &b);  // lines not in common
// merge `theirs`' change against `base` into `ours`; false (and *conflict set) when the two sides change the same lines
bool diff3_merge(const std::vector<std::string> &base, const std::vector<std::string> &ours, const std::vector<std::string> &theirs,
                 std::vector<std::string> &out, int *conflicts);

}  // namespace tdfmm
