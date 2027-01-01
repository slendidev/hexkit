#define TSF_IMPLEMENTATION
#include <tsf.h>

#include "hexkit_tsf.h"
#include <stdint.h>

int hexkit_tsf_max_note_layers(tsf const *font)
{
	int maximum = 0;
	for (int preset = 0; preset < font->presetNum; ++preset) {
		int changes[129] = { 0 };
		const struct tsf_preset *current = &font->presets[preset];
		for (int i = 0; i < current->regionNum; ++i) {
			const struct tsf_region *region = &current->regions[i];
			if (region->lovel > 127 || region->hivel < 127
			    || region->lokey >= 128 || region->lokey > region->hikey)
				continue;

			int last = region->hikey < 127 ? region->hikey : 127;
			++changes[region->lokey];
			--changes[last + 1];
		}

		int layers = 0;
		for (int key = 0; key < 128; ++key) {
			layers += changes[key];
			if (layers > maximum)
				maximum = layers;
		}
	}
	return maximum;
}

int hexkit_tsf_reserve_voices(tsf *font, int count)
{
	if (count < 0 || (size_t)count > SIZE_MAX / sizeof(struct tsf_voice))
		return 0;
	if (count <= font->voiceNum)
		return 1;
	struct tsf_voice *voices
	    = TSF_REALLOC(font->voices, (size_t)count * sizeof(*voices));
	if (!voices)
		return 0;
	font->voices = voices;
	for (int i = font->voiceNum; i < count; ++i)
		voices[i].playingPreset = -1;
	font->voiceNum = count;
	return 1;
}

void hexkit_tsf_kill_voices(tsf *font)
{
	for (int i = 0; i < font->voiceNum; ++i)
		if (font->voices[i].playingPreset != -1)
			tsf_voice_kill(&font->voices[i]);
}

void hexkit_tsf_reset_tuning(tsf *font)
{
	if (font->channels && font->channels->channelNum > 0)
		font->channels->channels[0].tuning = 0.0f;
}
