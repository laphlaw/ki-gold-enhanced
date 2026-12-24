#include "DCSDecoderNative.h"

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

int main(int argc, char **argv) {
    if (argc != 6) {
        fprintf(stderr, "usage: %s ROM_DIR CUES VOLUME SAMPLES OUTPUT\n", argv[0]);
        return 2;
    }
    const int volume = atoi(argv[3]);
    const long samples = atol(argv[4]);
    DCSDecoder::MinHost host;
    DCSDecoderNative decoder(&host);
    static const int chips[] = {10, 11, 12, 13, 33, 34, 35, 36};
    std::vector<unsigned char> roms[8];
    for (int i = 0; i < 8; i++) {
        std::string path = std::string(argv[1]) + "/ki2_l1.u" + std::to_string(chips[i]);
        std::ifstream file(path, std::ios::binary);
        if (!file) {
            fprintf(stderr, "missing sound ROM %s\n", path.c_str());
            return 3;
        }
        roms[i].assign(std::istreambuf_iterator<char>(file), {});
        decoder.AddROM(i + 2, roms[i].data(), roms[i].size());
    }
    if (decoder.CheckROMs() != 1) {
        fprintf(stderr, "the sound ROMs failed the decoder's check\n");
        return 3;
    }
    decoder.SetDefaultVolume(volume);
    decoder.HardBoot();
    decoder.SoftBoot();
    if (!decoder.IsRunning()) {
        fprintf(stderr, "%s\n", decoder.GetErrorMessage().c_str());
        return 4;
    }

    // Feed the original KI2 command stream at the movie's presentation times.
    std::ifstream schedule(argv[2]);
    long next;
    int cue;
    if (!(schedule >> next >> cue)) {
        return 5;
    }
    std::ofstream output(argv[5], std::ios::binary);
    for (long i = 0; i < samples; ++i) {
        while (next == i) {
            DCSDecoder::TrackInfo track;
            if (!decoder.GetTrackInfo(cue, track)) {
                fprintf(stderr, "Unassigned KI2 cue %d at sample %ld\n", cue, i);
            }
            decoder.WriteDataPort(cue >> 8);
            decoder.WriteDataPort(cue & 255);
            if (!(schedule >> next >> cue)) {
                next = -1;
            }
        }
        int16_t sample = decoder.GetNextSample();
        output.write(reinterpret_cast<const char *>(&sample), sizeof(sample));
    }
    return output && next == -1 ? 0 : 7;
}
