#include "../firmware/common/s760_s7_sysex.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

typedef struct { int quiesce_result; int restore_result; int write_result; unsigned restores; unsigned writes; unsigned abort_during_write; uint8_t slot; s760_s7_context_t *ctx; } fake_t;
static int quiesce_fn(void *p, uint32_t timeout_ms)
{
    fake_t *f = (fake_t *)p;
    assert(timeout_ms == S760_S7_QUIESCE_TIMEOUT_MS);
    return f->quiesce_result;
}
static int restore_fn(void *p)
{
    fake_t *f = (fake_t *)p;
    ++f->restores;
    return f->restore_result;
}
static int write_fn(void *p, uint8_t slot, const uint8_t *image, size_t n, uint32_t crc)
{
    fake_t *f = (fake_t *)p;
    assert(slot < 8u && n == S760_S7_SLOT_BYTES);
    assert(s760_s7_crc32(image, n) == crc);
    ++f->writes; f->slot = slot;
    if (f->abort_during_write && f->ctx != NULL) {
        f->abort_during_write = 0u;
        s760_s7_abort(f->ctx); /* re-entrant abort must be ignored during STORAGE_ACTIVE */
    }
    return f->write_result;
}
static void put7(uint8_t *p, unsigned n, uint32_t v)
{
    while (n) { p[--n] = (uint8_t)(v & 0x7Fu); v >>= 7; }
}
static size_t pack7(const uint8_t *s, size_t n, uint8_t *d)
{
    size_t i=0u,o=0u;
    while (i<n) {
        size_t h=o++; uint8_t bits=0u; unsigned b;
        for (b=0u;b<7u && i<n;++b) {
            uint8_t v=s[i++]; bits|=(uint8_t)(((v>>7)&1u)<<b); d[o++]=(uint8_t)(v&0x7Fu);
        }
        d[h]=bits;
    }
    return o;
}
static uint8_t last_reply_status;
static uint8_t send(s760_s7_context_t *c, uint8_t cmd, uint32_t sid, uint16_t seq,
                    uint8_t slot, uint32_t off, const uint8_t *p, uint16_t len)
{
    uint8_t m[256], r[64]; size_t e=0u,n,rn=0u; uint16_t crc;
    m[0]=0xF0; m[1]=0x7D; m[2]=0x53; m[3]=0x37; m[4]=1; m[5]=cmd;
    put7(&m[6],3,sid); put7(&m[9],2,seq); m[11]=slot; put7(&m[12],3,off);
    put7(&m[15],2,len); if (len) e=pack7(p,len,&m[17]);
    n=17u+e; crc=s760_s7_crc16(&m[4],n-4u); put7(&m[n],3,crc); m[n+3u]=0xF7;
    assert(s760_s7_handle(c,m,n+4u,r,sizeof r,&rn)==1 && rn>=21u);
    last_reply_status=r[18];
    return r[5];
}

static int rejects_noncanonical_frame(s760_s7_context_t *ctx, uint8_t high_map,
                                      int corrupt_crc_top)
{
    uint8_t m[32], reply[64];
    size_t n=23u, rn=0u;
    uint16_t crc;
    memset(m,0,sizeof m);
    m[0]=0xF0; m[1]=0x7D; m[2]=0x53; m[3]=0x37;
    m[4]=1u; m[5]=S760_S7_CMD_HELLO;
    put7(&m[6],3u,1u); put7(&m[9],2u,0u);
    m[11]=0x7Fu; put7(&m[12],3u,0u); put7(&m[15],2u,1u);
    m[17]=high_map; m[18]=0u;
    crc=s760_s7_crc16(&m[4],15u);
    put7(&m[19],3u,crc);
    if (corrupt_crc_top) m[19] |= 0x04u;
    m[22]=0xF7u;
    return s760_s7_handle(ctx,m,n,reply,sizeof reply,&rn)==0;
}

static int rejects_abort(s760_s7_context_t *ctx, uint8_t *chunk,
                         uint8_t slot, uint16_t sequence,
                         uint32_t offset, uint16_t length)
{
    return send(ctx,S760_S7_CMD_ABORT,0xA55Au,sequence,slot,offset,chunk,length)
           == S760_S7_CMD_NAK;
}

