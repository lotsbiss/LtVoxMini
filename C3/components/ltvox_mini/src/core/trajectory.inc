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

static int32_t pitch_delta(Model m, S64Stream *stream, const LtMiniLatent *now) {
    const unsigned units = LT_PITCH_HIDDEN;
    int32_t part[3][LT_PITCH_HIDDEN], result;
    /* bn has not advanced yet. Its parity identifies the older slot,
     * initially zero. Zero-vector inputs still produce learned biases. */
    unsigned oldest = stream->bn & 1;
    const LtMiniLatent *input[3] = {now, &stream->past[oldest^1], &stream->past[oldest]};
    for (unsigned age = 0; age < 3; ++age) {
        project_latent(m, input[age], S64_TRAJ + age*units*(H+1),
                       S64_STRAJ + age*(units+1), units, part[age]);
    }
    stream->past[oldest] = *now;
    for (unsigned i = 0; i < units; ++i) {
        int64_t x = (int64_t)part[2][i] + part[1][i] + part[0][i];
        part[0][i] = gelu(clamp32(x));
    }
    linear(m, part[0], S64_TOUT, S64_STOUT, 1, units, &result);
    return result;
}
