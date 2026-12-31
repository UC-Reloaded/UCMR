/* The Last of Us Remastered: changes to its code in memory, found by their bytes (versions 1.00 and 1.11 differ only in
 * where they are). Installed instead of the Uncharted fixes, before the image gets its protection. */
#include "runtime.h"
#include "tlou/online.h"
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <iterator>
#include <string_view>

extern "C" int runtime_is_tlou(void) {
    static const bool is = [] {
        const char *game = std::getenv("UNCHARTED_GAME");
        return game && !std::strcmp(game, "tlou");
    }();
    return is;
}

namespace {

/* The only place these bytes are at, or null. */
unsigned char *find_only(unsigned char *begin, unsigned char *end, std::string_view bytes) {
    const auto *first = reinterpret_cast<const unsigned char *>(bytes.data());
    const std::boyer_moore_searcher searcher(first, first + bytes.size());
    unsigned char *at = std::search(begin, end, searcher);
    return at != end && std::search(at + 1, end, searcher) == end ? at : nullptr;
}

/* The game halts when a frame takes the GPU over 2 seconds (WaitOnContextDone). A PC compiles an area's new shaders in
 * the middle of a frame, which can take longer the first time, so the limit becomes 20 seconds: the comparison reads
 * another number of the image. A GPU that really hangs still ends in the game's halt. */
const char *longer_frame_limit(unsigned char *image, uint64_t size) {
    /* vaddss xmm0,xmm1,xmm0 (the elapsed time); vucomiss xmm0,[2.0]; ja */
    constexpr std::string_view kBefore("\xC5\xF2\x58\xC0\xC5\xF8\x2E\x05", 8);
    constexpr std::string_view kMessage("A frame did not complete in %.2f seconds.");
    unsigned char *const end = image + size;
    const unsigned char *message = find_only(image, end, kMessage);
    if (!message) return "message not found";
    const std::boyer_moore_searcher searcher(kBefore.begin(), kBefore.end());
    unsigned char *found = nullptr;
    for (char *from = reinterpret_cast<char *>(image), *to = reinterpret_cast<char *>(end);;) {
        from = std::search(from, to, searcher);
        if (to - from < 18) break;
        auto *operand = reinterpret_cast<unsigned char *>(from) + kBefore.size();
        ++from;
        int32_t distance;
        std::memcpy(&distance, operand, 4);
        const int64_t constant = operand + 4 + distance - image;
        float limit = 0;
        if (constant >= 0 && constant + 4 <= static_cast<int64_t>(size)) std::memcpy(&limit, image + constant, 4);
        if (limit != 2.0f || operand[4] != 0x77 || end - operand < 256) continue;
        bool halts = false; /* the message is printed a little further on: lea rdi,[message] */
        for (const unsigned char *code = operand; code < operand + 249 && !halts; ++code)
            if (code[0] == 0x48 && code[1] == 0x8D && code[2] == 0x3D) {
                std::memcpy(&distance, code + 3, 4);
                halts = code + 7 + distance == message;
            }
        if (!halts) continue;
        if (found) return "comparison found twice";
        found = operand;
    }
    if (!found) return "comparison not found";
    constexpr float kLimit = 20.0f;
    for (unsigned char *at = image; at + 4 <= found; at += 4) /* the code itself, which never changes */
        if (!std::memcmp(at, &kLimit, 4)) {
            const auto distance = static_cast<int32_t>(at - (found + 4));
            std::memcpy(found, &distance, 4);
            return nullptr;
        }
    return "no 20.0 in the image";
}

/* Going online, the game downloads patches of its maps and newer menu texts from its maker's server, which is gone. A
 * switch in the game leaves them out and uses what the disc (or the update) has: those branches are always taken. */
const char *no_downloads(unsigned char *image, uint64_t size) {
    constexpr std::string_view kSwitch("\x3D\x2E\0\0\0", 5);        /* the end of: cmp byte [register+2E3Dh],0; then je */
    constexpr std::string_view kPatches("\xBF\x9F\xF1\x45\x4E", 5); /* or the list of patches: mov edi,4E45F19Fh */
    constexpr std::string_view kTexts("\x49\x8D\x88\x18\x05", 5);   /* or the download folder: lea rcx,[r8+518h] */
    auto *const text = reinterpret_cast<char *>(image);
    const std::boyer_moore_searcher searcher(kSwitch.begin(), kSwitch.end());
    bool patches = false, texts = false;
    for (char *from = text + 2, *to = text + size; (from = std::search(from, to, searcher)) != to; ++from) {
        char *const jump = from + kSwitch.size();
        if (from[-2] != '\x80' || to - jump < 40) continue;
        const std::string_view next(jump, 36), at = next.substr(6, 5);
        bool *const found = at == kPatches ? &patches : at == kTexts ? &texts : nullptr;
        if (!found) continue;
        if (jump[0] == '\x74') jump[0] = '\xEB';
        else if (jump[0] == '\x0F' && jump[1] == '\x84') jump[0] = '\x90', jump[1] = '\xE9';
        else continue;
        *found = true;
    }
    return !patches ? "patches not found" : !texts ? "texts not found" : nullptr;
}

}  // namespace

void runtime_tlou_install(unsigned char *image, uint64_t size) {
    runtime_tlou_online_install(image, size);
    const char *why = longer_frame_limit(image, size);
    std::printf("The Last of Us: a frame may take 20 seconds: %s\n", why ? why : "on");
    if (!tlou::online_enabled()) return;
    why = no_downloads(image, size);
    std::printf("The Last of Us: no downloads from its old server: %s\n", why ? why : "on");
}
