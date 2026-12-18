#include <vector>
#define SQUARE(x) ((x) * (x))

// Line comment
/* Block comment */
namespace demo {
/// Documentation comment
template <typename T>
class Stack {
public:
    void push(const T& value) { items.push_back(value); }
    bool empty() const noexcept { return items.empty(); }
private:
    std::vector<T> items;
};
}

int main() {
    const char* text = "Hello, \"VinaText\"\n";
    char c = 'x';
    auto raw = R"(raw string)";
    for (int i = 0; i < 10; ++i) {
        if (i % 2 == 0 && SQUARE(i) > 4) continue;
    }
    return 0x1F + 3.14f;
}
