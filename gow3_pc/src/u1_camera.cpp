// u1_camera.cpp: see u1_camera.h.
//
// The files. Both start with a small header; every group has the id of its name, the id of its kind and a block of
// 32-bit numbers. Uncharted 1's directory entry holds all of these; Uncharted 2's holds the name's id and the place
// of the block, and the kind stands in the four bytes before the block. Offsets count from the start of the file.
//
// The groups. The two games read the same kinds of groups the same way, Uncharted 2 with a few more numbers in
// between, so each kind has a table of runs {first number in Uncharted 1, in Uncharted 2, how many}:
//  - follow (walking, fighting, ledges): the camera moves on a curve through a low, a middle and a high point behind
//    the player. Each point has a distance, a height, an angle, the curve's reach on its sides and how far above the
//    player the camera looks; then the start on the curve, the part of it the camera returns to by itself and how
//    fast, and the turning speeds. Uncharted 2 adds a second look-at number to every point, one number before the
//    turning speeds and a few at the end: Uncharted 1's camera has no use for them.
//  - cover: distance, height and how far the camera turns. The same numbers in both games.
//  - aiming: how far to the side, behind and above the shoulder the camera is. Uncharted 2 only reads these three to
//    place it. The others (a second place for a camera pushed close by a wall, the turning limits of the aiming
//    poses, the blur) belong to the game's own animations and collisions and stay Uncharted 1's.
// Swimming, the jet ski, death, the turret and the free look keep their own cameras.
//
// The weapons. player-weapon-settings.bin holds one group, a list of weapons: name id and place of the weapon's block
// (Uncharted 1 has the name's text as well). The kinds of the blocks differ, Uncharted 2's is longer; of each only the
// angle of view while aiming is used here.
#include "u1_camera.h"

#include <algorithm>
#include <bit>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <string>
#include <string_view>

#include "runtime.h"

