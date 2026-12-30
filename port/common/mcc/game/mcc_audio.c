/* MCC audio normalization. An MCC-owned Vorbis adapter handles codec differences;
 * no Custom Edition state or sound conversion routine is used. A damaged or
 * unsupported permutation rejects the map, rather than quietly silencing it. */
#ifndef HALO_MCC
#include "../../../linux/include/halo_port_features.h"
#endif
#if !defined(HALO_MCC) || HALO_MCC /* Halo MCC maps (halo_port_features.h, above): a console builds this to nothing */
#include "cseries.h"
#include "errors.h"
#include "sound/sound_definitions.h"
#include "../../../linux/game/mcc_runtime.h"
#include "../../../linux/game/mcc_resources.h"
#include "../../../linux/game/mcc_vorbis.h"
#include "../../../linux/game/mcc_loading.h"
#include "../../../linux/game/content_audio.h"
#include <stdlib.h>
#include <string.h>
#include "../../../linux/game/mcc_host_memory.h"

#define MCC_AUDIO_BASE 0x50000000u
#define MCC_AUDIO_LIMIT 0x10000000u
#define MCC_AUDIO_STORAGE_LIMIT 0x40000000u
#define MCC_AUDIO_FRAME_LIMIT 0x1000000u

struct mcc_audio_storage { unsigned char *bytes; uint32_t used, capacity, limit, handle; };
/* Cache reads carry the owning sound tag. Its virtual offsets can therefore
 * be reused by other sounds, just as MCC bitmap offsets are scoped by tag. */
struct mcc_audio_tags {
    struct mcc_audio_storage *items;
    uint32_t count,used,capacity,stream_end;
};
struct mcc_pcm { short *samples; uint32_t frames, rate; int channels, vorbis_owned; };
struct mcc_ima { int value, step; };

/* (the IMA ADPCM step and its tables, part of the public codec format:
content_audio.c). MCC's block decoder starts each channel from its header
and takes all 64 nibbles as samples, not the mixer's (the header's sample
first): it stays MCC's own. What this file writes is the mixer's format,
content_xbox_adpcm_encode's. */
static int mcc_ima_advance(struct mcc_ima *state, unsigned code)
{
    return content_ima_expand((int)(code&15),&state->value,&state->step);
}

static int mcc_pcm_open(unsigned char const *bytes, uint32_t size, int compression,
    int channels, uint32_t rate, struct mcc_pcm *pcm)
{
    uint32_t i;
    memset(pcm,0,sizeof(*pcm));
    pcm->channels=channels; pcm->rate=rate;
    if (compression==3) {
        pcm->vorbis_owned=1;
        return mcc_vorbis_decode(bytes,size,MCC_AUDIO_FRAME_LIMIT,
            &pcm->samples,&pcm->frames,&pcm->rate,&pcm->channels);
    }
    if (compression==0) {
        if (size%(2*channels)) return 0;
        pcm->frames=size/(2*channels);
    } else if (compression==1) {
        if (size%(36*channels)) return 0;
        pcm->frames=size/(36*channels)*64;
    } else return 0;
    if (!pcm->frames || pcm->frames>MCC_AUDIO_FRAME_LIMIT) return 0;
    pcm->samples=malloc(pcm->frames*channels*sizeof(short));
    if (!pcm->samples) return 0;
    if (!compression) {
        for (i=0;i<pcm->frames*(uint32_t)channels;i++)
            pcm->samples[i]=(short)(bytes[i*2]|bytes[i*2+1]<<8);
    } else {
        for (i=0;i<pcm->frames/64;i++) {
            int channel;
            unsigned char const *block=bytes+i*36*channels;
            for (channel=0;channel<channels;channel++) {
                struct mcc_ima state;
                uint32_t frame;
                state.value=(short)(block[channel*4]|block[channel*4+1]<<8);
                state.step=block[channel*4+2];
                if (state.step>88 || block[channel*4+3]) return 0;
                for (frame=0;frame<64;frame++) {
                    unsigned char packed=block[channels*4+(frame/8*channels+channel)*4+frame%8/2];
                    unsigned nibble=(packed>>(frame%2*4))&15;
                    pcm->samples[(i*64+frame)*channels+channel]=(short)mcc_ima_advance(&state,nibble);
                }
            }
        }
    }
    return 1;
}

static void mcc_pcm_close(struct mcc_pcm *pcm)
{
    /* mcc_vorbis uses the C runtime allocator; cseries remaps this module's free
     * to debug_free. Preserve ownership even after the permutation is converted
     * to ADPCM, so each allocation returns to the allocator that created it. */
    if (pcm->samples) {
        if (pcm->vorbis_owned) mcc_vorbis_free(pcm->samples);
        else free(pcm->samples);
    }
    pcm->samples=NULL;
}

