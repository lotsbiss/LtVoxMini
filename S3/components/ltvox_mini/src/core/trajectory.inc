/* Each frame supplies one shared int8 input to the control, context and
 * pitch heads. The three pitch taps have distinct scales and biases. */
static inline void encode_latent(LtMiniLatent *dst, const int32_t *row) {
    dst->factor = quant(row, dst->code, H);
}
static inline void project_latent(Model m, const LtMiniLatent *row,
                                  unsigned w, unsigned sw, unsigned count,
                                  int32_t *result) {
    product(m, row->code, row->factor, w, sw, count, H,
            count == LT_BASE ? 6 : 8, result);
}

static int32_t pitch_delta(Model m, S64Stream *stream, const LtMiniLatent *now, const int32_t *full) {
    const unsigned units = LT_PITCH_HIDDEN;
    int32_t part[3][LT_PITCH_HIDDEN], result;
    /* Reconstruct the preceding two ticks from the last anchor, rounding
     * their common half-step towards zero before applying it twice. */
    int32_t sample[H];
    LtMiniLatent reconstructed[2];
    for (unsigned i = 0; i < H; ++i) {
        int32_t gap = (int32_t)((uint32_t)stream->previous[i] - (uint32_t)full[i]);
        int32_t step = gap / 2;
        sample[i] = (int32_t)((uint32_t)full[i] + (uint32_t)step);
        stream->previous[i] = (int32_t)((uint32_t)sample[i] + (uint32_t)step);
    }
    encode_latent(&reconstructed[0], sample);
    encode_latent(&reconstructed[1], stream->previous);
    memcpy(stream->previous, full, sizeof stream->previous);
    const LtMiniLatent *input[3] = {now, &reconstructed[0], &reconstructed[1]};
    for (unsigned age = 0; age < 3; ++age) {
        project_latent(m, input[age], S64_TRAJ + age*units*(H+1),
                       S64_STRAJ + age*(units+1), units, part[age]);
    }
    for (unsigned i = 0; i < units; ++i) {
        int64_t x = (int64_t)part[2][i] + part[1][i] + part[0][i];
        part[0][i] = gelu(clamp32(x));
    }
    linear(m, part[0], S64_TOUT, S64_STOUT, 1, units, &result);
    return result;
}
