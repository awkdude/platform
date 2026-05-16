#define ALSA_PCM_NEW_HW_PARAMS_API

#include "platform.h"
#include <alsa/asoundlib.h>

static snd_pcm_t* handle;
static snd_pcm_hw_params_t* params;

bool
alsa_init(void) {
    char* name = "default";

    if (snd_pcm_open(&handle, name, SND_PCM_STREAM_PLAYBACK, 0) < 0 || handle == NULL) {
        return false;
    }
    snd_pcm_hw_params_malloc(&params);
    snd_pcm_hw_params_any(handle, params);
    snd_pcm_hw_params_free(params);
    return true;
}

void
alsa_shutdown(void) {
    // Remove later
    snd_pcm_drain(handle);
    snd_pcm_close(handle);
}

bool
alsa_set_sound_spec(Sound_Spec* spec) {
    snd_pcm_hw_params_t* params;
    snd_pcm_format_t pcm_format;
    snd_pcm_uframes_t frames = 32;
    unsigned int val;
    int dir;

    switch (spec->bit_format) {
    case SOUND_RES_U8: pcm_format = SND_PCM_FORMAT_U8; break;
    case SOUND_RES_S16: pcm_format = SND_PCM_FORMAT_S16; break;
    case SOUND_RES_U16:
        pcm_format = SND_PCM_FORMAT_U16;
        break;
        // TODO:
    }

    snd_pcm_hw_params_malloc(&params);
    snd_pcm_hw_params_any(handle, params);
    snd_pcm_hw_params_set_access(handle, params, SND_PCM_ACCESS_RW_INTERLEAVED);
    snd_pcm_hw_params_set_format(handle, params, pcm_format);
    val = (unsigned int)spec->sample_rate;
    snd_pcm_hw_params_set_rate_near(handle, params, &val, &dir);
    spec->sample_rate = (int)val;
    snd_pcm_hw_params_set_channels(handle, params, (unsigned int)spec->num_channels);
    snd_pcm_hw_params_get_channels(params, &val);
    spec->num_channels = (int)val;

    snd_pcm_hw_params_set_period_size_near(handle, params, &frames, &dir);

    snd_pcm_hw_params((snd_pcm_t*)handle, params);

    snd_pcm_hw_params_get_format(params, &pcm_format);

    snd_pcm_hw_params_get_buffer_size(params, (snd_pcm_uframes_t*)&val);
    LOG_DEBUG("buffer size = %d frames", val);
    snd_pcm_hw_params_free(params);
    return true;
}

size_t
alsa_write_sound(void* stream_buffer, size_t num_samples) {
    LOG_DEBUG("%p", handle);
    snd_pcm_sframes_t ret_val =
        snd_pcm_writei((snd_pcm_t*)handle, stream_buffer, num_samples);

    if (ret_val == -EPIPE) {
        /* EPIPE means underrun */
        LOG_ERROR("underrun occurred");
        snd_pcm_prepare(handle);
    } else if (ret_val < 0) {
        LOG_ERROR("error from writei: %s", snd_strerror((int)ret_val));
    }
    return (size_t)ret_val;
}

/*
 * FIXME: Figure out how to get buffer size without saving hwparams
 * ...Or may have to save it
 */
size_t
alsa_get_buffer_size(void) {
    snd_pcm_uframes_t bufsize = 0;
    int rc = snd_pcm_hw_params_get_buffer_size(params, &bufsize);
    return (rc == 0) ? (size_t)bufsize : 0;
}

void
alsa_thread(void) {
    // TODO:
}

bool (*const init_sound)(void) = alsa_init;
bool (*const set_sound_spec)(Sound_Spec* spec) = alsa_set_sound_spec;
size_t (*const get_sound_buffer_size)(void) = alsa_get_buffer_size;
size_t (*const write_sound)(void* stream_buffer, size_t bufsize) = alsa_write_sound;
void (*const shutdown_sound)(void) = alsa_shutdown;