static int accepts_golden_hello(s760_s7_context_t *ctx)
{
    static const uint8_t frame[] = {
        0xF0u,0x7Du,0x53u,0x37u,0x01u,0x01u,0x48u,0x68u,0x56u,0x02u,
        0x23u,0x7Fu,0x00u,0x00u,0x00u,0x00u,0x00u,0x01u,0x4Du,0x7Fu,0xF7u
    };
    uint8_t reply[64]; size_t reply_bytes=0u;
    return s760_s7_handle(ctx,frame,sizeof frame,reply,sizeof reply,&reply_bytes)==1 &&
           reply_bytes>=21u && reply[5]==S760_S7_CMD_ACK &&
           reply[18]==S760_S7_STATUS_OK;
}

static int rejects_unknown_version(s760_s7_context_t *ctx)
{
    uint8_t frame[21]={0}, reply[64]; size_t reply_bytes=0u; uint16_t crc;
    frame[0]=0xF0u; frame[1]=0x7Du; frame[2]=0x53u; frame[3]=0x37u;
    frame[4]=2u; frame[5]=S760_S7_CMD_HELLO;
    put7(&frame[6],3u,1u); put7(&frame[9],2u,0u);
    frame[11]=0x7Fu; put7(&frame[12],3u,0u); put7(&frame[15],2u,0u);
    crc=s760_s7_crc16(&frame[4],13u); put7(&frame[17],3u,crc);
    frame[20]=0xF7u;
    return s760_s7_handle(ctx,frame,sizeof frame,reply,sizeof reply,&reply_bytes)==1 &&
           reply_bytes>=21u && reply[5]==S760_S7_CMD_NAK &&
           reply[18]==S760_S7_ERR_VERSION;
}

static void assert_rejected_record(s760_s7_context_t *ctx, uint8_t *image,
                                   uint8_t *chunk, uint8_t *begin,
                                   uint32_t session, int repair_payload_crc)
{
    uint32_t crc, off=0u;
    uint16_t seq=1u;
    if (repair_payload_crc) {
        uint32_t length=(uint32_t)image[4] | ((uint32_t)image[5]<<8) |
                        ((uint32_t)image[6]<<16) | ((uint32_t)image[7]<<24);
        crc=s760_s7_crc32(&image[12],length);
        image[8]=(uint8_t)crc; image[9]=(uint8_t)(crc>>8);
        image[10]=(uint8_t)(crc>>16); image[11]=(uint8_t)(crc>>24);
    }
    crc=s760_s7_crc32(image,S760_S7_SLOT_BYTES);
    begin[2]=(uint8_t)crc; begin[3]=(uint8_t)(crc>>8);
    begin[4]=(uint8_t)(crc>>16); begin[5]=(uint8_t)(crc>>24);
    assert(send(ctx,S760_S7_CMD_BEGIN,session,0u,2u,0u,begin,6u)==S760_S7_CMD_ACK);
    while (off<S760_S7_SLOT_BYTES) {
        uint16_t n=(uint16_t)((S760_S7_SLOT_BYTES-off)>192u?192u:S760_S7_SLOT_BYTES-off);
        memcpy(chunk,&image[off],n);
        assert(send(ctx,S760_S7_CMD_DATA,session,seq++,2u,off,chunk,n)==S760_S7_CMD_ACK);
        off+=n;
    }
    assert(send(ctx,S760_S7_CMD_COMMIT,session,seq,2u,S760_S7_SLOT_BYTES,NULL,0u)==S760_S7_CMD_NAK);
    assert(last_reply_status==S760_S7_ERR_RECORD || last_reply_status==S760_S7_ERR_CRC);
    /* A rejected COMMIT leaves the RAM transaction available for explicit ABORT. */
    assert(ctx->storage_state==S760_S7_STORAGE_NORMAL && ctx->active!=0u);
    s760_s7_abort(ctx);
    assert(ctx->active==0u && ctx->received==0u);
}

