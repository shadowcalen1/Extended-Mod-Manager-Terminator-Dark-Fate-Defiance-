#include "text.hpp"
#include <algorithm>
#include <unordered_map>

namespace tdfmm {

std::vector<std::string> split_lines(const std::string &s) {
  std::vector<std::string> v;
  size_t p = 0;
  while (p < s.size()) {
    size_t e = s.find('\n', p);
    if (e == std::string::npos) { v.push_back(s.substr(p)); break; }
    v.push_back(s.substr(p, e + 1 - p));
    p = e + 1;
  }
  return v;
}

std::string join_lines(const std::vector<std::string> &v) {
  std::string o;
  for (auto &l : v) o += l;
  return o;
}

static const int MAX_D = 6000;

bool lcs_pairs(const std::vector<std::string> &A, const std::vector<std::string> &B, std::vector<std::pair<int, int>> &out) {
  out.clear();
  std::unordered_map<std::string, int> ids;
  std::vector<int> a, b;
  for (auto &l : A) a.push_back(ids.emplace(l, (int)ids.size()).first->second);
  for (auto &l : B) b.push_back(ids.emplace(l, (int)ids.size()).first->second);
  int n = (int)a.size(), m = (int)b.size();
  int pre = 0;
  while (pre < n && pre < m && a[pre] == b[pre]) pre++;
  int suf = 0;
  while (suf < n - pre && suf < m - pre && a[n - 1 - suf] == b[m - 1 - suf]) suf++;
  for (int i = 0; i < pre; i++) out.push_back({i, i});
  int N = n - pre - suf, M = m - pre - suf;
  const int *x = a.data() + pre, *y = b.data() + pre;
  std::vector<std::pair<int, int>> mid;
  if (N > 0 && M > 0) {
    int maxd = std::min(N + M, MAX_D), off = maxd + 1;
    std::vector<int> V(2 * maxd + 3, 0);
    std::vector<std::vector<int>> trace;
    int found = -1;
    for (int d = 0; d <= maxd && found < 0; d++) {
      trace.emplace_back(V.begin() + (off - d - 1 < 0 ? 0 : off - d - 1), V.begin() + off + d + 2);
      for (int k = -d; k <= d; k += 2) {
        int xx = (k == -d || (k != d && V[off + k - 1] < V[off + k + 1])) ? V[off + k + 1] : V[off + k - 1] + 1;
        int yy = xx - k;
        while (xx < N && yy < M && x[xx] == y[yy]) xx++, yy++;
        V[off + k] = xx;
        if (xx >= N && yy >= M) { found = d; break; }
      }
    }
    if (found < 0) return false;
    // backtrack: trace[d] holds V before step d, over k in [-d-1, d+1]
    int xx = N, yy = M;
    for (int d = found; d > 0; d--) {
      const std::vector<int> &T = trace[d];
      auto Vk = [&](int k) { return T[k + d + 1]; };
      int k = xx - yy;
      int pk = (k == -d || (k != d && Vk(k - 1) < Vk(k + 1))) ? k + 1 : k - 1;
      int px = Vk(pk), py = px - pk;
      while (xx > px && yy > py) mid.push_back({xx - 1, yy - 1}), xx--, yy--;
      xx = px, yy = py;
    }
    while (xx > 0 && yy > 0) mid.push_back({xx - 1, yy - 1}), xx--, yy--;
    std::reverse(mid.begin(), mid.end());
  }
  for (auto &p : mid) out.push_back({p.first + pre, p.second + pre});
  for (int i = 0; i < suf; i++) out.push_back({n - suf + i, m - suf + i});
  return true;
}

size_t diff_size(const std::vector<std::string> &a, const std::vector<std::string> &b) {
  std::vector<std::pair<int, int>> p;
  if (!lcs_pairs(a, b, p)) return a.size() + b.size();
  return a.size() + b.size() - 2 * p.size();
}

bool diff3_merge(const std::vector<std::string> &O, const std::vector<std::string> &A, const std::vector<std::string> &B,
                 std::vector<std::string> &out, int *conflicts) {
  std::vector<std::pair<int, int>> pa, pb;
  if (!lcs_pairs(O, A, pa) || !lcs_pairs(O, B, pb)) { if (conflicts) *conflicts = 1; return false; }
  int n = (int)O.size();
  std::vector<int> ma(n, -1), mb(n, -1);
  for (auto &p : pa) ma[p.first] = p.second;
  for (auto &p : pb) mb[p.first] = p.second;
  out.clear();
  int nc = 0, o = 0, a = 0, b = 0;
  auto eq = [](const std::vector<std::string> &X, int x0, int x1, const std::vector<std::string> &Y, int y0, int y1) {
    if (x1 - x0 != y1 - y0) return false;
    for (int i = 0; i < x1 - x0; i++) if (X[x0 + i] != Y[y0 + i]) return false;
    return true;
  };
  auto chunk = [&](int o1, int a1, int b1) {  // the unstable stretch [o,o1) [a,a1) [b,b1)
    bool a_same = eq(O, o, o1, A, a, a1), b_same = eq(O, o, o1, B, b, b1);
    if (a_same) out.insert(out.end(), B.begin() + b, B.begin() + b1);
    else if (b_same || eq(A, a, a1, B, b, b1)) out.insert(out.end(), A.begin() + a, A.begin() + a1);
    else nc++;
  };
  for (;;) {
    int i = o;
    while (i < n && !(ma[i] >= a && mb[i] >= b)) i++;
    if (i >= n) {
      chunk(n, (int)A.size(), (int)B.size());
      break;
    }
    if (i > o || ma[i] > a || mb[i] > b) chunk(i, ma[i], mb[i]);
    out.push_back(O[i]);
    o = i + 1, a = ma[i] + 1, b = mb[i] + 1;
  }
  if (conflicts) *conflicts = nc;
  return nc == 0;
}

}  // namespace tdfmm