static int mcc_pcm_sample(struct mcc_pcm const *pcm, uint32_t frame, int channel, int channels)
{
    if (pcm->channels==1) return pcm->samples[frame];
    if (channels==1) return ((int)pcm->samples[frame*2]+pcm->samples[frame*2+1])/2;
    return pcm->samples[frame*2+channel];
}

static int mcc_resampled(struct mcc_pcm const *pcm, uint32_t frame, int channel, int channels, uint32_t rate)
{
    uint64_t position=(uint64_t)frame*pcm->rate;
    uint32_t first=(uint32_t)(position/rate), fraction=(uint32_t)(position%rate), next;
    int a,b;
    if (first>=pcm->frames) first=pcm->frames-1;
    next=first+1<pcm->frames ? first+1 : first;
    a=mcc_pcm_sample(pcm,first,channel,channels);
    b=mcc_pcm_sample(pcm,next,channel,channels);
    return a+(int)((int64_t)(b-a)*fraction/rate);
}

/* The engine's tracked allocator requires each allocation to be strictly
 * below 256 MiB. Rounding the final growth step to that boundary used to
 * assert before the converter could report an exhausted virtual stream. */
static int mcc_audio_reserve(struct mcc_audio_storage *storage,uint32_t size)
{
    uint32_t capacity;
    unsigned char *larger;
    if (storage->limit>=MCC_AUDIO_LIMIT || storage->used>storage->limit || size>storage->limit-storage->used) return 0;
    if (storage->used+size<=storage->capacity) return 1;
    capacity=MIN((storage->used+size+0xFFF)&~0xFFFu,storage->limit);
    larger=malloc(capacity);
    if (!larger) return 0;
    if (storage->used) memcpy(larger,storage->bytes,storage->used);
    if (storage->bytes) free(storage->bytes);
    storage->bytes=larger;storage->capacity=capacity;
    return 1;
}

/* (the kernels a sound's rate conversion may take: 48 kHz to 22,050 Hz takes
5,880 floats) */
#define MCC_AUDIO_KERNEL_FLOATS 0x10000u

/* Output frames first.. of the permutation at `rate` with `channels`, into
 * frames (64 at most, interleaved): the windowed-sinc converter shared with
 * Halo 2 mode's sounds (content_audio.c), or, for a ratio it can't take,
 * linear interpolation as before. Frames past the end repeat the last. */
static void mcc_audio_frames(struct mcc_pcm const *pcm, struct content_resample const *resample,
    float const *kernels, int channels, uint32_t rate, uint32_t frames, uint32_t first, short *out)
{
    short converted[CONTENT_XBOX_ADPCM_BLOCK_SAMPLES*2];
    uint32_t count=frames-first<CONTENT_XBOX_ADPCM_BLOCK_SAMPLES ? frames-first : CONTENT_XBOX_ADPCM_BLOCK_SAMPLES;
    uint32_t f;
    int channel;
    if (resample) content_resample_frames(resample,kernels,pcm->samples,pcm->frames,pcm->channels,first,count,converted);
    for (f=0;f<CONTENT_XBOX_ADPCM_BLOCK_SAMPLES;f++) {
        for (channel=0;channel<channels;channel++) {
            int value;
            if (f>=count) value=out[(f-1)*channels+channel];
            else if (!resample) value=mcc_resampled(pcm,first+f,channel,channels,rate);
            else if (pcm->channels==1) value=converted[f];
            else if (channels==1) value=((int)converted[f*2]+converted[f*2+1])/2;
            else value=converted[f*2+channel];
            out[f*channels+channel]=(short)value;
        }
    }
}

static int mcc_audio_store(struct mcc_audio_storage *storage, struct mcc_pcm const *pcm,
    int channels, uint32_t rate, struct sound_permutation *permutation)
{
    uint64_t frames64=((uint64_t)pcm->frames*rate+pcm->rate-1)/pcm->rate;
    uint32_t frames,blocks,size,block;
    int steps[2]={0,0};
    struct content_resample resample;
    float *kernels=NULL;
    size_t kernel_floats;
    int sinc;
    short block_frames[CONTENT_XBOX_ADPCM_BLOCK_SAMPLES*2];
    if (!frames64 || frames64>MCC_AUDIO_FRAME_LIMIT) return 0;
    frames=(uint32_t)frames64; blocks=(frames+63)/64; size=blocks*36*channels;
    if (!mcc_audio_reserve(storage,size)) return 0;
    kernel_floats=content_resample_kernel_floats((long)pcm->rate,(long)rate);
    if (kernel_floats && kernel_floats<=MCC_AUDIO_KERNEL_FLOATS) kernels=malloc(kernel_floats*sizeof(float));
    sinc=(!kernel_floats || kernels) &&
        content_resample_begin(&resample,(long)pcm->rate,(long)rate,kernels,kernels ? kernel_floats : 0);
    for (block=0;block<blocks;block++) {
        if (!(block & 255u)) mcc_loading_pulse();
        mcc_audio_frames(pcm,sinc ? &resample : NULL,kernels,channels,rate,frames,block*64,block_frames);
        content_xbox_adpcm_encode(block_frames,channels,channels,steps,storage->bytes+storage->used+block*36*channels);
    }
    if (kernels) free(kernels);
    permutation->samples.file_offset=MCC_AUDIO_BASE+storage->used;
    permutation->samples.size=size;
    permutation->sample_buffer_size=0;
    permutation->compression=1;
    storage->used+=size;
    return 1;
}

