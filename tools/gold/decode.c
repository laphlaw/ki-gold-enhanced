/* Decode a KI2 clip on the host. */
#include "runtime/movie.h"
#include <stdio.h>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif

int main(int argc, char **argv) {
    (void)argv;
#ifdef _WIN32
    _setmode(_fileno(stdin), _O_BINARY);
    _setmode(_fileno(stdout), _O_BINARY);
#endif
    int index_only = argc > 1;
    static uint8_t quant[128], zigzag[64], stream[2 * 1024 * 1024];
    static uint16_t pixels[320 * 240];
    static uint8_t rgb[320 * 240 * 3];
    KiMovie movie;
    if (!fread(quant, sizeof quant, 1, stdin) || !fread(zigzag, sizeof zigzag, 1, stdin)) {
        return 1;
    }
    size_t bytes = fread(stream, 1, sizeof stream, stdin);
    if (ferror(stdin) || !feof(stdin) || !ki_movie_init(&movie, stream, bytes, quant, zigzag)) {
        return 1;
    }
    if (index_only) {
        printf("%zu\n", movie.bit);
    }
    for (unsigned i = 0; i < movie.frames; ++i) {
        if (ki_movie_frame(&movie, pixels, 0, 0) != 1 || movie.width != 320 ||
            (movie.height != 240 && movie.height != 208)) {
            return 1;
        }
        if (index_only) {
            printf("%zu\n", movie.bit);
            continue;
        }
        for (unsigned p = 0; p < 320 * 240; ++p) {
            for (unsigned c = 0; c < 3; ++c) {
                unsigned channel = (pixels[p] >> (c * 5)) & 31;
                rgb[p * 3 + c] = (uint8_t)((channel << 3) | (channel >> 2));
            }
        }
        if (!fwrite(rgb, sizeof rgb, 1, stdout)) {
            return 1;
        }
    }
    return fflush(stdout) != 0;
}
