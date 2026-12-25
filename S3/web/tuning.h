/* Web-only hooks inserted by build.py into the private WASM compilation units. */
#pragma once
#include <stdint.h>

unsigned mini_web_pause(unsigned hops);
int32_t mini_web_pitch(int32_t log_pitch_q27);
void mini_web_anchor(unsigned end_hop, unsigned end_of_segment);