/* Keep validated external ADPCM byte-for-byte, avoiding a lossy round trip. */
static int mcc_audio_store_raw(struct mcc_audio_storage *storage,
    unsigned char const *bytes,struct sound_permutation *permutation)
{
    uint32_t size=(uint32_t)permutation->samples.size;
    if (!mcc_audio_reserve(storage,size)) return 0;
    memcpy(storage->bytes+storage->used,bytes,size);
    permutation->samples.file_offset=MCC_AUDIO_BASE+storage->used;
    permutation->samples.pad&=~1;
    storage->used+=size;
    return 1;
}

int mcc_audio_prepare(struct mcc_runtime *runtime)
{
    struct mcc_audio_tags *audio;
    struct mcc_audio_storage *storage;
    uint32_t index,converted=0;
    long failed_range=NONE,failed_permutation=NONE,failed_codec=NONE;
    char const *stage="sound header", *tag_name="(unavailable)";
    if (runtime->source.size>=MCC_AUDIO_BASE || !runtime->report.tag_count || runtime->report.tag_count>65535) return 0;
    audio=malloc(sizeof(*audio));
    if (!audio) return 0;
    memset(audio,0,sizeof(*audio));runtime->audio=audio;
    audio->items=malloc(runtime->report.tag_count*sizeof(*audio->items));
    if (!audio->items) return 0;
    audio->count=runtime->report.tag_count;
    memset(audio->items,0,audio->count*sizeof(*audio->items));
    for (index=0;index<audio->count;index++) audio->items[index].handle=0xFFFFFFFFu;
    for (index=0;index<runtime->report.tag_count;index++) {
        uint32_t *entry=(uint32_t *)(runtime->tag_index+index*0x20);
        struct sound_definition *sound;
        uint32_t range_index,rate,output_rate;
        int channels;
        mcc_loading_update(MCC_LOADING_AUDIO, index, runtime->report.tag_count);
        if (entry[0]!=(uint32_t)SOUND_DEFINITION_TAG) continue;
        storage=&audio->items[index];storage->handle=entry[3];
        storage->limit=MIN(MCC_AUDIO_LIMIT-1u,MCC_AUDIO_STORAGE_LIMIT-audio->capacity);
        failed_range=failed_permutation=failed_codec=NONE;
        stage="sound header";
        tag_name=mcc_runtime_pointer(runtime,entry[4],256);
        if (!tag_name || !memchr(tag_name,0,256)) tag_name="(unavailable)";
        sound=mcc_runtime_pointer(runtime,entry[5],sizeof(*sound));
        if (!sound || sound->encoding<0 || sound->encoding>1 || sound->sample_rate<NONE || sound->sample_rate>1) goto failed;
        /* Extended's empty dialogue tags use NONE for the sample rate.
         * Normalize their unused header, but never guess a payload's rate. */
        channels=sound->encoding+1; rate=sound->sample_rate==1 ? 44100 : 22050;
        output_rate=channels==1 ? 22050 : rate;
        for (range_index=0;range_index<(uint32_t)sound->pitch_ranges.count;range_index++) {
            struct sound_pitch_range *range=mcc_runtime_pointer(runtime,
                (uint32_t)sound->pitch_ranges.address+range_index*sizeof(*range),sizeof(*range));
            uint32_t permutation_index;
            failed_range=range_index;stage="pitch range";
            if (!range) goto failed;
            for (permutation_index=0;permutation_index<(uint32_t)range->permutations.count;permutation_index++) {
                struct sound_permutation *permutation=mcc_runtime_pointer(runtime,
                    (uint32_t)range->permutations.address+permutation_index*sizeof(*permutation),sizeof(*permutation));
                unsigned char *data;
                struct mcc_pcm pcm;
                int ok,external;
                char resource_name[288],group_name[288];
                mcc_loading_pulse();
                failed_permutation=permutation_index;stage="permutation header";
                failed_codec=permutation ? permutation->compression : NONE;
                if (!permutation || permutation->samples.size<0 || permutation->samples.size>0x4000000) goto failed;
                external=(permutation->samples.pad&1)!=0;
                permutation->unknown0=NONE;
                permutation->unknown1=0;
                permutation->unknown2=entry[3];
                permutation->unknown3=entry[3];
                permutation->samples.address=XBOX_NULL;
                permutation->sample_buffer_size=0;
                if (!permutation->samples.size) continue;
                stage="nonempty sound has unspecified sample rate";
                if (sound->sample_rate==NONE) goto failed;
                data=malloc(permutation->samples.size);
                stage="input allocation";
                if (!data) goto failed;
                stage="sample read";
                if (external) {
                    stage="external samples (selected MCC sounds.map data does not match)";
                    snprintf(resource_name,sizeof(resource_name),"%s__%lu__%lu",tag_name,range_index,permutation_index);
                    snprintf(group_name,sizeof(group_name),"%s__permutations",tag_name);
                    ok=mcc_resources_read(runtime,2,resource_name,permutation->samples.file_offset,permutation->samples.size,data,group_name);
                } else ok=mcc_runtime_read(runtime,permutation->samples.file_offset,permutation->samples.size,data);
                if (!ok) {
                    free(data); goto failed;
                }
                stage="codec decode or sample format";
                ok=mcc_pcm_open(data,permutation->samples.size,permutation->compression,channels,rate,&pcm);
                if (ok && (permutation->compression!=1 || rate!=output_rate)) {
                    stage="ADPCM encoding, allocation, or 256 MiB per-sound or 1 GiB total audio limit";
                    ok=mcc_audio_store(storage,&pcm,channels,output_rate,permutation);
                    if (ok) converted++;
                } else if (ok && external) {
                    stage="external ADPCM allocation or 256 MiB per-sound or 1 GiB total audio limit";
                    ok=mcc_audio_store_raw(storage,data,permutation);
                    if (ok) converted++;
                }
                free(data);
                if (ok) permutation->samples.pad&=~1;
                mcc_pcm_close(&pcm);
                if (!ok) goto failed;
            }
        }
        sound->compression=1;
        sound->sample_rate=output_rate==44100 ? 1 : 0;
        audio->used+=storage->used;audio->capacity+=storage->capacity;
        audio->stream_end=MAX(audio->stream_end,storage->used);
    }
    error(_error_silent,"mcc audio: %lu permutations converted, %lu ADPCM bytes",converted,audio->used);
    return 1;
failed:
    error(_error_silent,"mcc audio: sound tag #%lu '%s', range %ld, permutation %ld, codec %ld: %s; map refused",
        index,tag_name,failed_range,failed_permutation,failed_codec,stage);
    if (!runtime->failure[0]) snprintf(runtime->failure,sizeof(runtime->failure),
        "Its sounds are damaged or unsupported.");
    return 0;
}

