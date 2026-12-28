#include "world_ym.h"
#include "third_party/ymfm/ymfm_opm.h"

class WorldYmInterface : public ymfm::ymfm_interface {
public:
    int64_t timers[2] = {-1, -1};

    void ymfm_set_timer(uint32_t timer, int32_t clocks) override
    {
        timers[timer] = clocks;
    }

    void advance()
    {
        for (unsigned i = 0; i < 2; ++i) {
            if (timers[i] < 0) continue;
            timers[i] -= 64;
            if (timers[i] <= 0) {
                timers[i] = -1;
                m_engine->engine_timer_expired(i);
            }
        }
    }
};

static WorldYmInterface interface;
static ymfm::ym2151 chip(interface);
static uint32_t tick_remaining;
static int32_t tick_sample[2];

void world_ym_reset(void)
{
    interface.timers[0] = interface.timers[1] = -1;
    chip.reset();
    tick_remaining = 0;
    tick_sample[0] = tick_sample[1] = 0;
}

void world_ym_write(uint8_t reg, uint8_t value)
{
    chip.write_address(reg);
    chip.write_data(value);
}

static void render(int32_t *output, size_t count,bool stereo)
{
    for (size_t frame = 0; frame < count; ++frame) {
        uint32_t remaining = 14318181;
        int64_t integral[2] = {};
        while (remaining) {
            if (!tick_remaining) {
                ymfm::ym2151::output_data sample;
                chip.generate(&sample);
                interface.advance();
                for(int ch=0;ch<2;++ch)tick_sample[ch]=sample.data[ch];
                tick_remaining = 256 * 48000;
            }
            uint32_t duration = remaining < tick_remaining ? remaining : tick_remaining;
            for(int ch=0;ch<2;++ch)integral[ch]+=int64_t(tick_sample[ch])*duration;
            remaining -= duration;
            tick_remaining -= duration;
        }
        /* The quotients are integer divisions truncated toward zero. The numerators stay below 2^53 (a 32-bit chip sample
           times 14318181 times 4), and the divisor is a constant far from them, so a double division truncated the same
           way gives the same integers (tests/ym_divide_test.c) and avoids the slow 64-bit division of 32-bit ARM. */
        if(!stereo)output[frame]=int32_t(double((integral[0]+integral[1])*2)/71590905.0);
        else for(int ch=0;ch<2;++ch)output[frame*2+ch]=int32_t(double(integral[ch]*4)/71590905.0);
    }
}

void world_ym_render(int32_t *output,size_t count){render(output,count,false);}
void world_ym_render_stereo(int32_t *output,size_t count){render(output,count,true);}
