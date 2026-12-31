// The sealed frame of The Last of Us Remastered's small online services (sign-in, reports, leaderboards): a four-byte
// header, a 16-byte check value and the enciphered body. Uncharted 3's services use the same frame; its helper has the
// same rules (u3mp/helper-source/u3x_private.cpp, G16), described in our research notes. Game-free and header-only.
#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace tlou {

class NetFrame {
public:
    static constexpr size_t kHeader = 4, kCheck = 16, kFront = kHeader + kCheck;
    static constexpr uint8_t kMark = 0x33;

    // Length of the whole frame that starts with these four bytes; 0: not a frame.
    static size_t length(const uint8_t *header) {
        return header[0] == kMark ? kFront + ((data_length(header) + header[1] + 3u) & ~size_t{3}) : 0;
    }
    static std::string seal(std::string_view data, uint32_t counter, const uint8_t *key) {
        const size_t pad = -data.size() & 3;
        std::string body(data);
        body.append(pad, '\0');
        std::string frame{static_cast<char>(kMark), static_cast<char>(pad), static_cast<char>(data.size() >> 8),
                          static_cast<char>(data.size())};
        frame += check(body, counter, key);
        State state(key, counter);
        for (size_t at = 0; at < body.size(); at += 4) put(body, at, state.take(get(body, at)));
        return frame + body;
    }
    // The data of a whole frame, or nothing when its check value does not fit.
    static std::optional<std::string> open(std::string_view frame, uint32_t counter, const uint8_t *key) {
        std::string body(frame.substr(kFront));
        State state(key, counter);
        for (size_t at = 0; at < body.size(); at += 4) put(body, at, state.give(get(body, at)));
        if (check(body, counter, key) != frame.substr(kHeader, kCheck)) return std::nullopt;
        body.resize(data_length(reinterpret_cast<const uint8_t *>(frame.data())));
        return body;
    }

private:
    static size_t data_length(const uint8_t *header) { return static_cast<size_t>(header[2]) << 8 | header[3]; }
    static uint32_t get(std::string_view text, size_t at) {
        uint32_t value = 0;
        for (int i = 3; i >= 0; --i) value = value << 8 | static_cast<uint8_t>(text[at + i]);
        return value;
    }
    static void put(std::string &text, size_t at, uint32_t value) {
        for (int i = 0; i < 4; ++i) text[at + i] = static_cast<char>(value >> 8 * i);
    }

    // A stream cipher over 32-bit words; every cipher word goes back into the state.
    struct State {
        std::array<uint32_t, 4> w;
        State(const uint8_t *key, uint32_t counter) {
            const std::string_view text(reinterpret_cast<const char *>(key), 16);
            for (size_t i = 0; i < 4; ++i) w[i] = get(text, 4 * i);
            take(counter);
            for (const uint32_t word : std::array(w)) take(word);
        }
        uint32_t take(uint32_t plain) { step(); return w[3] ^= plain; }
        uint32_t give(uint32_t cipher) {
            step();
            const uint32_t plain = w[3] ^ cipher;
            w[3] = cipher;
            return plain;
        }
        void step() {
            const auto turn = [](uint32_t x, int n) { return x << n | x >> (32 - n); };
            w[3] ^= 0x5b3aa654u; /* the protocol's two constants */
            w[2] = turn(w[2] + w[0] + w[3], 7);
            w[1] = turn(w[1] + w[3] + w[2], 11);
            w[2] ^= 0x75970a4du;
            w[0] = turn(w[0] + w[2] + w[1], 17);
            w[3] += (w[0] & w[1]) | (w[2] & ~w[1]);
            w[0] = ~w[0];
            w[1] = ~w[1];
        }
    };
    static std::string check(std::string_view body, uint32_t counter, const uint8_t *key) {
        State state(key, counter);
        for (size_t at = 0; at < body.size(); at += 4) state.take(get(body, at));
        const uint32_t all = state.w[0] ^ state.w[1] ^ state.w[2] ^ state.w[3];
        std::string value(kCheck, '\0');
        for (size_t i = 0; i < 4; ++i) put(value, 4 * i, all ^ state.w[i]);
        return value;
    }
};

}  // namespace tlou
