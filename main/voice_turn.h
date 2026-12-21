#pragma once
#include <algorithm>
#include <cstdint>
#include <cstdlib>

namespace kt::assistant {
// One 20 ms frame of 16 kHz mono PCM at a time.
struct VoiceTurn {
    static constexpr int Frame=320, FramesPerSecond=50, MaxSeconds=24;
    static constexpr int CalibrationFrames=8, PauseFrames=80;
    const int waitSeconds;
    int frames=0, loud=0, quiet=0, noise=32768, first=0;
    bool speaking=false;

    explicit VoiceTurn(bool followUp):waitSeconds(followUp?6:10) {}
    int limit() const {return speaking?MaxSeconds:waitSeconds;}
    int remaining() const {return limit()-frames/FramesPerSecond;}

    bool finished(const int16_t *pcm) {
        int mean=0;
        for(int i=0;i<Frame;++i)mean+=pcm[i];
        mean/=Frame;
        int energy=0;
        for(int i=0;i<Frame;++i)energy+=std::abs(int(pcm[i])-mean);
        energy/=Frame;
        ++frames;
        // Ignore codec startup and estimate the room floor before showing the
        // first syllable as speech. Keep the original frames for pre-roll.
        if(frames<=3)return false;
        if(!speaking)noise=std::min(noise,energy);
        if(frames<=CalibrationFrames)return false;
        if(energy>=std::max(60,noise*3)) {
            if(!speaking&&++loud>=5) {
                speaking=true;
                first=std::max(0,frames-20);
            }
            quiet=0;
        } else {
            loud=0;
            if(speaking)++quiet;
        }
        return quiet>=PauseFrames||frames>=limit()*FramesPerSecond;
    }
};
}
