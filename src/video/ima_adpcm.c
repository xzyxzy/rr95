#include "ima_adpcm.h"

static const int16_t step_table[89] = {
    7, 8, 9, 10, 11, 12, 13, 14, 16, 17, 19, 21, 23, 25, 28, 31, 34, 37, 41, 45, 50, 55, 60, 66, 73, 80, 88, 97,
    107, 118, 130, 143, 157, 173, 190, 209, 230, 253, 279, 307, 337, 371, 408, 449, 494, 544, 598, 658, 724, 796,
    876, 963, 1060, 1166, 1282, 1411, 1552, 1707, 1878, 2066, 2272, 2499, 2749, 3024, 3327, 3660, 4026, 4428, 4871,
    5358, 5894, 6484, 7132, 7845, 8630, 9493, 10442, 11487, 12635, 13899, 15289, 16818, 18500, 20350, 22385, 24623,
    27086, 29794, 32767,
};

static const int8_t index_table[16] = {-1, -1, -1, -1, 2, 4, 6, 8, -1, -1, -1, -1, 2, 4, 6, 8};

typedef struct Channel {
    int predictor;
    int index;
} Channel;

static int16_t expand(Channel *channel, unsigned nibble)
{
    int step = step_table[channel->index];
    int diff = step >> 3;
    if (nibble & 4) diff += step;
    if (nibble & 2) diff += step >> 1;
    if (nibble & 1) diff += step >> 2;
    channel->predictor += (nibble & 8) ? -diff : diff;
    if (channel->predictor > 32767) channel->predictor = 32767;
    if (channel->predictor < -32768) channel->predictor = -32768;
    channel->index += index_table[nibble];
    if (channel->index < 0) channel->index = 0;
    if (channel->index > 88) channel->index = 88;
    return (int16_t)channel->predictor;
}

uint32_t rr_ima_adpcm_block_samples(uint32_t block_align, uint32_t channels)
{
    if (!channels || block_align < 4 * channels) {
        return 0;
    }
    return (block_align - 4 * channels) / (4 * channels) * 8 + 1;
}

uint32_t rr_ima_adpcm_decode_block(const uint8_t *block, size_t bytes, uint32_t channels, int16_t *out)
{
    if (!channels || channels > 8 || bytes < 4 * channels) {
        return 0;
    }
    Channel state[8];
    for (uint32_t c = 0; c < channels; ++c) {
        const uint8_t *header = block + 4 * c;
        state[c].predictor = (int16_t)(header[0] | (header[1] << 8));
        state[c].index = header[2] > 88 ? 88 : header[2];
        out[c] = (int16_t)state[c].predictor;
    }
    const uint8_t *data = block + 4 * channels;
    size_t groups = (bytes - 4 * channels) / (4 * channels);
    for (size_t g = 0; g < groups; ++g) {
        for (uint32_t c = 0; c < channels; ++c) {
            for (int i = 0; i < 4; ++i) {
                uint8_t byte = *data++;
                size_t sample = 1 + g * 8 + (size_t)i * 2;
                out[sample * channels + c] = expand(&state[c], byte & 0x0f);
                out[(sample + 1) * channels + c] = expand(&state[c], byte >> 4);
            }
        }
    }
    return (uint32_t)(1 + groups * 8);
}
