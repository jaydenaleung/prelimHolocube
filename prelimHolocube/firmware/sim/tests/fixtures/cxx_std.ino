// The C++ standard library in a sketch (libc++, -std=gnu++2a like arduino-esp32 3.x). Prints key=value lines.
#include <iostream>
#include <sstream>
#include <chrono>
#include <random>
#include <optional>
#include <variant>
#include <array>
#include <vector>
#include <map>
#include <set>
#include <unordered_map>
#include <deque>
#include <queue>
#include <string_view>
#include <numeric>
#include <algorithm>
#include <functional>
#include <memory>
#include <stdexcept>
#include <atomic>
#include <bitset>
#include <regex>

struct Shape { virtual ~Shape() {} virtual float area() const = 0; };
struct Sq : Shape { float s; explicit Sq(float s) : s(s) {} float area() const override { return s * s; } };

void setup() {
  Serial.begin(115200);
  std::cout << "cout=" << 42 << std::endl;                       // stdout goes to Serial
  std::ostringstream os; os << "fmt=" << 3.5 << ',' << std::hex << 255; Serial.println(os.str().c_str());
  auto t0 = std::chrono::steady_clock::now();
  delay(250);
  long ms = (long)std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - t0).count();
  Serial.printf("chrono=%ld\n", ms);
  std::mt19937 rng(7); std::uniform_int_distribution<int> die(1, 6);
  int r1 = die(rng), r2 = die(rng);
  Serial.printf("dice=%d\n", (r1 >= 1 && r1 <= 6 && r2 >= 1 && r2 <= 6) ? 1 : 0);
  std::vector<int> v{5, 2, 9, 1};
  std::sort(v.begin(), v.end());
  std::map<std::string, int> m{{"b", 2}, {"a", 1}};
  std::unique_ptr<Shape> sq = std::make_unique<Sq>(3.0f);
  std::function<int(int)> twice = [](int x) { return 2 * x; };
  std::optional<int> o = 5; std::variant<int, float> var = 2.5f;
  std::array<int, 3> a{1, 2, 3}; std::set<int> s{3, 1, 2}; std::unordered_map<std::string, int> um{{"x", 9}};
  std::deque<int> dq{1, 2}; std::priority_queue<int> pq; pq.push(4); pq.push(8);
  std::string_view sv = "view"; std::atomic<int> at{3}; at++; std::bitset<8> bits(0xA5);
  Serial.printf("sorted=%d%d%d%d map=%s area=%.0f fn=%d opt=%d var=%.1f sum=%d set=%d um=%d dq=%d pq=%d sv=%d at=%d bits=%s stoi=%d min=%d\n",
    v[0], v[1], v[2], v[3], m.begin()->first.c_str(), sq->area(), twice(21), *o, std::get<float>(var),
    std::accumulate(a.begin(), a.end(), 0), *s.begin(), um["x"], (int)dq.size(), pq.top(), (int)sv.size(), at.load(),
    bits.to_string().c_str(), std::stoi("-17"), (int)std::min(3, 7));
  std::regex re("([a-z]+)([0-9]+)"); std::smatch mm; std::string in = "abc123";
  Serial.printf("regex=%d,%s\n", (int)std::regex_match(in, mm, re), mm[2].str().c_str());
  Serial.println("THROW");
  std::vector<int> two(2);
  try { Serial.printf("at=%d\n", two.at(5)); } catch (const std::out_of_range &) { Serial.println("caught"); }
  Serial.println("not reached");
}
void loop() { delay(1000); }
