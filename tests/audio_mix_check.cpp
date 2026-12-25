// SPDX-License-Identifier: GPL-2.0-or-later
#include "lincity-ng/AudioMix.hpp"

#include <cmath>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <string>

void require(bool condition,const char* reason) {
    if(!condition) throw std::runtime_error(reason);
}

int main(int argc, char** argv) {
    using namespace AudioMix;
    try {
        // Report the real compiled gain ceilings for the asset peak test.
        if(argc == 2 && std::string(argv[1]) == "--gains") {
            std::cout << musicGain(100) << ' ' << effectGain(100) << ' '
                      << rainGain(100, stormIntensity) << '\n';
            return 0;
        }
        if(argc == 3 && std::string(argv[1]) == "--limit-peak") {
            float sample = std::stof(argv[2]);
            limitMix(&sample, 1, 1);
            std::cout << sample << '\n';
            return 0;
        }
        require(musicGain(0) == 0 && effectGain(0) == 0 && rainGain(0, .42f) == 0,
            "Zero volume must be silent on all buses");
        require(musicGain(-50) == 0 && effectGain(-50) == 0 && rainGain(-50, .42f) == 0,
            "Negative controls must clamp to silence");
        require(std::abs(musicGain(100) - musicGain(150)) < 1e-6f &&
            effectGain(100) == effectGain(150) && rainGain(100, .42f) == rainGain(150, 2.f),
            "Slider and rain gains must be bounded");
        for(int i=1; i<=100; ++i) {
            require(musicGain(i) > musicGain(i-1) && effectGain(i) > effectGain(i-1) &&
                rainGain(i, .42f) > rainGain(i-1, .42f), "Volume sliders must be monotonic");
            require(effectGain(i, -1.f) == 0.f &&
                effectGain(i, 5.f) == effectGain(i), "Event emphasis must clamp");
        }
        for(int i=0;i<=100;++i) {
            const float x=i*.01f;
            require(std::abs(musicGain(i)-1.10f*(1.10f*x*(1.8f-.8f*x)))<1e-6f,
                "Music must be exactly 10% above Preview 38");
            require(std::abs(effectGain(i)-.90f*.93f*x)<1e-6f,
                "Effects must be 7% below Hotfix 1");
            require(std::abs(rainGain(i,.28f)-.90f*.93f*x*.28f)<1e-6f,
                "Rain preserves its original relative emphasis");
        }
        require(defaultSoundVolume==100 && defaultMusicVolume==80,
            "Fresh audio preferences should use the new defaults");
        float pcm[]={.7f,-.35f, 1.7f,-.85f, std::numeric_limits<float>::quiet_NaN(),.3f, -100.f};
        limitMix(pcm,7,2);
        require(pcm[0]==.7f && pcm[1]==-.35f, "Ordinary stereo samples must be unchanged");
        require(pcm[2]<=limiterCeiling && pcm[2]>limiterKnee &&
            std::abs(pcm[3]+.5f*pcm[2])<1e-6f, "Overload protection preserves stereo balance");
        require(pcm[4]==0.f && pcm[5]==.3f && std::abs(pcm[6])<=limiterCeiling,
            "Non-finite samples and partial frames must be safe");
        require(effectGain(100, .28f) < effectGain(100),
            "Weather and other event-specific emphasis must be preserved");
        require(rainGain(100, 0.f) == 0 && rainGain(100, -.5f) == 0 &&
            rainGain(100,.28f) < rainGain(100,.42f), "Rain and storm must differ, clear sky silent");
        float rain=0;
        const float target = rainGain(100, .42f);
        for(int i=0;i<6;++i) rain=fadeRain(rain,target,100);
        require(std::abs(rain-target)<1e-6f, "Rain fade-in should reach target in 600ms");
        for(int i=0;i<6;++i) rain=fadeRain(rain,0.f,100);
        require(std::abs(rain)<1e-6f, "Rain fade-out should reach silence");
        require(fadeRain(0.f,target,10000) == fadeRain(0.f,target,100),
            "Long frame should not jump rain gain");
        std::cout<<"PASS audio mix defaults, saved settings, all slider positions, weather and fades\n";
    } catch (const std::exception& e) {
        std::cerr<<e.what()<<'\n';
        return 1;
    }
}
