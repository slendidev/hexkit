#pragma once

#include <tsf.h>

#ifdef __cplusplus
extern "C" {
#endif

int hexkit_tsf_max_note_layers(tsf const *font);
int hexkit_tsf_reserve_voices(tsf *font, int count);
void hexkit_tsf_kill_voices(tsf *font);
void hexkit_tsf_reset_tuning(tsf *font);

#ifdef __cplusplus
}
#endif
