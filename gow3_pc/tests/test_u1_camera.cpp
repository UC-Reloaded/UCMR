// Uncharted 1 with Uncharted 2's cameras (src/u1_camera.cpp), on made-up camera files: which numbers are taken over from
// which place, what stays Uncharted 1's own, files that do not fit, and the overlay made at start.
#include "u1_camera.h"

#include <cassert>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>
#include <string>
#include <vector>

#include "runtime.h"

namespace {

using Bytes = std::vector<uint8_t>;
namespace fs = std::filesystem;

struct Made { uint32_t id, kind; std::string name; size_t numbers; };
constexpr uint32_t FOLLOW = 0x11, COVER = 0x22, AIM = 0x33;

void put(Bytes &b, size_t at, uint64_t value, unsigned size) {
    if (b.size() < at + size) b.resize(at + size);
    for (unsigned i = 0; i < size; ++i) b[at + i] = static_cast<uint8_t>(value >> (8 * i));
}
uint32_t get(const Bytes &b, size_t at) { uint32_t v; std::memcpy(&v, &b[at], 4); return v; }

// Number n of group g is base + g * 1000 + n, so every value tells where it came from.
struct Camera { Bytes file; std::map<uint32_t, size_t> block; };

Camera uncharted1(const std::vector<Made> &groups) {
    Camera c;
    put(c.file, 0, 0x44433030, 4);
    put(c.file, 0x30, groups.size(), 4);
    put(c.file, 0x38 + groups.size() * 32 - 1, 0, 1);
    for (size_t g = 0; g < groups.size(); ++g) {
        const size_t entry = 0x38 + g * 32, name = c.file.size();
        for (char ch : groups[g].name) c.file.push_back(static_cast<uint8_t>(ch));
        do c.file.push_back(0); while (c.file.size() % 8 != 4);
        const size_t block = c.file.size();
        for (size_t n = 0; n < groups[g].numbers; ++n) put(c.file, block + n * 4, 100000 + g * 1000 + n, 4);
        put(c.file, entry, groups[g].id, 4);
        put(c.file, entry + 4, groups[g].kind, 4);
        put(c.file, entry + 8, name, 8);
        put(c.file, entry + 24, block, 8);
        c.block[groups[g].id] = block;
    }
    return c;
}

Camera uncharted2(const std::vector<Made> &groups) {
    Camera c;
    put(c.file, 0, 0x44433030, 4);
    put(c.file, 0x24, groups.size(), 4);
    put(c.file, 0x28 + groups.size() * 16 - 1, 0, 1);
    for (size_t g = 0; g < groups.size(); ++g) {
        put(c.file, c.file.size(), groups[g].kind, 4);
        const size_t block = c.file.size();
        for (size_t n = 0; n < groups[g].numbers; ++n) put(c.file, block + n * 4, 200000 + g * 1000 + n, 4);
        put(c.file, 0x28 + g * 16, groups[g].id, 4);
        put(c.file, 0x28 + g * 16 + 8, block, 8);
        c.block[groups[g].id] = block;
    }
    return c;
}

const std::vector<Made> ONE = {
    {1, FOLLOW, "*camera-follow-settings*", 54}, {2, FOLLOW, "*camera-swim-settings*", 54},
    {3, COVER, "*camera-low-cover-settings*", 17}, {4, AIM, "*camera-zoom-left-pistol-offsets*", 29},
    {5, AIM, "*camera-zoom-free-turret-offsets*", 29}, {6, AIM, "*camera-zoom-only-in-one*", 29},
    {7, AIM, "*camera-zoom-other-kind*", 29}};
const std::vector<Made> TWO = {{4, AIM, "", 34}, {1, FOLLOW, "", 63}, {2, FOLLOW, "", 63}, {3, COVER, "", 17},
                               {5, AIM, "", 34}, {7, COVER, "", 34}};

constexpr uint32_t WEAPON_LIST = 0x974cf651, WEAPON1 = 0x6efe0b89, WEAPON2 = 0x05dcf870;
uint32_t bits(float f) { uint32_t v; std::memcpy(&v, &f, 4); return v; }

struct Weapon { uint32_t id; std::string name; float view; uint32_t kind; };

// One group with a list of weapons; block[id]: the weapon's own numbers. The view is number 0x20 of an Uncharted 1
// weapon and number 0x2d of an Uncharted 2 one.
Camera weapons(const std::vector<Weapon> &list, bool first) {
    Camera c = first ? uncharted1({{WEAPON_LIST, 9, "*player-weapon-settings*", 4}}) : uncharted2({{WEAPON_LIST, 9, "", 4}});
    while (c.file.size() % 8) c.file.push_back(0);
    const size_t entries = c.file.size(), step = first ? 24 : 16;
    put(c.file, c.block[WEAPON_LIST], list.size(), 8);
    put(c.file, c.block[WEAPON_LIST] + 8, entries, 8);
    put(c.file, entries + list.size() * step - 1, 0, 1);
    for (size_t i = 0; i < list.size(); ++i) {
        const size_t name = c.file.size();
        for (char ch : list[i].name) c.file.push_back(static_cast<uint8_t>(ch));
        do c.file.push_back(0); while (c.file.size() % 8 != 4);
        put(c.file, c.file.size(), list[i].kind, 4);
        const size_t block = c.file.size(), entry = entries + i * step;
        for (size_t n = 0; n < 0x30; ++n) put(c.file, block + n * 4, 0x01010101u * static_cast<uint32_t>(i + 1), 4);
        put(c.file, block + (first ? 0x80 : 0xb4), bits(list[i].view), 4);
        if (first) put(c.file, entry, name, 8);
        put(c.file, entry + (first ? 8 : 0), list[i].id, 4);
        put(c.file, entry + (first ? 16 : 8), block, 8);
        c.block[list[i].id] = block;
    }
    return c;
}

const std::vector<Weapon> WEAPONS1 = {{10, "pistol-semi-gold", 40, WEAPON1}, {11, "pistol-semi-a", 40, WEAPON1},
    {12, "sniper-rifle-a", 12, WEAPON1}, {13, "smg-b", 40, WEAPON1}, {14, "assault-rifle-a", 40, WEAPON1},
    {15, "shotgun-b", 40, WEAPON1}, {16, "pistol-odd-a", 40, 77}};
const std::vector<Weapon> WEAPONS2 = {{12, "", 41, WEAPON2}, {11, "", 60, WEAPON2}, {14, "", 40, WEAPON2},
                                      {15, "", 5000, WEAPON2}, {16, "", 60, WEAPON2}, {99, "", 70, WEAPON2}};

fs::path app0;   // the game folder of the stand-in below
std::string added;

void write(const fs::path &path, const Bytes &bytes) {
    fs::create_directories(path.parent_path());
    std::ofstream(path, std::ios::binary).write(reinterpret_cast<const char *>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
}
Bytes read(const fs::path &path) {
    std::ifstream in(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

void set_switch(const char *value) {
#ifdef _WIN32
    _putenv_s("UNCHARTED_U1_CAMERA", value);
#else
    if (*value) setenv("UNCHARTED_U1_CAMERA", value, 1); else unsetenv("UNCHARTED_U1_CAMERA");
#endif
}

void test_merge() {
    const Camera one = uncharted1(ONE), two = uncharted2(TWO);
    const u1_camera::Result made = u1_camera::merge(one.file, two.file);
    assert(made.file.size() == one.file.size() && made.groups == 3);
    const auto now = [&](uint32_t id, size_t n) { return get(made.file, one.block.at(id) + n * 4); };
    // follow: the numbers Uncharted 2 added (5, 12, 18, 25, 26 and those after 57) are left out
    size_t from = 0;
    for (size_t n = 0; n < 53; ++n, ++from) {
        while (from == 5 || from == 12 || from == 18 || from == 25 || from == 26) ++from;
        assert(now(1, n) == 201000 + from);
    }
    assert(from == 58 && now(1, 53) == 100053);   // what follows the group is not touched
    for (size_t n = 0; n < 54; ++n) assert(now(2, n) == 101000 + n);                                 // swimming: its own
    for (size_t n = 0; n < 17; ++n) assert(now(3, n) == 203000 + n);                                 // cover: all
    for (size_t n = 0; n < 29; ++n) assert(now(4, n) == (n < 3 ? 200000 + n : 103000 + n));          // aiming: the place
    for (uint32_t id : {5u, 6u, 7u}) for (size_t n = 0; n < 29; ++n) assert(now(id, n) == 100000 + (id - 1) * 1000 + n);
    assert(made.changed == 53 + 17 + 3);
    // nothing outside those numbers moved
    size_t differs = 0;
    for (size_t i = 0; i + 4 <= one.file.size(); i += 4) differs += get(one.file, i) != get(made.file, i);
    assert(differs == made.changed);
}

void test_weapons() {
    const Camera one = weapons(WEAPONS1, true), two = weapons(WEAPONS2, false);
    const u1_camera::Result made = u1_camera::merge_weapons(one.file, two.file);
    assert(made.file.size() == one.file.size());
    const auto view = [&](uint32_t id) { float f; std::memcpy(&f, &made.file[one.block.at(id) + 0x80], 4); return f; };
    assert(view(11) == 60 && view(14) == 40);
    assert(view(10) == 60);   // only in Uncharted 1: as the other pistols of its family
    assert(view(12) == 12);   // the sniper rifle keeps its scope
    assert(view(13) == 40 && view(15) == 40 && view(16) == 40);   // no such weapon there, no angle, another kind
    assert(made.groups == 3 && made.changed == 2);
    size_t differs = 0;
    for (size_t i = 0; i < one.file.size(); i += 4) differs += get(one.file, i) != get(made.file, i);
    assert(differs == 2);
    for (size_t size = 0; size < two.file.size(); size += 4)
        u1_camera::merge_weapons(one.file, Bytes(two.file.begin(), two.file.begin() + static_cast<std::ptrdiff_t>(size)));
    for (size_t size = 0; size < one.file.size(); size += 4)
        u1_camera::merge_weapons(Bytes(one.file.begin(), one.file.begin() + static_cast<std::ptrdiff_t>(size)), two.file);
    assert(u1_camera::merge_weapons(uncharted1(ONE).file, uncharted2(TWO).file).file.empty());   // a file without the list
}

void test_unfit() {
    const Camera one = uncharted1(ONE), two = uncharted2(TWO);
    assert(u1_camera::merge({}, two.file).file.empty() && u1_camera::merge(one.file, {}).file.empty());
    Bytes other = two.file;
    other[0] = 'x';
    assert(u1_camera::merge(one.file, other).file.empty());
    for (size_t size = 0; size < two.file.size(); size += 4)   // cut anywhere: never a read outside, never a wrong file
        u1_camera::merge(one.file, Bytes(two.file.begin(), two.file.begin() + static_cast<std::ptrdiff_t>(size)));
    for (size_t size = 0; size < one.file.size(); size += 4)
        u1_camera::merge(Bytes(one.file.begin(), one.file.begin() + static_cast<std::ptrdiff_t>(size)), two.file);
    Bytes huge = two.file;
    put(huge, 0x24, 0xffffffff, 4);
    assert(u1_camera::merge(one.file, huge).file.empty());
}

void test_install() {
    const fs::path folder = fs::temp_directory_path() / "ucmr-u1-camera-test", user = folder / "user";
    fs::remove_all(folder);
    app0 = folder / "game";
    const Camera one = uncharted1(ONE), two = uncharted2(TWO);
    const Camera arms1 = weapons(WEAPONS1, true), arms2 = weapons(WEAPONS2, false);
    const fs::path place = fs::path("build") / "main" / "dc1" / "ps4" / "camera.bin", made = user / "u1-camera" / "u1data" / place;
    const auto arms = [](fs::path file) { return file.replace_filename("player-weapon-settings.bin"); };
    write(app0 / "u1data" / place, one.file);
    std::vector<unsigned char> game = {0x90, 0xbe, 0xb8, 0xec, 0xb5, 0x4f, 0x90};
    const auto install = [&] { u1_camera::install(game.data(), game.size(), user.string().c_str()); };
    install();
    assert(added.empty() && !fs::exists(made));   // no Uncharted 2 data
    write(app0 / "u2data" / place, two.file);
    install();
    assert(added.empty());   // both files or none
    fs::remove_all(user);
    write(arms(app0 / "u1data" / place), arms1.file);
    write(arms(app0 / "u2data" / place), arms2.file);
    set_switch("0");
    install();
    assert(added.empty() && !fs::exists(made));
    set_switch("");
    game[1] = 0xbf;   // Uncharted 2 and 3
    install();
    assert(added.empty() && !fs::exists(made));
    game[1] = 0xbe;
    install();
    assert(fs::path(added) == user / "u1-camera" && read(made) == u1_camera::merge(one.file, two.file).file);
    assert(read(arms(made)) == u1_camera::merge_weapons(arms1.file, arms2.file).file);
    assert(read(app0 / "u1data" / place) == one.file);   // the game's folder stays as it is
    write(made, {1, 2, 3});   // an older or broken file is made again
    install();
    assert(read(made) == u1_camera::merge(one.file, two.file).file);
    fs::remove_all(folder);
}

}  // namespace

extern "C" int runtime_file_translate(const char *guest, char *out, size_t size) {
    assert(!std::strncmp(guest, "/app0/", 6));
    const fs::path host = app0 / (guest + 6);
    std::snprintf(out, size, "%s", host.string().c_str());
    return fs::exists(host) ? 0 : 2;   // as the runtime: 0, or an errno
}
extern "C" int runtime_file_add_overlay(const char *root) { added = root; return 0; }

int main() {
    test_merge();
    test_weapons();
    test_unfit();
    test_install();
    std::puts("u1 camera: ok");
}
