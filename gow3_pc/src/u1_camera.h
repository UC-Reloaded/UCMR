// u1_camera: Uncharted 1 with Uncharted 2's cameras (owner's request, 27 December 2026).
//
// Both games describe their cameras in a data file of their own (<game>data/build/main/dc1/ps4/camera.bin): named
// groups of numbers, with the same names in both. At start the runtime makes a camera file for Uncharted 1 from the
// two files of the player's own copy: Uncharted 1's file, with Uncharted 2's numbers where they place the camera
// (walking, fighting, hanging from ledges, in cover, and aiming). How wide the view is while aiming belongs to the
// weapon in both games (player-weapon-settings.bin), so that file is made the same way: the aiming cameras were placed
// for those views. The game reads both through an /app0 overlay (runtime_file.cpp); the game's folder is not changed,
// and no number of either game is in this source.
#pragma once
#include <cstddef>
#include <cstdint>
#include <vector>

namespace u1_camera {

struct Result {
    std::vector<uint8_t> file;   // Uncharted 1's camera file with Uncharted 2's numbers; empty: the files do not fit
    size_t groups = 0;           // camera groups (or weapons) that both files have and that were taken over
    size_t changed = 0;          // numbers that differ from Uncharted 1's own
};

Result merge(const std::vector<uint8_t> &u1, const std::vector<uint8_t> &u2);           // camera.bin
Result merge_weapons(const std::vector<uint8_t> &u1, const std::vector<uint8_t> &u2);   // player-weapon-settings.bin

// image, size: the loaded game; nothing happens for another game than Uncharted 1.
// Makes the files under <user folder>/u1-camera and lays them over the game. UNCHARTED_U1_CAMERA=0: Uncharted 1's own
// cameras. Without Uncharted 2's data, or with files that do not fit, the game keeps its own file too.
void install(const unsigned char *image, uint64_t size, const char *user_folder);

}  // namespace u1_camera