namespace u1_camera {
namespace {

constexpr char FOLDER[] = "build/main/dc1/ps4/";
constexpr char CAMERA_FILE[] = "camera.bin";
constexpr char WEAPON_FILE[] = "player-weapon-settings.bin";
constexpr uint32_t WEAPON_LIST = 0x974cf651;   // the id of "*player-weapon-settings*"
constexpr size_t HEADER = 0x38;

struct Run { size_t u1, u2, count; };
constexpr Run FOLLOW[] = {{0, 0, 5}, {5, 6, 6}, {11, 13, 5}, {16, 19, 6}, {22, 27, 31}};
constexpr Run COVER[] = {{0, 0, 17}};
constexpr Run AIM[] = {{0, 0, 3}};

struct Runs { const Run *first; size_t count; };

Runs runs_of(std::string_view name) {
    if (name == "*camera-follow-settings*" || name == "*camera-fight-settings*" || name == "*camera-edge-settings*")
        return {FOLLOW, std::size(FOLLOW)};
    if (name == "*camera-corner-cover-settings*" || name == "*camera-low-cover-settings*")
        return {COVER, std::size(COVER)};
    if (name.starts_with("*camera-zoom-") && name != "*camera-zoom-free-turret-offsets*") return {AIM, std::size(AIM)};
    return {nullptr, 0};
}

class File {
public:
    explicit File(const std::vector<uint8_t> &bytes) : bytes_(bytes) {}
    bool valid() const { return bytes_.size() >= HEADER && !std::memcmp(bytes_.data(), "00CD", 4); }
    bool holds(uint64_t at, uint64_t size) const { return at <= bytes_.size() && size <= bytes_.size() - at; }
    uint64_t number(uint64_t at, unsigned size) const {   // little endian, 0 outside the file
        uint64_t value = 0;
        if (holds(at, size)) for (unsigned i = 0; i < size; ++i) value |= static_cast<uint64_t>(bytes_[at + i]) << (8 * i);
        return value;
    }
    std::string_view text(uint64_t at) const {
        if (at >= bytes_.size()) return {};
        const char *start = reinterpret_cast<const char *>(bytes_.data()) + at;
        const void *end = std::memchr(start, 0, bytes_.size() - at);
        return end ? std::string_view(start, static_cast<const char *>(end) - start) : std::string_view();
    }

private:
    const std::vector<uint8_t> &bytes_;
};

// Uncharted 1 asks for its walking camera's settings with "mov esi, <id of the name>"; the other games pass it in edi.
bool is_uncharted1(const unsigned char *image, uint64_t size) {
    constexpr unsigned char ASK[] = {0xbe, 0xb8, 0xec, 0xb5, 0x4f};
    return image && std::search(image, image + size, std::begin(ASK), std::end(ASK)) != image + size;
}

struct Group { uint32_t kind; uint64_t block; };

// The groups of an Uncharted 2 file by name id; empty when it is not one.
std::map<uint32_t, Group> groups_of_u2(const File &two) {
    std::map<uint32_t, Group> groups;
    const uint64_t count = two.number(0x24, 4);
    if (!two.valid() || !two.holds(0x28, count * 16)) return groups;
    for (uint64_t i = 0; i < count; ++i) {
        const uint64_t entry = 0x28 + i * 16, block = two.number(entry + 8, 8);
        if (block >= 4) groups[static_cast<uint32_t>(two.number(entry, 4))] = {static_cast<uint32_t>(two.number(block - 4, 4)), block};
    }
    return groups;
}

// A weapon's angle of view while aiming, 0 when the block is of another kind or the number is no such angle.
float view_of(const File &file, uint64_t block, uint32_t kind, uint64_t at) {
    if (block < 4 || file.number(block - 4, 4) != kind || !file.holds(block + at, 4)) return 0;
    const float view = std::bit_cast<float>(static_cast<uint32_t>(file.number(block + at, 4)));
    return view >= 5 && view <= 120 ? view : 0;
}

std::vector<uint8_t> read_file(const std::filesystem::path &path) {
    std::ifstream in(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

std::filesystem::path host_path(const char *utf8) {
    return std::filesystem::path(reinterpret_cast<const char8_t *>(utf8));
}

std::vector<uint8_t> read_game_file(const char *game, const char *name) {
    char path[4096];
    const std::string guest = std::string("/app0/") + game + "/" + FOLDER + name;
    if (runtime_file_translate(guest.c_str(), path, sizeof(path))) return {};   // (0: found)
    return read_file(host_path(path));
}

}  // namespace

Result merge(const std::vector<uint8_t> &u1, const std::vector<uint8_t> &u2) {
    const File one(u1), two(u2);
    const std::map<uint32_t, Group> other = groups_of_u2(two);
    if (!one.valid() || other.empty()) return {};
    Result result;
    result.file = u1;
    const uint64_t count = one.number(0x30, 4);
    if (!one.holds(HEADER, count * 32)) return {};
    for (uint64_t i = 0; i < count; ++i) {
        const uint64_t entry = HEADER + i * 32, block = one.number(entry + 24, 8);
        const Runs runs = runs_of(one.text(one.number(entry + 8, 8)));
        const auto found = other.find(static_cast<uint32_t>(one.number(entry, 4)));
        if (!runs.count || found == other.end() || found->second.kind != one.number(entry + 4, 4)) continue;
        for (size_t r = 0; r < runs.count; ++r) {
            const Run &run = runs.first[r];
            const uint64_t to = block + run.u1 * 4, from = found->second.block + run.u2 * 4;
            if (!one.holds(to, run.count * 4) || !two.holds(from, run.count * 4)) return {};
            for (size_t n = 0; n < run.count; ++n) result.changed += one.number(to + n * 4, 4) != two.number(from + n * 4, 4);
            std::memcpy(result.file.data() + to, u2.data() + from, run.count * 4);
        }
        ++result.groups;
    }
    if (!result.groups) return {};
    return result;
}

Result merge_weapons(const std::vector<uint8_t> &u1, const std::vector<uint8_t> &u2) {
    constexpr uint32_t KIND1 = 0x6efe0b89, KIND2 = 0x05dcf870;
    constexpr uint64_t VIEW1 = 0x80, VIEW2 = 0xb4;
    const File one(u1), two(u2);
    const std::map<uint32_t, Group> groups = groups_of_u2(two);
    const auto list = groups.find(WEAPON_LIST);
    if (!one.valid() || list == groups.end()) return {};
    std::map<uint32_t, float> views;   // Uncharted 2's, by the weapon's name id
    const uint64_t count2 = two.number(list->second.block, 4), entries2 = two.number(list->second.block + 8, 8);
    if (!two.holds(entries2, count2 * 16)) return {};
    for (uint64_t i = 0; i < count2; ++i)
        if (const float view = view_of(two, two.number(entries2 + i * 16 + 8, 8), KIND2, VIEW2); view > 0)
            views[static_cast<uint32_t>(two.number(entries2 + i * 16, 4))] = view;

    uint64_t block1 = 0;
    const uint64_t groups1 = one.number(0x30, 4);
    if (!one.holds(HEADER, groups1 * 32)) return {};
    for (uint64_t i = 0; i < groups1; ++i)
        if (one.number(HEADER + i * 32, 4) == WEAPON_LIST) block1 = one.number(HEADER + i * 32 + 24, 8);
    const uint64_t count1 = block1 ? one.number(block1, 4) : 0, entries1 = one.number(block1 + 8, 8);
    if (!one.holds(entries1, count1 * 24)) return {};
    // A weapon only Uncharted 1 has (the golden pistol) aims like the others of its family ("pistol-semi-").
    const auto family = [](std::string_view name) { return name.substr(0, name.rfind('-') + 1); };
    std::map<std::string_view, float> families;
    for (uint64_t i = 0; i < count1; ++i) {
        const uint64_t entry = entries1 + i * 24;
        if (const auto view = views.find(static_cast<uint32_t>(one.number(entry + 8, 4))); view != views.end())
            families.emplace(family(one.text(one.number(entry, 8))), view->second);
    }
    Result result;
    result.file = u1;
    for (uint64_t i = 0; i < count1; ++i) {
        const uint64_t entry = entries1 + i * 24, block = one.number(entry + 16, 8);
        const std::string_view name = one.text(one.number(entry, 8));
        // The sniper rifle's view is its scope. Uncharted 2 opens it with a button of its own, Uncharted 1 has none.
        const float own = view_of(one, block, KIND1, VIEW1);
        if (own <= 0 || name.starts_with("sniper-")) continue;
        float view = 0;
        if (const auto same = views.find(static_cast<uint32_t>(one.number(entry + 8, 4))); same != views.end()) view = same->second;
        else if (const auto kin = families.find(family(name)); kin != families.end()) view = kin->second;
        if (view <= 0) continue;
        const uint32_t bits = std::bit_cast<uint32_t>(view);
        for (unsigned n = 0; n < 4; ++n) result.file[block + VIEW1 + n] = static_cast<uint8_t>(bits >> (8 * n));
        result.changed += view != own;
        ++result.groups;
    }
    if (!result.groups) return {};
    return result;
}

void install(const unsigned char *image, uint64_t size, const char *user_folder) {
    if (!is_uncharted1(image, size)) return;
    const char *off = std::getenv("UNCHARTED_U1_CAMERA");
    if (off && off[0] == '0') { std::puts("Uncharted 1 camera: the game's own (UNCHARTED_U1_CAMERA=0)"); return; }
    // Both files or none: the aiming cameras and the weapons' views belong together.
    const std::filesystem::path root = host_path(user_folder) / "u1-camera";
    const auto make = [&](const char *name, Result (*with)(const std::vector<uint8_t> &, const std::vector<uint8_t> &), Result &made) {
        const std::vector<uint8_t> u1 = read_game_file("u1data", name), u2 = read_game_file("u2data", name);
        if (u1.empty() || u2.empty()) {
            std::printf("Uncharted 1 camera: the game's own (Uncharted %d has no %s)\n", u1.empty() ? 1 : 2, name);
            return false;
        }
        made = with(u1, u2);
        if (made.file.empty()) { std::printf("Uncharted 1 camera: the game's own (the two %s do not fit)\n", name); return false; }
        const std::filesystem::path file = root / "u1data" / FOLDER / name;
        if (read_file(file) == made.file) return true;
        std::error_code error;
        std::filesystem::create_directories(file.parent_path(), error);
        std::ofstream out(file, std::ios::binary | std::ios::trunc);
        out.write(reinterpret_cast<const char *>(made.file.data()), static_cast<std::streamsize>(made.file.size()));
        out.close();
        if (!out) std::printf("Uncharted 1 camera: the game's own (%s could not be written)\n", name);
        return !out.fail();
    };
    Result cameras, weapons;
    if (!make(CAMERA_FILE, merge, cameras) || !make(WEAPON_FILE, merge_weapons, weapons)) return;
    const std::u8string overlay = root.u8string();
    if (runtime_file_add_overlay(reinterpret_cast<const char *>(overlay.c_str()))) return;
    std::printf("Uncharted 1 camera: as in Uncharted 2 (%zu camera groups, %zu numbers differ; %zu weapons, %zu views differ)\n",
                cameras.groups, cameras.changed, weapons.groups, weapons.changed);
}

}  // namespace u1_camera
