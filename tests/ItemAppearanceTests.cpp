#include "../src/ItemAppearance.h"
#include "../src/ItemVariants.h"
#include <cstdlib>
#include <iostream>
#include <map>
#include <string>

namespace {
struct Int { int data; };
struct Short { short data; };
struct Byte { signed char data; };
struct Field;
struct Compound { std::map<std::string, Field, std::less<>> mTags; };
struct Field { std::variant<std::monostate, Int, Short, Byte, Compound, std::string> mTagStorage; };

int read(Compound const* data) {
    return punchy::models::appearance::bucketVariant<Int, Short, Byte>(data);
}

int checks;
void expect(bool ok, int line) {
    ++checks;
    if (!ok) {
        std::cerr << "Item appearance check failed at line " << line << '\n';
        std::exit(1);
    }
}
#define CHECK(expr) expect((expr), __LINE__)

constexpr unsigned turtle(int slow, int resistance) {
    unsigned rgb = 0;
    for (int shift : {16, 8, 0}) {
        int channel = ((0x8BAFE0 >> shift) & 255) * slow + ((0x9146F0 >> shift) & 255) * resistance;
        rgb |= (channel / (slow + resistance)) << shift;
    }
    return rgb;
}
}

int main() {
    using namespace punchy::models;
    for (int aux : {-1, 0, 1, 2, 3, 4, 49, 32767}) CHECK(potionRgb(aux) == (0xFFFFFFu & -13083194));
    auto group = [](int start, int end, unsigned color) {
        for (int aux = start; aux <= end; ++aux) CHECK(potionRgb(aux) == color);
    };
    group(5, 6, 0xC2FF66);
    group(7, 8, 0xF6F6F6);
    group(9, 11, 0xFDFF84);
    group(12, 13, 0xFF9900);
    group(14, 16, 0x33EBFF);
    group(17, 18, 0x8BAFE0);
    group(19, 20, 0x98DAC0);
    group(21, 22, 0xF82423);
    group(23, 24, 0xA9656A);
    group(25, 27, 0x87A363);
    group(28, 30, 0xCD5CAB);
    group(31, 33, 0xFFC700);
    group(34, 35, 0x484D48);
    CHECK(potionRgb(36) == 0x736156);
    group(37, 38, turtle(4, 3));
    CHECK(potionRgb(39) == turtle(6, 4));
    group(40, 41, 0xF3CFB9);
    CHECK(potionRgb(42) == potionRgb(17));
    CHECK(potionRgb(43) == 0xBDC9FF);
    CHECK(potionRgb(44) == 0x78695A);
    CHECK(potionRgb(45) == 0x99FFA3);
    CHECK(potionRgb(46) == 0x8C9B8C);
    group(47, 48, 0x9EEEEE);

    CHECK(read(nullptr) == -1);
    Compound stack;
    CHECK(read(&stack) == -1 && stack.mTags.empty());
    stack.mTags["Variant"] = {Int{3}};
    CHECK(read(&stack) == 3);
    stack.mTags["BucketSaveData"] = {std::string("bad")};
    CHECK(read(&stack) == -1);
    auto& entity = stack.mTags["BucketSaveData"].mTagStorage.emplace<Compound>();
    CHECK(read(&stack) == -1 && entity.mTags.empty());
    auto& field = entity.mTags["Variant"];
    for (int i = 0; i <= 4; ++i) {
        field = {Int{i}};
        CHECK(read(&stack) == i);
        field = {Short{static_cast<short>(i)}};
        CHECK(read(&stack) == i);
        field = {Byte{static_cast<signed char>(i)}};
        CHECK(read(&stack) == i);
    }
    CHECK(variantKey("minecraft:axolotl_bucket", {.aux=1, .axolotlVariant=read(&stack)}) ==
          "minecraft:axolotl_bucket#axolotl_bucket_blue_3d");
    for (int invalid : {-1, 5, 257}) {
        field = {Int{invalid}};
        CHECK(read(&stack) == -1);
    }
    field = {std::string("3")};
    CHECK(read(&stack) == -1);
    CHECK(variantKey("minecraft:axolotl_bucket", {.aux=4, .axolotlVariant=read(&stack)}).empty());
    std::cout << checks << " item appearance checks passed\n";
}