static struct mcc_audio_storage *mcc_audio_tag_storage(struct mcc_runtime *runtime,long tag)
{
    struct mcc_audio_tags *audio=runtime->audio;
    uint32_t index=(uint32_t)tag&0xFFFFu;
    return tag!=NONE && audio && index<audio->count && audio->items[index].handle==(uint32_t)tag ?
        &audio->items[index] : NULL;
}

int mcc_audio_read(struct mcc_runtime *runtime,long tag,uint32_t offset,uint32_t bytes,void *out)
{
    struct mcc_audio_storage *storage=mcc_audio_tag_storage(runtime,tag);
    if (offset<MCC_AUDIO_BASE || offset>=MCC_AUDIO_BASE+MCC_AUDIO_LIMIT) return -1;
    offset-=MCC_AUDIO_BASE;
    if (!storage || offset>storage->used || bytes>storage->used-offset) return 0;
    if (bytes) memcpy(out,storage->bytes+offset,bytes);
    return 1;
}

int mcc_audio_contains(struct mcc_runtime *runtime,long tag,uint32_t offset,uint32_t bytes)
{
    struct mcc_audio_storage *storage=mcc_audio_tag_storage(runtime,tag);
    return storage && offset>=MCC_AUDIO_BASE && offset-MCC_AUDIO_BASE<=storage->used &&
        bytes<=storage->used-(offset-MCC_AUDIO_BASE);
}

void mcc_audio_dispose(struct mcc_runtime *runtime)
{
    struct mcc_audio_tags *audio=runtime->audio;
    uint32_t i;
    if (audio) {
        for (i=0;i<audio->count;i++) if (audio->items[i].bytes) free(audio->items[i].bytes);
        if (audio->items) free(audio->items);
        free(audio);runtime->audio=NULL;
    }
}
#endif /* HALO_MCC */