int main(void)
{
    uint8_t stage[S760_S7_SLOT_BYTES], image[S760_S7_SLOT_BYTES], bad[S760_S7_SLOT_BYTES];
    uint8_t begin[6], chunk[192]; fake_t f={1,1,1,0u,0u,0u,0u,NULL};
    s760_s7_ops_t ops={quiesce_fn,restore_fn,write_fn,&f}; s760_s7_context_t c;
    uint32_t crc; uint32_t off; uint16_t seq;
    s760_s7_init(&c,stage,sizeof stage,&ops);
    f.ctx=&c;
    assert(accepts_golden_hello(&c));
    assert(rejects_unknown_version(&c));
    assert(rejects_noncanonical_frame(&c,0x02u,0));
    assert(rejects_noncanonical_frame(&c,0x00u,1));

    memset(chunk,0,sizeof chunk);
    memset(image,0xFF,sizeof image);
    image[0]=(uint8_t)S760_S7_RECORD_MAGIC; image[1]=(uint8_t)(S760_S7_RECORD_MAGIC>>8);
    image[2]=(uint8_t)(S760_S7_RECORD_MAGIC>>16); image[3]=(uint8_t)(S760_S7_RECORD_MAGIC>>24);
    image[4]=46u; image[5]=0u; image[6]=0u; image[7]=0u;
    memcpy(&image[12],"S7PG",4u);
    image[16]=1u; image[17]=0u;
    image[20]=0x44u; image[21]=0xACu; image[22]=0u; image[23]=0u;
    image[24]=1u; image[25]=0u; image[26]=0u; image[27]=0u;
    image[28]=60u; image[29]=0u; memset(&image[32],0,20u); image[52]=2u;
    image[53]=0u; image[54]=0u; image[55]=0u;
    crc=s760_s7_crc32(&image[12],46u);
    image[8]=(uint8_t)crc; image[9]=(uint8_t)(crc>>8);
    image[10]=(uint8_t)(crc>>16); image[11]=(uint8_t)(crc>>24);
    crc=s760_s7_crc32(image,sizeof image);
    begin[0]=0u; begin[1]=0x40u; begin[2]=(uint8_t)crc;
    begin[3]=(uint8_t)(crc>>8); begin[4]=(uint8_t)(crc>>16); begin[5]=(uint8_t)(crc>>24);
    /* ABORT validates shape, slot identity, session and inclusive sequence bounds. */
    begin[2]=(uint8_t)crc; begin[3]=(uint8_t)(crc>>8);
    begin[4]=(uint8_t)(crc>>16); begin[5]=(uint8_t)(crc>>24);
    memset(chunk,0,sizeof chunk); chunk[0]=0x5Au;
    assert(send(&c,S760_S7_CMD_BEGIN,0xA55Au,10u,1u,0u,begin,6u)==S760_S7_CMD_ACK);
    assert(rejects_abort(&c,chunk,1u,11u,0u,1u) && c.active &&
           last_reply_status==S760_S7_ERR_LENGTH);
    assert(rejects_abort(&c,chunk,1u,11u,1u,0u) && c.active &&
           last_reply_status==S760_S7_ERR_OFFSET);
    assert(rejects_abort(&c,chunk,1u,9u,0u,0u) && c.active &&
           last_reply_status==S760_S7_ERR_SEQUENCE);
    assert(rejects_abort(&c,chunk,1u,12u,0u,0u) && c.active &&
           last_reply_status==S760_S7_ERR_SEQUENCE);
    assert(send(&c,S760_S7_CMD_DATA,0xA55Au,11u,1u,0u,chunk,1u)==S760_S7_CMD_ACK);
    assert(rejects_abort(&c,chunk,2u,12u,0u,0u) &&
           last_reply_status==S760_S7_ERR_SLOT);
    assert(c.active && c.received==1u && stage[0]==0x5Au);
    /* BEGIN@10 -> DATA@11 -> ABORT@12 proves the inclusive upper bound. */
    assert(send(&c,S760_S7_CMD_ABORT,0xA55Au,12u,1u,0u,NULL,0u)==S760_S7_CMD_ACK);
    assert(!c.active && c.received==0u);

    /* A future sequence is rejected after DATA; staging remains unchanged. */
    assert(send(&c,S760_S7_CMD_BEGIN,0xA55Bu,10u,1u,0u,begin,6u)==S760_S7_CMD_ACK);
    assert(send(&c,S760_S7_CMD_DATA,0xA55Bu,11u,1u,0u,chunk,1u)==S760_S7_CMD_ACK);
    assert(send(&c,S760_S7_CMD_ABORT,0xA55Bu,13u,1u,0u,NULL,0u)==S760_S7_CMD_NAK &&
           last_reply_status==S760_S7_ERR_SEQUENCE);
    assert(c.active && c.received==1u && stage[0]==0x5Au);
    /* Stale/replayed session cannot cancel the current active session. */
    assert(send(&c,S760_S7_CMD_ABORT,0xA55Au,12u,1u,0u,NULL,0u)==S760_S7_CMD_NAK &&
           last_reply_status==S760_S7_ERR_SESSION);
    assert(c.active && c.session==0xA55Bu && c.received==1u && stage[0]==0x5Au);
    assert(send(&c,S760_S7_CMD_ABORT,0xA55Bu,12u,1u,0u,NULL,0u)==S760_S7_CMD_ACK);
    assert(!c.active && c.received==0u);
    /* BEGIN@10 itself is also an accepted lower boundary. */
    assert(send(&c,S760_S7_CMD_BEGIN,0xA55Cu,10u,1u,0u,begin,6u)==S760_S7_CMD_ACK);
    assert(send(&c,S760_S7_CMD_ABORT,0xA55Cu,10u,1u,0u,NULL,0u)==S760_S7_CMD_ACK);
    assert(!c.active && c.received==0u);

    assert(send(&c,S760_S7_CMD_BEGIN,1u,0u,8u,0u,begin,6u)==S760_S7_CMD_NAK);
    assert(send(&c,S760_S7_CMD_BEGIN,0x1234u,S760_S7_MAX_BEGIN_SEQUENCE+1u,3u,0u,begin,6u)==S760_S7_CMD_NAK);
    assert(send(&c,S760_S7_CMD_BEGIN,0x1234u,16383u,3u,0u,begin,6u)==S760_S7_CMD_NAK);
    assert(send(&c,S760_S7_CMD_BEGIN,0x1234u,S760_S7_MAX_BEGIN_SEQUENCE,3u,0u,begin,6u)==S760_S7_CMD_ACK);
    assert(send(&c,S760_S7_CMD_BEGIN,0x1234u,S760_S7_MAX_BEGIN_SEQUENCE,3u,0u,begin,6u)==S760_S7_CMD_ACK);
    assert(send(&c,S760_S7_CMD_BEGIN,0x1234u,S760_S7_MAX_BEGIN_SEQUENCE,3u,0u,begin,6u)==S760_S7_CMD_ACK);
    assert(send(&c,S760_S7_CMD_DATA,0x1234u,S760_S7_MAX_BEGIN_SEQUENCE+1u,3u,1u,chunk,32u)==S760_S7_CMD_NAK);
    off=0u; seq=(uint16_t)(S760_S7_MAX_BEGIN_SEQUENCE+1u);
    while (off<S760_S7_SLOT_BYTES) {
        uint16_t n=(uint16_t)((S760_S7_SLOT_BYTES-off)>192u?192u:S760_S7_SLOT_BYTES-off);
        memcpy(chunk,&image[off],n);
        assert(send(&c,S760_S7_CMD_DATA,0x1234u,seq,3u,off,chunk,n)==S760_S7_CMD_ACK);
        if (!off) assert(send(&c,S760_S7_CMD_DATA,0x1234u,seq,3u,off,chunk,n)==S760_S7_CMD_ACK);
        off+=n; ++seq;
    }
    assert(c.next_sequence == 16383u && seq == 16383u);
    f.quiesce_result=0;
    assert(send(&c,S760_S7_CMD_COMMIT,0x1234u,seq,3u,S760_S7_SLOT_BYTES,NULL,0u)==S760_S7_CMD_NAK);
    assert(last_reply_status==S760_S7_ERR_NOT_SILENT);
    assert(f.writes==0u && c.storage_state==S760_S7_STORAGE_NORMAL);
    f.quiesce_result=1; f.abort_during_write=1u;
    assert(send(&c,S760_S7_CMD_COMMIT,0x1234u,seq,3u,S760_S7_SLOT_BYTES,NULL,0u)==S760_S7_CMD_ACK);
    assert(f.writes==1u && f.slot==3u && c.storage_state==S760_S7_STORAGE_NORMAL);
    assert(last_reply_status==S760_S7_STATUS_OK && c.active==0u && c.completed==1u);
    assert(send(&c,S760_S7_CMD_COMMIT,0x1234u,seq,3u,S760_S7_SLOT_BYTES,NULL,0u)==S760_S7_CMD_ACK);
    /* Replayed ABORT after COMMIT cannot alter the completed-transaction cache. */
    assert(send(&c,S760_S7_CMD_ABORT,0x1234u,seq,3u,0u,NULL,0u)==S760_S7_CMD_NAK);
    assert(c.completed && c.completed_session==0x1234u &&
           c.completed_slot==3u && c.completed_sequence==seq);
    /* Stale session plus wrong slot must preserve the completed cache. */
    assert(send(&c,S760_S7_CMD_ABORT,0x9999u,seq,4u,0u,NULL,0u)==S760_S7_CMD_NAK);
    assert(last_reply_status==S760_S7_ERR_SESSION);
    assert(c.active==0u && c.completed==1u);
    assert(c.completed_session==0x1234u &&
           c.completed_slot==3u && c.completed_sequence==seq);
    /* Failed ABORT must not break the idempotent COMMIT-ACK retry. */
    assert(send(&c,S760_S7_CMD_COMMIT,0x1234u,seq,3u,
                S760_S7_SLOT_BYTES,NULL,0u)==S760_S7_CMD_ACK);
    assert(f.writes==1u && f.slot==3u);
    assert(c.active==0u && c.completed==1u);
    assert(c.completed_session==0x1234u &&
           c.completed_slot==3u && c.completed_sequence==seq);

    /* A CRC-correct image with a half-zero sustain loop is still invalid. */
    memcpy(bad,image,sizeof bad); bad[40]=1u;
    crc=s760_s7_crc32(&bad[12],46u);
    bad[8]=(uint8_t)crc; bad[9]=(uint8_t)(crc>>8);
    bad[10]=(uint8_t)(crc>>16); bad[11]=(uint8_t)(crc>>24);
    crc=s760_s7_crc32(bad,sizeof bad);
    begin[2]=(uint8_t)crc; begin[3]=(uint8_t)(crc>>8);
    begin[4]=(uint8_t)(crc>>16); begin[5]=(uint8_t)(crc>>24);
    assert(send(&c,S760_S7_CMD_BEGIN,0x2222u,0u,2u,0u,begin,6u)==S760_S7_CMD_ACK);
    off=0u; seq=1u;
    while (off<S760_S7_SLOT_BYTES) {
        uint16_t n=(uint16_t)((S760_S7_SLOT_BYTES-off)>192u?192u:S760_S7_SLOT_BYTES-off);
        memcpy(chunk,&bad[off],n);
        assert(send(&c,S760_S7_CMD_DATA,0x2222u,seq++,2u,off,chunk,n)==S760_S7_CMD_ACK);
        off+=n;
    }
    assert(send(&c,S760_S7_CMD_COMMIT,0x2222u,seq,2u,S760_S7_SLOT_BYTES,NULL,0u)==S760_S7_CMD_NAK);
    assert(f.writes==1u);
    s760_s7_abort(&c); assert(!c.active && c.received==0u);

    /* Cross-language negative fixtures: C record validation must reject the
     * same malformed S7PG metadata that the Python uploader rejects. */
    {
        unsigned fixture;
        for (fixture=0u; fixture<9u; ++fixture) {
            memcpy(bad,image,sizeof bad);
            switch (fixture) {
            case 0u: /* start point beyond frames << 8 */
                bad[32]=1u; bad[33]=1u; break; /* 257 */
            case 1u: /* sustain loop half-zero */
                bad[36]=1u; break;
            case 2u: /* release loop half-zero */
                bad[44]=1u; break;
            case 3u: /* equal non-zero loop bounds */
                bad[36]=1u; bad[40]=1u; break;
            case 4u: /* reversed loop bounds */
                bad[36]=2u; bad[40]=1u; break;
            case 5u: /* PCM byte count inconsistent with frame count */
                bad[52]=4u; break;
            case 6u: /* loop end beyond frames << 8 */
                bad[36]=1u; bad[40]=1u; bad[41]=1u; break; /* 1..257 */
            case 7u: /* frame count overflows 24.8 coordinate range */
                bad[24]=0u; bad[25]=0u; bad[26]=0u; bad[27]=1u; break;
            default: /* payload CRC mismatch; leave inner CRC unchanged */
                bad[54]^=1u; break;
            }
            assert_rejected_record(&c,bad,chunk,begin,0x2300u+fixture,fixture!=8u);
            assert(f.writes==1u);
        }
    }

    crc=s760_s7_crc32(image,sizeof image);
    begin[2]=(uint8_t)crc; begin[3]=(uint8_t)(crc>>8);
    begin[4]=(uint8_t)(crc>>16); begin[5]=(uint8_t)(crc>>24);

    /* An uncertain quiesce result must pass through RESTORE, never write. */
    f.quiesce_result=-1;
    assert(send(&c,S760_S7_CMD_BEGIN,0x3333u,0u,1u,0u,begin,6u)==S760_S7_CMD_ACK);
    off=0u; seq=1u;
    while (off<S760_S7_SLOT_BYTES) {
        uint16_t n=(uint16_t)((S760_S7_SLOT_BYTES-off)>192u?192u:S760_S7_SLOT_BYTES-off);
        memcpy(chunk,&image[off],n);
        assert(send(&c,S760_S7_CMD_DATA,0x3333u,seq++,1u,off,chunk,n)==S760_S7_CMD_ACK);
        off+=n;
    }
    assert(send(&c,S760_S7_CMD_COMMIT,0x3333u,seq,1u,S760_S7_SLOT_BYTES,NULL,0u)==S760_S7_CMD_NAK);
    assert(last_reply_status==S760_S7_ERR_QUIESCE);
    assert(c.storage_state==S760_S7_STORAGE_NORMAL && f.writes==1u && f.restores==2u);

    /* A writer failure still passes through RESTORE and returns to NORMAL. */
    f.quiesce_result=1; f.write_result=0;
    assert(send(&c,S760_S7_CMD_BEGIN,0x4444u,0u,1u,0u,begin,6u)==S760_S7_CMD_ACK);
    off=0u; seq=1u;
    while (off<S760_S7_SLOT_BYTES) {
        uint16_t n=(uint16_t)((S760_S7_SLOT_BYTES-off)>192u?192u:S760_S7_SLOT_BYTES-off);
        memcpy(chunk,&image[off],n);
        assert(send(&c,S760_S7_CMD_DATA,0x4444u,seq++,1u,off,chunk,n)==S760_S7_CMD_ACK);
        off+=n;
    }
    assert(send(&c,S760_S7_CMD_COMMIT,0x4444u,seq,1u,S760_S7_SLOT_BYTES,NULL,0u)==S760_S7_CMD_NAK);
    assert(last_reply_status==S760_S7_ERR_FLASH);
    assert(c.storage_state==S760_S7_STORAGE_NORMAL && f.writes==2u && f.restores==3u);

    /* A failed restore is latched and blocks later transactions. */
    f.write_result=1; f.restore_result=0;
    assert(send(&c,S760_S7_CMD_BEGIN,0x5555u,0u,1u,0u,begin,6u)==S760_S7_CMD_ACK);
    off=0u; seq=1u;
    while (off<S760_S7_SLOT_BYTES) {
        uint16_t n=(uint16_t)((S760_S7_SLOT_BYTES-off)>192u?192u:S760_S7_SLOT_BYTES-off);
        memcpy(chunk,&image[off],n);
        assert(send(&c,S760_S7_CMD_DATA,0x5555u,seq++,1u,off,chunk,n)==S760_S7_CMD_ACK);
        off+=n;
    }
    assert(send(&c,S760_S7_CMD_COMMIT,0x5555u,seq,1u,S760_S7_SLOT_BYTES,NULL,0u)==S760_S7_CMD_NAK);
    assert(last_reply_status==S760_S7_ERR_RESTORE);
    assert(c.storage_state==S760_S7_STORAGE_FAULTED && f.writes==3u && f.restores==4u);
    assert(send(&c,S760_S7_CMD_BEGIN,0x6666u,0u,1u,0u,begin,6u)==S760_S7_CMD_NAK);
    assert(last_reply_status==S760_S7_ERR_RESTORE);
    assert(send(&c,S760_S7_CMD_ABORT,0x5555u,0u,1u,0u,NULL,0u)==S760_S7_CMD_NAK);
    assert(last_reply_status==S760_S7_ERR_RESTORE);
    s760_s7_abort(&c);
    assert(c.storage_state==S760_S7_STORAGE_FAULTED);
    puts("S7 SysEx firmware state-machine tests passed");
    return 0;
}
