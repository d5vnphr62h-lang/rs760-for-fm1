#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "../firmware/common/s760_sample_bank.h"

static s760_sample_bank_t bank;
static s760_audio_runtime_t runtime;
static uint8_t page[ S760_SAMPLE_PAGE_HEADER_BYTES + 8u ];
static uint32_t irq_depth;
static uint32_t loader_calls;
static uint8_t audio_stopped;
static int loader_failure;

static void put16(uint8_t *p, uint16_t v) { p[0]=(uint8_t)v; p[1]=(uint8_t)(v>>8); }
static void put32(uint8_t *p, uint32_t v)
{
    p[0]=(uint8_t)v; p[1]=(uint8_t)(v>>8);
    p[2]=(uint8_t)(v>>16); p[3]=(uint8_t)(v>>24);
}
static void make_page(uint16_t index, uint8_t root)
{
    memset(page, 0, sizeof page);
    page[0]='S'; page[1]='7'; page[2]='P'; page[3]='G';
    page[4]=S760_SAMPLE_PAGE_VERSION;
    page[5]=S760_SAMPLE_PAGE_CODEC_PCM16_LE;
    put16(page+6u,index);
    put32(page+8u,48000u);
    put32(page+12u,4u);
    page[16]=root;
    put16(page+18u,S760_SAMPLE_PAGE_FLAGS_V1);
    put32(page+40u,8u);
    page[44]=0x00; page[45]=0x10;
    page[46]=0x00; page[47]=0x20;
    page[48]=0x00; page[49]=0x10;
    page[50]=0x00; page[51]=0x00;
}
static int fake_load(void *ctx, uint16_t slot, uint8_t *dst,
                     uint32_t capacity, uint32_t *length)
{
    (void)ctx;
    assert(slot < S760_AUDIO_RUNTIME_SLOTS);
    ++loader_calls;
    if (loader_failure || capacity < sizeof page) return -1;
    memcpy(dst,page,sizeof page);
    *length=(uint32_t)sizeof page;
    return 0;
}
static int fake_stopped(void *ctx) { (void)ctx; return audio_stopped != 0u; }
static uint32_t enter_irq(void *ctx) { (void)ctx; ++irq_depth; return irq_depth; }
static void leave_irq(void *ctx, uint32_t state)
{ (void)ctx; assert(irq_depth==state); --irq_depth; }

static const int16_t pcm[64] = {0};
static const s760_pcm_sample_t initial_sample = { pcm, 64u, 48000u, 0u, 0u, 60u, 0, 0u };
static void reset(void)
{
    const s760_pcm_sample_t *slots[S760_AUDIO_RUNTIME_SLOTS] =
        {&initial_sample,NULL,NULL,NULL,NULL,NULL,NULL,NULL};
    memset(&runtime,0,sizeof runtime);
    memset(&bank,0,sizeof bank);
    irq_depth=loader_calls=0u;
    audio_stopped=1u;
    loader_failure=0;
    assert(s760_audio_runtime_init(&runtime,48000u,20u,slots)==0);
    assert(s760_sample_bank_init(&bank,&runtime,fake_load,fake_stopped,
                                 enter_irq,leave_irq,NULL)==0);
}

static void test_stage_requires_stopped_audio_and_valid_page(void)
{
    reset();
    make_page(4u,60u);
    audio_stopped=0u;
    assert(s760_sample_bank_stage(&bank,0u,4u)==0);
    assert(loader_calls==0u);
    audio_stopped=1u;
    assert(s760_sample_bank_stage(&bank,0u,5u)==-1);
    assert(bank.staged_ready==0u);
    assert(s760_sample_bank_stage(&bank,0u,4u)==1);
    assert(bank.staged_ready==1u);
    assert(bank.samples[bank.staging_buffer].root_key==60u);
}

static void test_loader_failure_does_not_publish(void)
{
    reset();
    make_page(4u,60u);
    loader_failure=1;
    assert(s760_sample_bank_stage(&bank,0u,4u)==-1);
    assert(runtime.slots[0]==&initial_sample);
    assert(bank.staged_ready==0u);
    loader_failure=0;
    assert(s760_sample_bank_stage(&bank,0u,4u)==1);
    assert(s760_sample_bank_publish(&bank)==1);
    assert(runtime.slots[0]==&bank.samples[bank.slot_buffer[0]]);
}

static void test_publish_waits_for_queue_and_active_voice_then_rotates_buffers(void)
{
    reset();
    make_page(4u,60u);
    assert(s760_sample_bank_stage(&bank,0u,4u)==1);
    assert(s760_audio_runtime_key_on(&runtime,1u,0u,60u,100u,0,0u)==1);
    assert(s760_sample_bank_publish(&bank)==0); /* queued Note On */
    {
        int32_t out[512];
        assert(s760_audio_runtime_render(&runtime,out,32u)==0);
        assert(s760_sample_bank_publish(&bank)==0); /* active voice */
        assert(s760_audio_runtime_all_off(&runtime)==1);
        assert(s760_audio_runtime_render(&runtime,out,256u)==0);
    }
    assert(s760_sample_bank_publish(&bank)==1);
    assert(irq_depth==0u);
    assert(bank.slot_buffer[0] != S760_SAMPLE_BANK_NONE);
    assert(bank.staging_buffer==S760_SAMPLE_BANK_NONE); /* external old slot */
    make_page(5u,62u);
    assert(s760_sample_bank_stage(&bank,0u,5u)==1);
    {
        uint8_t first_buffer=bank.slot_buffer[0];
        uint8_t second_buffer=bank.staging_buffer;
        assert(first_buffer!=second_buffer);
        assert(s760_sample_bank_publish(&bank)==1);
        assert(bank.slot_buffer[0]==second_buffer);
        assert(bank.staging_buffer==first_buffer); /* retired buffer is reusable */
    }
    assert(runtime.slots[0]->root_key==62u);
}

int main(void)
{
    (void)pcm;
    test_stage_requires_stopped_audio_and_valid_page();
    test_loader_failure_does_not_publish();
    test_publish_waits_for_queue_and_active_voice_then_rotates_buffers();
    puts("S-760 sample bank lifecycle tests passed");
    return 0;
}
