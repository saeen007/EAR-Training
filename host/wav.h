#include <stdio.h>
#include <stdint.h>
static void wav_write(const char *path, const int32_t *pcm, unsigned frames)
{
    FILE *f = fopen(path, "wb");
    unsigned data = frames * 4, sz = 36 + data;
    fwrite("RIFF", 1, 4, f); fwrite(&sz, 4, 1, f); fwrite("WAVEfmt ", 1, 8, f);
    uint32_t v32 = 16; fwrite(&v32, 4, 1, f);
    uint16_t v16 = 1; fwrite(&v16, 2, 1, f); v16 = 2; fwrite(&v16, 2, 1, f);
    v32 = 44100; fwrite(&v32, 4, 1, f); v32 = 44100 * 4; fwrite(&v32, 4, 1, f);
    v16 = 4; fwrite(&v16, 2, 1, f); v16 = 16; fwrite(&v16, 2, 1, f);
    fwrite("data", 1, 4, f); fwrite(&data, 4, 1, f);
    for (unsigned i = 0; i < frames * 2; ++i) { int16_t s = (int16_t)(pcm[i] >> 8); fwrite(&s, 2, 1, f); }
    fclose(f);
}
